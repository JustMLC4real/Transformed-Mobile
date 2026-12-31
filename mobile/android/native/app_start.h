// What the app's processes begin with: text from Java, the log, and the options.
#pragma once
#include <jni.h>
#include <string>
#include <vector>

std::string TextOf(JNIEnv* env, jstring string);

// From here on all that is told goes to this file.
void LogToFile(const std::string& path);

// The options are words: -something goes to the game, NAME=value is put in the environment. Gives the former.
std::vector<std::string> ReadOptions(const std::string& options);
