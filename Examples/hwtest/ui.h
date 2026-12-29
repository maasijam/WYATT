// WYATT hwtest - pages, buttons, encoders, LED and display
#pragma once

#include "app.h"

namespace app {
namespace ui {

enum Page { PG_SUMMARY, PG_CONTROLS, PG_CV, PG_AUDIO, PG_MIDI, PG_CARD, PG_MEMORY, PG_DISPLAY, PG_COUNT };

void ProcessInput();
void UpdateLed();
void Render();
Page CurrentPage();

} // namespace ui
} // namespace app
