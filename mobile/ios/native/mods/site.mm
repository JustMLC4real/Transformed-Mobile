#include "mods/site.h"
#include "json.h"
#import <CommonCrypto/CommonDigest.h>
#include <cstdio>
#include <stdexcept>

#pragma clang diagnostic ignored "-Wdeprecated-declarations" // (MD5 is all that the site gives)

namespace
{
	constexpr int kGood = 200, kGoodPart = 206;

	NSMutableURLRequest* RequestOf(const std::string& address)
	{
		constexpr double kLongestWait = 20; // seconds without anything
		NSMutableURLRequest* const request = [NSMutableURLRequest requestWithURL:[NSURL URLWithString:@(address.c_str())]
																	 cachePolicy:NSURLRequestUseProtocolCachePolicy
																 timeoutInterval:kLongestWait];
		request.HTTPShouldHandleCookies = NO;
		[request setValue:@"SASRT" forHTTPHeaderField:@"User-Agent"];
		return request;
	}

	[[noreturn]] void FailToRead(const std::string& address, NSURLResponse* response, NSError* error)
	{
		const long code = As<NSHTTPURLResponse>(response).statusCode;
		Log("can't read %s", address.c_str());
		throw std::runtime_error(error && code != kGood && code ? "HTTP " + std::to_string(code)
								 : error						? error.localizedDescription.UTF8String
																: "HTTP " + std::to_string(code));
	}
} // namespace

// A file that comes in, block after block, on a queue of its own. One that stopped halfway can be asked for again: from there on.
@interface IncomingFile : NSObject <NSURLSessionDataDelegate>
{
@public
	std::function<bool(int64_t)> goOn;
	FILE* to;
	dispatch_semaphore_t done;
	NSURLResponse* response;
	NSError* error;
	int64_t bytes;
	bool isStopped, isFull;
	CC_MD5_CTX sum;
}
@end

@implementation IncomingFile

- (void)URLSession:(NSURLSession*)session
			  dataTask:(NSURLSessionDataTask*)task
	didReceiveResponse:(NSURLResponse*)its
	 completionHandler:(void (^)(NSURLSessionResponseDisposition))answer
{
	response = its;
	const long code = As<NSHTTPURLResponse>(its).statusCode;
	if (code == kGood && bytes) // (the site doesn't go on, but starts again)
	{
		rewind(to);
		bytes = 0;
		CC_MD5_Init(&sum);
	}
	answer(code == kGood || (code == kGoodPart && bytes) ? NSURLSessionResponseAllow : NSURLSessionResponseCancel);
}

- (void)URLSession:(NSURLSession*)session dataTask:(NSURLSessionDataTask*)task didReceiveData:(NSData*)data
{
	[data enumerateByteRangesUsingBlock:^(const void* block, NSRange range, BOOL*) {
		self->isFull |= fwrite(block, 1, range.length, self->to) != range.length;
		CC_MD5_Update(&self->sum, block, CC_LONG(range.length));
	}];
	bytes += int64_t(data.length);
	isStopped = !goOn(bytes);
	if (isStopped || isFull)
	{
		[task cancel];
	}
}

- (void)URLSession:(NSURLSession*)session task:(NSURLSessionTask*)task didCompleteWithError:(NSError*)its
{
	error = its;
	dispatch_semaphore_signal(done);
}

@end

namespace mods
{
	NSData* ReadSite(const std::string& address, size_t most)
	{
		__block NSData* data;
		__block NSURLResponse* response;
		__block NSError* error;
		const dispatch_semaphore_t done = dispatch_semaphore_create(0);
		[[NSURLSession.sharedSession dataTaskWithRequest:RequestOf(address)
									   completionHandler:^(NSData* its, NSURLResponse* answer, NSError* problem) {
										   data = its;
										   response = answer;
										   error = problem;
										   dispatch_semaphore_signal(done);
									   }] resume];
		dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
		if (error || As<NSHTTPURLResponse>(response).statusCode != kGood || data.length > most)
		{
			FailToRead(address, response, error);
		}
		return data;
	}

	namespace
	{
		constexpr int kMostTries = 15, kBetweenTries = 4; // seconds: about a minute without the site

		// The connection is gone: not that the site has an answer that is no file, or that it was stopped here.
		bool IsBroken(const IncomingFile* file)
		{
			return file->error && file->error.code != NSURLErrorCancelled && !file->isStopped;
		}

		bool WaitToTryAgain(IncomingFile* file)
		{
			for (int second = 0; second < kBetweenTries && !file->isStopped; ++second)
			{
				sleep(1);
				file->isStopped = !file->goOn(file->bytes);
			}
			return !file->isStopped;
		}

		// From where it was.
		void FetchOnce(NSURLSession* session, const std::string& address, IncomingFile* file)
		{
			NSMutableURLRequest* const request = RequestOf(address);
			if (file->bytes)
			{
				Log("going on with %s from %lld", address.c_str(), (long long)file->bytes);
				[request setValue:@(("bytes=" + std::to_string(file->bytes) + "-").c_str()) forHTTPHeaderField:@"Range"];
			}
			file->error = nil;
			[[session dataTaskWithRequest:request] resume];
			dispatch_semaphore_wait(file->done, DISPATCH_TIME_FOREVER);
		}
	} // namespace

	std::string FetchFile(const std::string& address, const std::string& to, const std::function<bool(int64_t)>& goOn)
	{
		IncomingFile* const file = [IncomingFile new];
		file->goOn = goOn;
		file->to = fopen(to.c_str(), "wb");
		file->done = dispatch_semaphore_create(0);
		if (!file->to)
		{
			throw std::runtime_error(to);
		}
		CC_MD5_Init(&file->sum);
		NSURLSessionConfiguration* const plain = NSURLSessionConfiguration.ephemeralSessionConfiguration;
		NSURLSession* const session = [NSURLSession sessionWithConfiguration:plain delegate:file delegateQueue:nil];
		FetchOnce(session, address, file);
		for (int tries = 0; file->bytes && IsBroken(file) && tries < kMostTries && WaitToTryAgain(file); ++tries)
		{
			const int64_t before = file->bytes;
			FetchOnce(session, address, file);
			tries = file->bytes > before ? 0 : tries;
		}
		[session finishTasksAndInvalidate];
		const bool isWritten = !fclose(file->to) && !file->isFull;
		if (file->isStopped)
		{
			return "";
		}
		if (!file->bytes && IsBroken(file))
		{
			throw SiteIsAway(file->error.localizedDescription.UTF8String);
		}
		if (file->error || !isWritten)
		{
			FailToRead(address, file->response, file->error);
		}
		unsigned char sum[CC_MD5_DIGEST_LENGTH];
		CC_MD5_Final(sum, &file->sum);
		std::string text;
		for (const unsigned char byte : sum)
		{
			char digits[3];
			snprintf(digits, sizeof digits, "%02x", byte);
			text += digits;
		}
		return text;
	}
} // namespace mods
