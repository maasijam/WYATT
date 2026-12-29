// WYATT display - driver for a 320 x 240 TFT with ILI9341
//
// Copyright (c) 2026 maasijam, MIT License
// Values of the power and gamma settings: STM32-ILI9341, Copyright (c) 2017 martnak, MIT License, see LICENSE-martnak
#include "ili9341_ui_driver.hpp"
#include "dma2d.hpp"
#include <algorithm>
#include <cstdlib>
#include <cstring>

// ---------------------------------------------------------------------------
// Colors
// ---------------------------------------------------------------------------
// The display wants the high byte first, the memory of the STM32 has the low byte first
static constexpr uint16_t Rgb(uint32_t rgb)
{
    const uint16_t c = static_cast<uint16_t>((rgb >> 8 & 0xF800) | (rgb >> 5 & 0x07E0) | (rgb >> 3 & 0x001F));
    return static_cast<uint16_t>(c << 8 | c >> 8);
}

static constexpr uint16_t kColors[] = {
    Rgb(0x000000), // BLACK
    Rgb(0xFFFFFF), // WHITE
    Rgb(0x5A5DFF), // BLUE
    Rgb(0x191C5A), // DARK_BLUE
    Rgb(0x76DFEF), // CYAN
    Rgb(0xFFFF00), // YELLOW
    Rgb(0x4A3D08), // DARK_YELLOW
    Rgb(0xFF7F00), // ORANGE
    Rgb(0xFF0000), // RED
    Rgb(0x401000), // DARK_RED
    Rgb(0x00FF00), // GREEN
    Rgb(0x004000), // DARK_GREEN
    Rgb(0x70FF70), // LIGHT_GREEN
    Rgb(0x606060), // GRAY
    Rgb(0x303030), // DARK_GRAY
    Rgb(0xB0B0B0), // LIGHT_GRAY
    Rgb(0x909090), // MEDIUM_GRAY
    Rgb(0x4D4D4D), // ABL_BG
    Rgb(0x3D3D3D), // ABL_LINE
    Rgb(0x363636), // ABL_D_LINE
    Rgb(0x555555), // ABL_L_GRAY
    Rgb(0x454545), // ABL_M_GRAY
    Rgb(0xFF40E0), // PINK
};
static_assert(sizeof(kColors) / sizeof(kColors[0]) == NUMBER_OF_TFT_COLORS, "one value per color");

static uint16_t Value(uint8_t color) { return kColors[color < NUMBER_OF_TFT_COLORS ? color : 0]; }

// Mixes two colors in the byte order of the display
static uint16_t Mix(uint16_t front, uint16_t back, uint8_t alpha)
{
    front = static_cast<uint16_t>(front << 8 | front >> 8);
    back  = static_cast<uint16_t>(back << 8 | back >> 8);
    uint32_t mixed = 0;
    for(uint32_t mask : {0xF800u, 0x07E0u, 0x001Fu})
        mixed |= (((front & mask) * alpha + (back & mask) * (255u - alpha)) / 255u) & mask;
    return static_cast<uint16_t>(mixed << 8 | mixed >> 8);
}

