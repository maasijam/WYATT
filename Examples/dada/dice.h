// WYATT dada - the dice: random patterns, sounds and mix, with undo
//
// What a roll may change is set on the RANDOM page.
#pragma once

namespace app {
namespace dice {

void Roll();          // main loop
void Mark();          // before another change that can be undone, e.g. clearing a pattern
void Undo();          // back to the state before the last roll, again = forward
bool CanUndo();
bool Undone();        // the state before the roll is active

} // namespace dice
} // namespace app
