// WYATT dada - pages, buttons/encoders and TFT output
#pragma once

#include <stdint.h>

namespace app {
namespace ui {

void ProcessInput(); // buttons and encoders
void UpdateLeds();
void Render();

} // namespace ui
} // namespace app
