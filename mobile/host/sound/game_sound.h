// What the functions for the game's sound and those for its movies need of each other.
#pragma once

void StartSound();                // the engine and its thread, once
void AddSoundOfMovie(float* out); // to the next buffer of the sound; called by its thread
