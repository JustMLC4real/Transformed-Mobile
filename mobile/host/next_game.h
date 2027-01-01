// What the host does when the game has ended and the app goes on, so that the game can start anew in it. iOS needs that: an app
// can't have a program of its own there for the game, as Android has. The game closes most things itself, but counts on Windows
// for the rest. run.cpp calls these, in this order, when the game's main thread is gone.
#pragma once

void StopSound();         // sound/game_calls.cpp
void StopMovie();         // sound/movie_calls.cpp
bool EndGameThreads();    // windows/kernel_objects.cpp: also the game's handles. False: a thread doesn't end
void DropGameObjects();   // d3d9/objects.cpp: all that the game still has of Direct3D
void ForgetWindow();      // windows/user.cpp
void ForgetInput();       // windows/input.cpp
void ForgetOnline();      // online/calls.cpp
void FreeGameMemory();    // windows/kernel_system.cpp
void PutGameMemoryBack(); // image/game_memory.cpp: the game's variables, as they were before its first line ran, and an empty heap

// Before the game is loaded.
void MakeGameHeap();
// Before its first line.
void KeepGameMemory();
