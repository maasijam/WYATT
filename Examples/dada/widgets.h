// WYATT dada - building blocks of the display: boxes, bars, buttons, the step grid and the graphs of the SOUND page
#pragma once

#include <stdint.h>
#include "app.h"
#include "grays.h"

extern FontDef Font_9x14; // oled_font_9x14.c (X11 9x15 Fixed, Public Domain)

namespace app {
namespace ui {

static constexpr int kBoxW = 68, kBoxH = 36;
constexpr int        ColumnX(int pos) { return 20 + pos * 75; } // above each other: display column, encoder, pot, slot

void ValueBox(int x, int y, const char* label, const char* value, TFT_COLOR value_color = COLOR_WHITE);
void Bar(int x, int y, const char* label, int value);                         // 0..100
void BipolarBar(int x, int y, const char* label, int value, int range = 100); // -range..range
void InfoBox(int x, int y, int w, const char* label, const char* value, TFT_COLOR color);
void Button(int pos, const char* label, bool enabled);
// value: including the modulation. waiting: position of the real pot while it has not picked up the value yet (red line),
// -1 = none. setting: the value to pick up (empty frame, only drawn while waiting and if it differs from value)
void Pot(int pos, float value, float setting, bool bipolar, const char* label, const char* hint, float waiting);
void Meter(int x, int y, int w, int h, float level, bool active);
void Title(const char* text);
void RowMarker(int y, bool selected);

const char* SlotName(int slot); // sound or file name, up to 11 characters
void        SlotStrip(int selected); // one tab per slot at the top, -1 = none is marked

void StepGrid(int track, int cursor);
void SoundGraph(int slot, int x, int y, int w, int h);
void Dice(int x, int y, int size, int eyes, TFT_COLOR color);

} // namespace ui
} // namespace app
