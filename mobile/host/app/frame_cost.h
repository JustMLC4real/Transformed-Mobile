// What a frame costs the processor and the video chip (frame_cost.cpp), and the two that use it. Only in the app.
#pragma once
#include <cstdint>
#include <vector>

// The threads that make a frame, by Android's numbers. To be called on the drawing thread.
std::vector<int32_t> WorkThreads();

int64_t ThreadTime(int32_t thread); // the nanoseconds of processor time it has used, or 0

// Both on the drawing thread, after every frame.
void HintFrame(); // performance_hints.cpp
void TestFrame(); // device_test.cpp
