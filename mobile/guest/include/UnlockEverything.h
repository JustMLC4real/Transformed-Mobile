// Not in the original: everything that a player earns by playing is open from the start
// (guest/src/UnlockEverything.cpp).
#pragma once

class cASNProfile;

// When the start screen asked for it (SART_UNLOCKALL=1). Called by cASNProfile.cpp each time the game's lists have been
// filled in from a save, or started afresh.
void UnlockEverything(cASNProfile& profile);
