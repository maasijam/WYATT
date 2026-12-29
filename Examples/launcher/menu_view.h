// WYATT launcher - drawing of the menu
#pragma once
#include <cstdint>

namespace view {

static constexpr int kRows = 7;

struct Row {
    const char* name;
    uint32_t    size;
    bool        internal;
    bool        last;   // started last
};

struct Menu {
    Row         row[kRows];   // visible part of the list
    int         rows;
    int         first;        // index of the first visible row
    int         total;
    int         sel;          // selected index in the whole list
    int         countdown;    // seconds until the start, -1 = off
    int         bar;          // remaining time 0..100
    const char* message;      // "" = none
    bool        error;
};

void DrawMenu(const Menu& m, const char* version);
void DrawProgress(const char* name, const char* text, int percent);

} // namespace view
