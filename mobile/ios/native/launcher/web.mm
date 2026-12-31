#include "launcher/web.h"
#include "guest.h"
#include <algorithm>
#include <cstring>
#include <sstream>

namespace
{
	template<class Kind> Kind* As(id value)
	{
		return [value isKindOfClass:[Kind class]] ? value : nil;
	}

	std::string Text(id value)
	{
		return As<NSString>(value).UTF8String ?: "";
	}

	// Such as 1.10 against 1.9.
	bool IsNewer(const std::string& version, const std::string& other)
	{
		return [@(version.c_str()) compare:@(other.c_str()) options:NSNumericSearch] == NSOrderedDescending;
	}

	// What the text has under its heading "What is new", without the signs of its layout; without that heading, all of it.
	std::string NewsIn(const std::string& notes)
	{
		std::string all, news;
		bool isNews = false;
		std::istringstream lines(notes);
		for (std::string line; std::getline(lines, line);)
		{
			if (line[0] == '#')
			{
				isNews = line.find("What is new") != std::string::npos;
				continue;
			}
			std::string text = line.rfind("* ", 0) == 0 ? "-" + line.substr(1) : line;
			text.erase(std::remove_if(text.begin(), text.end(), [](char c) { return strchr("*`>\r", c) && c; }), text.end());
			if (text.find_first_not_of(' ') != std::string::npos)
			{
				all += text + "\n";
				news += isNews ? text + "\n" : "";
			}
		}
		return news.empty() ? all : news;
	}
} // namespace

void ReadPage(const std::string& address, std::function<void(id)> then)
{
	NSMutableURLRequest* const request = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:@(address.c_str())]
																 cachePolicy:NSURLRequestReloadIgnoringLocalCacheData
															 timeoutInterval:8];
	[request setValue:@"SASRT" forHTTPHeaderField:@"User-Agent"];
	[[NSURLSession.sharedSession dataTaskWithRequest:request
								   completionHandler:^(NSData* data, NSURLResponse* response, NSError* error) {
									   const bool isGood = [(NSHTTPURLResponse*)response statusCode] == 200 && data;
									   if (!isGood)
									   {
										   Log("can't read %s: %s", address.c_str(), error.localizedDescription.UTF8String ?: "");
									   }
									   id const read =
										   isGood ? [NSJSONSerialization JSONObjectWithData:data options:0 error:nil] : nil;
									   dispatch_async(dispatch_get_main_queue(), ^{ then(read); });
								   }] resume];
}

void OpenPage(const std::string& address)
{
	[UIApplication.sharedApplication openURL:[NSURL URLWithString:@(address.c_str())] options:@{} completionHandler:nil];
}

std::optional<Release> NewerRelease(id page, const std::string& version)
{
	NSDictionary* const its = As<NSDictionary>(page);
	Release release;
	release.version = Text(its[@"tag_name"]);
	release.version.erase(0, release.version.find_first_of("0123456789"));
	release.news = NewsIn(Text(its[@"body"]));
	release.page = Text(its[@"html_url"]);
	bool isForIos = false;
	for (id const file in As<NSArray>(its[@"assets"]))
	{
		isForIos |= bool([As<NSString>(As<NSDictionary>(file)[@"name"]) hasSuffix:@".ipa"]);
	}
	return isForIos && IsNewer(release.version, version) ? std::optional(release) : std::nullopt;
}

std::vector<KnownProblem> KnownProblemsOf(id list, const std::string& chip, const std::string& language)
{
	std::vector<KnownProblem> found;
	for (id const one in As<NSArray>(list))
	{
		NSDictionary* const problem = As<NSDictionary>(one);
		NSArray* const pieces = As<NSArray>(problem[@"device"]);
		bool isHere = pieces.count > 0;
		for (id const piece in pieces)
		{
			isHere &= chip.find(Text(piece)) != std::string::npos;
		}
		NSDictionary* const texts = As<NSDictionary>(problem[@"what"]);
		if (isHere && texts)
		{
			found.push_back({As<NSNumber>(problem[@"issue"]).intValue, Text(texts[@(language.c_str())] ?: texts[@"en"])});
		}
	}
	return found;
}
