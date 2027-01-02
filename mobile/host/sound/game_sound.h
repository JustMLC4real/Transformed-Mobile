// What the functions for the game's sound, those for its movies and the graphics need of each other.
#pragma once

void StartSound();                // the engine and its thread, once
void AddSoundOfMovie(float* out); // to the next buffer of the sound; called by its thread
void MovieFrameShown();           // a frame went to the screen
