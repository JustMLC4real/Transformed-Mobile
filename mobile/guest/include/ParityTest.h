// Not in the original: a test that holds the world still at chosen moments of a race and saves the same frame drawn in
// several ways (guest/src/test/ParityTest.cpp). Called by HeldWorld_* (guest/src/test/DeviceTest.cpp); it does
// nothing unless SART_PARITY is set.
#pragma once

// After each 60 Hz update.
void ParityTest_AfterUpdate();

// True while the world stands still: the loop then runs no ticks, and no time passes for what is drawn.
bool ParityTest_HoldsWorld();

// Before each frame is built.
void ParityTest_BeforeFrame();