// ---------------------------------------------------------------------------
// Connection to the display
// ---------------------------------------------------------------------------
namespace
{
// Commands of the ILI9341, see its data sheet
enum : uint8_t
{
    SLEEP_OUT    = 0x11,
    DISPLAY_ON   = 0x29,
    COLUMNS      = 0x2A,
    ROWS         = 0x2B,
    WRITE_MEMORY = 0x2C,
    ORIENTATION  = 0x36,
};

// Settings after the reset: command, number of data bytes, data
constexpr uint8_t kSetup[] = {
    0xCB, 5, 0x39, 0x2C, 0x00, 0x34, 0x02, // power control A
    0xCF, 3, 0x00, 0xC1, 0x30,             // power control B
    0xE8, 3, 0x85, 0x00, 0x78,             // driver timing A
    0xEA, 2, 0x00, 0x00,                   // driver timing B
    0xED, 4, 0x64, 0x03, 0x12, 0x81,       // power on sequence
    0xF7, 1, 0x20,                         // pump ratio
    0xC0, 1, 0x23,                         // power control 1
    0xC1, 1, 0x10,                         // power control 2
    0xC5, 2, 0x3E, 0x28,                   // VCOM 1
    0xC7, 1, 0x86,                         // VCOM 2
    0x3A, 1, 0x55,                         // 16 bit per pixel
    0xB1, 2, 0x00, 0x18,                   // 79 Hz
    0xB6, 3, 0x08, 0x82, 0x27,             // display function
    0xF2, 1, 0x00,                         // 3 gamma off
    0x26, 1, 0x01,                         // gamma curve
    0xE0, 15, 0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, 0x4E, 0xF1, 0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00, // gamma +
    0xE1, 15, 0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, 0x31, 0xC1, 0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F, // gamma -
    ORIENTATION, 1, 0xE8,                  // landscape: rows and columns exchanged, both mirrored, blue-green-red
};

// One DMA transfer has at most 65535 bytes, therefore a picture is sent in three parts
constexpr size_t kPart = ILI9341UiDriver::kBufferSize / 3;
} // namespace

void ILI9341UiDriver::Init(uint8_t* buffer)
{
    buffer_ = buffer;
    dma2d::Init();

    const auto output = GPIO::Mode::OUTPUT;
    data_command_.Init(seed::D17, output, GPIO::Pull::NOPULL, GPIO::Speed::VERY_HIGH);
    reset_.Init(seed::D23, output, GPIO::Pull::NOPULL, GPIO::Speed::VERY_HIGH);
    select_.Init(seed::D7, output, GPIO::Pull::NOPULL, GPIO::Speed::VERY_HIGH);
    select_.Write(false); // the display is alone on this bus and always selected

    SpiHandle::Config c;
    c.periph          = SpiHandle::Config::Peripheral::SPI_1;
    c.mode            = SpiHandle::Config::Mode::MASTER;
    c.direction       = SpiHandle::Config::Direction::TWO_LINES;
    c.clock_polarity  = SpiHandle::Config::ClockPolarity::LOW;
    c.clock_phase     = SpiHandle::Config::ClockPhase::ONE_EDGE;
    c.baud_prescaler  = SpiHandle::Config::BaudPrescaler::PS_2;
    c.nss             = SpiHandle::Config::NSS::SOFT;
    c.datasize        = 8;
    c.pin_config.nss  = seed::D7;
    c.pin_config.sclk = seed::D8;
    c.pin_config.mosi = seed::D10;
    c.pin_config.miso = Pin(); // not connected
    spi_.Init(c);

    reset_.Write(false);
    System::Delay(10);
    reset_.Write(true);
    System::Delay(120);

    for(size_t i = 0; i < sizeof(kSetup); i += 2 + kSetup[i + 1])
        Command(kSetup[i], &kSetup[i + 2], kSetup[i + 1]);
    Command(SLEEP_OUT);
    System::Delay(10);
    Command(DISPLAY_ON);
    Window();
    second_ = System::GetNow();
}

void ILI9341UiDriver::Command(uint8_t command, const uint8_t* data, size_t size)
{
    data_command_.Write(false);
    spi_.BlockingTransmit(&command, 1);
    data_command_.Write(true);
    if(size > 0)
        spi_.BlockingTransmit(const_cast<uint8_t*>(data), size);
}

// The whole screen
void ILI9341UiDriver::Window()
{
    const uint8_t columns[] = {0, 0, (kWidth - 1) >> 8, (kWidth - 1) & 0xFF};
    const uint8_t rows[]    = {0, 0, (kHeight - 1) >> 8, (kHeight - 1) & 0xFF};
    Command(COLUMNS, columns, sizeof(columns));
    Command(ROWS, rows, sizeof(rows));
}

