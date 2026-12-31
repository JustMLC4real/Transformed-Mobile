// What the app reads from its page on GitHub: whether there is a new version, and which problems are known. Nothing
// about the player or the device is sent.
#pragma once
#include "apple.h"
#include <functional>
#include <optional>
#include <string>

// then: on the main thread, with what JSON says there; nil when it could not be read.
void ReadPage(const std::string& address, std::function<void(id)> then);

// Opens it in the player's browser.
void OpenPage(const std::string& address);

// A version of the app, as GitHub's page of releases tells of it.
struct Release
{
	std::string version, news, page;
};

// The one on that page, when it is for iOS (it has an .ipa) and newer than this version.
std::optional<Release> NewerRelease(id page, const std::string& version);

// The problems that were reported already of devices with this graphics chip: the number of the report, and what is
// wrong.
struct KnownProblem
{
	int issue;
	std::string what;
};

std::vector<KnownProblem> KnownProblemsOf(id list, const std::string& chip, const std::string& language);
