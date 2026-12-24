#pragma once

namespace p2a {

// Keyboard input through a subclass of the game window, so mod keys can be kept from the game
// (and the mod menu can take all keys while it is open). Call InputTick every frame.
void InputTick();
void InputRemove();
bool InputInstalled();

} // namespace p2a
