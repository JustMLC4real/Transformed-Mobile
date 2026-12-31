// What the window (user.cpp) and what is pressed in it (input.cpp) share.
#pragma once
#include "guest.h"
#include <mutex>

// An entry of a table for EXPORTS: the game's name for U_name.
#define USER_EXPORT(name) {#name, (void*)&U_##name}

extern std::mutex g_userLock; // guards the queue of messages, the fingers, the keys and the pads

u32 MessageTime(); // now, in milliseconds
