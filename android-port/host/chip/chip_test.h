// The app's test of the graphics chip (chip_test.cpp).
#pragma once
#include <string>

// Paints the pictures of probes.cpp and writes what came out to a file: a line for each, <name>=<how much is wrong>,
// and "done" at the end. "trying=<name>" is there while one is painted, as the chip may hang on it, or the driver
// crash.
void TestChip(const std::string& resultPath);
