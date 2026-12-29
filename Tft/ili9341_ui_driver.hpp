// WYATT display - driver for a 320 x 240 TFT with ILI9341
//
// Everything is drawn into a frame buffer. Update() sends it to the display with DMA, IsRender() tells when the next
// picture can be drawn. All functions clip at the edges of the screen.
//
// Copyright (c) 2026 maasijam, MIT License
#pragma once

#include "ui_driver.hpp"

using namespace daisy;

class ILI9341UiDriver
{
  public:
    static constexpr int    kWidth      = 320;
    static constexpr int    kHeight     = 240;
    static constexpr size_t kBufferSize = kWidth * kHeight * 2;

    // buffer: kBufferSize bytes, aligned to 4 bytes, in DMA_BUFFER_MEM_SECTION. Excludes this memory from the cache, call it
    // before starting audio, ADC or SD card
    void Init(uint8_t* buffer);

    // True if the last picture has been sent
    bool IsRender() const { return !busy_; }
    // Sends the picture in the background. Do not draw until IsRender() is true again
    void     Update();
    uint32_t Time() const { return send_time_; } // duration of the last transfer in ms
    uint16_t Fps() const { return fps_; }

    void Fill(uint8_t color);
    // alpha: 0 = invisible to 255 = covers the background
    void FillRect(const Rectangle& rect, uint8_t color, uint8_t alpha = 255);
    void DrawPixel(int x, int y, uint8_t color, uint8_t alpha = 255);
    void DrawLine(int x1, int y1, int x2, int y2, uint8_t color, uint8_t alpha = 255); // both ends included
    // The right and the lower edge are at x + w and y + h, the frame is w + 1 pixels wide and h + 1 pixels high
    void DrawRect(int x, int y, int w, int h, uint8_t color);
    void DrawRect(const Rectangle& r, uint8_t color) { DrawRect(r.GetX(), r.GetY(), r.GetWidth(), r.GetHeight(), color); }
    void DrawTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint8_t color);
    void FillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint8_t color);
    void DrawCircle(int x, int y, int radius, uint8_t color);
    void FillCircle(int x, int y, int radius, uint8_t color);

    // Characters from space to '~'. The text ends before a character that does not fit on the screen
    void WriteString(const char* text, int x, int y, const FontDef& font, uint8_t color = COLOR_WHITE);
    // Returns the area of the text. Text that is too wide starts at the left edge of the screen
    Rectangle WriteStringAligned(const char* text, const FontDef& font, const Rectangle& box, Alignment alignment, uint8_t color);
    static int GetStringWidth(const char* text, const FontDef& font);

  private:
    void Command(uint8_t command, const uint8_t* data = nullptr, size_t size = 0);
    void Window();
    void SendNext();
    static void Sent(void* driver, SpiHandle::Result result);
    void FillArea(int x1, int y1, int x2, int y2, uint8_t color, uint8_t alpha = 255); // x2 and y2 are not included

    SpiHandle     spi_;
    GPIO          data_command_, reset_, select_;
    uint8_t*      buffer_    = nullptr;
    volatile bool busy_      = false;
    size_t        position_  = 0; // of the next part to send
    uint32_t      start_     = 0;
    uint32_t      send_time_ = 0;
    uint32_t      second_    = 0;
    uint16_t      frames_ = 0, fps_ = 0;
};
