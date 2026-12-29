#include "app_start.h"
#include "run.h"
#include <fcntl.h>
#include <sstream>
#include <stdlib.h>
#include <unistd.h>

std::string TextOf(JNIEnv* env, jstring string)
{
	const char* const letters = env->GetStringUTFChars(string, nullptr);
	const std::string text = letters;
	env->ReleaseStringUTFChars(string, letters);
	return text;
}

void LogToFile(const std::string& path)
{
	const int file = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0660);
	if (file >= 0)
	{
		g_logFile = file;
		dup2(file, STDOUT_FILENO);
		dup2(file, STDERR_FILENO);
	}
}

std::vector<std::string> ReadOptions(const std::string& options)
{
	std::vector<std::string> arguments;
	std::istringstream words(options);
	for (std::string word; words >> word;)
	{
		const size_t equals = word.find('=');
		if (word[0] == '-')
		{
			arguments.push_back(word);
		}
		else if (equals != std::string::npos)
		{
			setenv(word.substr(0, equals).c_str(), word.substr(equals + 1).c_str(), 1);
		}
	}
	return arguments;
}
