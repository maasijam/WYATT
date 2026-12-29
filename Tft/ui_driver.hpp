// WYATT display - colors, fonts and geometry
//
// Copyright (c) 2026 maasijam, MIT License
#pragma once

#include "daisy_seed.h"
#include "hid/disp/graphics_common.h"
#include "util/oled_fonts.h"

using daisy::Rectangle;

// The values are in the table in ili9341_ui_driver.cpp, in the same order
enum TFT_COLOR
{
    COLOR_BLACK = 0,
    COLOR_WHITE,
    COLOR_BLUE,
    COLOR_DARK_BLUE,
    COLOR_CYAN,
    COLOR_YELLOW,
    COLOR_DARK_YELLOW,
    COLOR_ORANGE,
    COLOR_RED,
    COLOR_DARK_RED,
    COLOR_GREEN,
    COLOR_DARK_GREEN,
    COLOR_LIGHT_GREEN,
    COLOR_GRAY,
    COLOR_DARK_GRAY,
    COLOR_LIGHT_GRAY,
    COLOR_MEDIUM_GRAY,
    COLOR_ABL_BG,
    COLOR_ABL_LINE,
    COLOR_ABL_D_LINE,
    COLOR_ABL_L_GRAY,
    COLOR_ABL_M_GRAY,
    COLOR_PINK,
    NUMBER_OF_TFT_COLORS
};
