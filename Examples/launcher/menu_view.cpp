// WYATT launcher - drawing of the menu
#include "menu_view.h"
#include "grays.h"
#include "tft.h"
#include <cstdio>
#include <cstring>

extern FontDef Font_9x14; // oled_font_9x14.c (X11 9x15 Fixed, Public Domain)

namespace view {

// file name without ".bin", shortened to max characters
static void title(char* out, const char* name, int max)
{
    int len = (int)std::strlen(name) - 4;
    if (len < 1) len = (int)std::strlen(name);
    const bool cut = len > max;
    if (cut) len = max - 2;
    std::memcpy(out, name, len);
    std::strcpy(out + len, cut ? ".." : "");
}

static void header(const char* right)
{
    tft.Fill(COLOR_BLACK);
    tft.WriteString("WYATT", 8, 8, Font_11x18, COLOR_YELLOW);
    tft.WriteStringAligned(right, Font_7x10, Rectangle(200, 8, 112, 18), Alignment::centeredRight, kGrayText);
}

void DrawMenu(const Menu& m, const char* version)
{
    char txt[72];
    header(version);
    tft.WriteString("Select firmware", 74, 11, Font_9x14, COLOR_WHITE);

    const int y0 = 36, lh = 21;
    for (int i = 0; i < m.rows; i++) {
        const Row&    r   = m.row[i];
        const int     y   = y0 + i * lh;
        const bool    sel = m.first + i == m.sel;
        const uint8_t c   = sel ? COLOR_BLACK : COLOR_WHITE;
        if (sel) tft.FillRect(Rectangle(4, y, 304, lh - 1), COLOR_YELLOW);
        if (r.last) tft.FillRect(Rectangle(9, y + 7, 6, 6), sel ? COLOR_BLACK : COLOR_YELLOW);
        title(txt, r.name, 23);
        tft.WriteString(txt, 22, y + 3, Font_9x14, c);
        if (r.internal) std::strcpy(txt, "internal");
        else std::snprintf(txt, sizeof(txt), "%u KB", (unsigned)((r.size + 1023) / 1024));
        tft.WriteStringAligned(txt, Font_7x10, Rectangle(236, y, 66, lh - 1), Alignment::centeredRight,
                               sel ? COLOR_BLACK : kGrayText);
    }
    // scroll bar
    if (m.total > kRows) {
        const int h = kRows * lh;
        tft.FillRect(Rectangle(313, y0, 3, h), kGrayFill);
        tft.FillRect(Rectangle(313, y0 + h * m.first / m.total, 3, h * kRows / m.total), kGrayText);
    }

    if (m.message[0])
        tft.WriteStringAligned(m.message, Font_9x14, Rectangle(0, m.total ? 187 : 90, 320, 16), Alignment::centered,
                               m.error ? COLOR_RED : COLOR_WHITE);
    if (m.countdown >= 0) {
        std::snprintf(txt, sizeof(txt), "Starts in %d s", m.countdown);
        tft.WriteStringAligned(txt, Font_7x10, Rectangle(0, 205, 320, 12), Alignment::centered, COLOR_WHITE);
        if (m.bar > 0) tft.FillRect(Rectangle(4, 219, 304 * m.bar / 100 + 1, 3), COLOR_YELLOW);
    }
    tft.WriteStringAligned(m.total ? "ENC1 turn: select   push: start   SHIFT: rescan" : "SHIFT: rescan", Font_6x8,
                           Rectangle(0, 228, 320, 10), Alignment::centered, kGrayText);
}

void DrawProgress(const char* name, const char* text, int percent)
{
    char txt[40];
    header("");
    title(txt, name, 26);
    tft.WriteStringAligned(txt, Font_11x18, Rectangle(0, 80, 320, 20), Alignment::centered, COLOR_YELLOW);
    tft.WriteStringAligned(text, Font_9x14, Rectangle(0, 112, 320, 16), Alignment::centered, COLOR_WHITE);
    tft.FillRect(Rectangle(40, 140, 240, 6), kGrayFill);
    if (percent > 0) tft.FillRect(Rectangle(40, 140, 240 * percent / 100, 6), COLOR_YELLOW);
}

} // namespace view