void ILI9341UiDriver::Update()
{
    if(busy_)
        return;
    const uint32_t now = System::GetNow();
    frames_++;
    if(now - second_ >= 1000)
    {
        fps_    = frames_;
        frames_ = 0;
        second_ = now;
    }
    Command(WRITE_MEMORY); // starts at the upper left corner, also after a transfer that failed
    start_    = now;
    position_ = 0;
    busy_     = true;
    SendNext();
}

void ILI9341UiDriver::SendNext()
{
    uint8_t* part = buffer_ + position_;
    position_ += kPart; // before the start, Sent() can be called at any time from then on
    spi_.DmaTransmit(part, kPart, nullptr, Sent, this);
}

// Called from the interrupt after each part
void ILI9341UiDriver::Sent(void* driver, SpiHandle::Result result)
{
    auto& d = *static_cast<ILI9341UiDriver*>(driver);
    if(result == SpiHandle::Result::OK && d.position_ < kBufferSize)
    {
        d.SendNext();
        return;
    }
    d.send_time_ = System::GetNow() - d.start_;
    d.busy_      = false; // after an error the next picture is sent as usual
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
void ILI9341UiDriver::FillArea(int x1, int y1, int x2, int y2, uint8_t color, uint8_t alpha)
{
    x1 = std::max(x1, 0);
    y1 = std::max(y1, 0);
    x2 = std::min(x2, kWidth);
    y2 = std::min(y2, kHeight);
    if(x1 >= x2 || y1 >= y2)
        return;
    if(alpha < 255)
    {
        for(int y = y1; y < y2; y++)
            for(int x = x1; x < x2; x++)
                DrawPixel(x, y, color, alpha);
        return;
    }
    dma2d::Fill(reinterpret_cast<uint16_t*>(buffer_) + y1 * kWidth + x1, x2 - x1, y2 - y1, kWidth, Value(color));
}

void ILI9341UiDriver::Fill(uint8_t color) { FillArea(0, 0, kWidth, kHeight, color); }

void ILI9341UiDriver::FillRect(const Rectangle& r, uint8_t color, uint8_t alpha)
{
    FillArea(r.GetX(), r.GetY(), r.GetX() + r.GetWidth(), r.GetY() + r.GetHeight(), color, alpha);
}

void ILI9341UiDriver::DrawPixel(int x, int y, uint8_t color, uint8_t alpha)
{
    if(x < 0 || y < 0 || x >= kWidth || y >= kHeight)
        return;
    uint16_t& pixel = reinterpret_cast<uint16_t*>(buffer_)[y * kWidth + x];
    pixel           = alpha == 255 ? Value(color) : Mix(Value(color), pixel, alpha);
}

void ILI9341UiDriver::DrawLine(int x1, int y1, int x2, int y2, uint8_t color, uint8_t alpha)
{
    if(x1 == x2 || y1 == y2)
    {
        FillArea(std::min(x1, x2), std::min(y1, y2), std::max(x1, x2) + 1, std::max(y1, y2) + 1, color, alpha);
        return;
    }
    // Bresenham: one step per pixel along the longer side
    const int dx = std::abs(x2 - x1), dy = std::abs(y2 - y1);
    const int sx = x2 > x1 ? 1 : -1, sy = y2 > y1 ? 1 : -1;
    const int steps = std::max(dx, dy);
    int       error = dx - dy;
    for(int i = 0; i <= steps; i++)
    {
        DrawPixel(x1, y1, color, alpha);
        const int twice = 2 * error;
        if(twice > -dy)
        {
            error -= dy;
            x1 += sx;
        }
        if(twice < dx)
        {
            error += dx;
            y1 += sy;
        }
    }
}

void ILI9341UiDriver::DrawRect(int x, int y, int w, int h, uint8_t color)
{
    DrawLine(x, y, x + w, y, color);
    DrawLine(x, y + h, x + w, y + h, color);
    DrawLine(x, y, x, y + h, color);
    DrawLine(x + w, y, x + w, y + h, color);
}

void ILI9341UiDriver::DrawTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint8_t color)
{
    DrawLine(x0, y0, x1, y1, color);
    DrawLine(x1, y1, x2, y2, color);
    DrawLine(x2, y2, x0, y0, color);
}

