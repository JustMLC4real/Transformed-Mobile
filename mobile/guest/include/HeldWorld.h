// Not in the original: the port's two tests that hold the world still at chosen moments of a race and draw the same
// frame in several ways: the picture test (ParityTest.h) and the app's device test (guest/src/test/DeviceTest.cpp).
// Called from the game's loop in SeApp.cpp; without a test these do nothing.
#pragma once

// After each 60 Hz update.
void HeldWorld_AfterUpdate();

// True while the world stands still: the loop then runs no ticks, and no time passes for what is drawn.
bool HeldWorld_IsHeld();

// Before each frame is built.
void HeldWorld_BeforeFrame();
