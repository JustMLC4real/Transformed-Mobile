// The controllers, as iOS knows them: for the start screen, and handed to the game as the four that Windows knows
// (XInput). And shaking, of a controller and of the device itself.
#pragma once
#include "menu/page.h"

// changed: on the main thread, when one comes or goes or does something else. From here on they can be asked for.
void WatchPads(std::function<void()> changed);

menu::Pad PadNow(); // the one that was used last

// From here on the game has them, with the buttons that the player chose (menu::PadChoice, kept in this folder), and
// shakes them.
void GivePadsToGame(const std::string& folder);
void TakePadsFromGame(); // when it has ended

bool CanDeviceShake();
// One tap, or shaking for a moment, as strong as this percentage.
void TapDevice(int percent);
void TryDeviceShake(int percent);
void TryPadShake(int percent);