void ILI9341UiDriver::FillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint8_t color)
{
    const int x[] = {x0, x1, x2}, y[] = {y0, y1, y2};
    const int top    = std::max(0, std::min({y0, y1, y2}));
    const int bottom = std::min(kHeight - 1, std::max({y0, y1, y2}));
    for(int row = top; row <= bottom; row++)
    {
        // from the leftmost to the rightmost point of the three edges in this row
        int left = INT16_MAX, right = INT16_MIN;
        for(int a = 0; a < 3; a++)
        {
            const int b = (a + 1) % 3;
            if(row < std::min(y[a], y[b]) || row > std::max(y[a], y[b]))
                continue;
            if(y[a] == y[b])
            {
                left  = std::min({left, x[a], x[b]});
                right = std::max({right, x[a], x[b]});
                continue;
            }
            const int at = x[a] + (x[b] - x[a]) * (row - y[a]) / (y[b] - y[a]);
            left         = std::min(left, at);
            right        = std::max(right, at);
        }
        FillArea(left, row, right + 1, row + 1, color);
    }
}

// Half the width of a circle in a row, the edge is rounded to the next pixel
static int HalfWidth(int radius, int row)
{
    int x = 0;
    while((x + 1) * (x + 1) + row * row <= radius * radius + radius)
        x++;
    return x;
}

void ILI9341UiDriver::DrawCircle(int x, int y, int radius, uint8_t color)
{
    if(radius < 0)
        return;
    // an eighth of the circle, mirrored
    for(int a = 0;; a++)
    {
        const int b = HalfWidth(radius, a);
        if(b < a)
            break;
        for(int i = 0; i < 4; i++)
        {
            const int sx = i & 1 ? -1 : 1, sy = i & 2 ? -1 : 1;
            DrawPixel(x + sx * a, y + sy * b, color);
            DrawPixel(x + sx * b, y + sy * a, color);
        }
    }
}

void ILI9341UiDriver::FillCircle(int x, int y, int radius, uint8_t color)
{
    for(int row = -radius; row <= radius; row++)
    {
        const int w = HalfWidth(radius, row);
        FillArea(x - w, y + row, x + w + 1, y + row + 1, color);
    }
}

// ---------------------------------------------------------------------------
// Text
// ---------------------------------------------------------------------------
int ILI9341UiDriver::GetStringWidth(const char* text, const FontDef& font)
{
    return static_cast<int>(std::strlen(text)) * font.FontWidth;
}

void ILI9341UiDriver::WriteString(const char* text, int x, int y, const FontDef& font, uint8_t color)
{
    const int w = font.FontWidth, h = font.FontHeight;
    if(x < 0 || y < 0 || y + h > kHeight)
        return;
    const uint16_t value = Value(color);
    for(; *text >= ' ' && *text <= '~' && x + w <= kWidth; text++, x += w)
    {
        const uint16_t* rows  = font.data + (*text - ' ') * h; // one value per row, the left pixel is the highest bit
        uint16_t*       pixel = reinterpret_cast<uint16_t*>(buffer_) + y * kWidth + x;
        for(int row = 0; row < h; row++, pixel += kWidth)
            for(uint16_t bits = rows[row], i = 0; bits != 0 && i < w; i++, bits <<= 1)
                if(bits & 0x8000)
                    pixel[i] = value;
    }
}

Rectangle ILI9341UiDriver::WriteStringAligned(const char*      text,
                                              const FontDef&   font,
                                              const Rectangle& box,
                                              Alignment        alignment,
                                              uint8_t          color)
{
    const Rectangle size(static_cast<int16_t>(GetStringWidth(text, font)), font.FontHeight);
    const Rectangle at = size.AlignedWithin(box, alignment);
    const Rectangle area(std::max<int16_t>(at.GetX(), 0), at.GetY(), at.GetWidth(), at.GetHeight());
    WriteString(text, area.GetX(), area.GetY(), font, color);
    return area;
}
