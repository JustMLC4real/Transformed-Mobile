// The player's copy of the PC version: where it is in the app's documents, and bringing it there from a folder that the player chose.
#pragma once
#include "apple.h"
#include <functional>
#include <string>

NSString* FindGame(); // the PC version's folder, or nil

// What is wrong with that folder, for the player to read; or nothing.
std::string GameProblem(NSString* game);

// Copies what isn't there yet. told: on the main thread, so many of so many bytes; done: with what went wrong, or nothing.
void TakeGame(NSURL* from, std::function<void(int64_t, int64_t)> told, std::function<void(const std::string&)> done);
