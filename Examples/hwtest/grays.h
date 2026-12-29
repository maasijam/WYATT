// Gray tones of the display by purpose. The WYATT display library has four: COLOR_DARK_GRAY (0x30), COLOR_GRAY (0x60),
// COLOR_MEDIUM_GRAY (0x90) and COLOR_LIGHT_GRAY (0xB0). On the module the two dark ones are hardly visible from most
// angles, therefore texts, frames and lines use only the two bright ones
#pragma once
#include "Tft/ui_driver.hpp"

static constexpr TFT_COLOR kGrayText  = COLOR_LIGHT_GRAY;  // secondary texts
static constexpr TFT_COLOR kGrayOff   = COLOR_MEDIUM_GRAY; // inactive: empty slots, switched off, not selected
static constexpr TFT_COLOR kGrayFrame = COLOR_MEDIUM_GRAY; // frames and lines
static constexpr TFT_COLOR kGrayFill  = COLOR_GRAY;        // areas behind white text
