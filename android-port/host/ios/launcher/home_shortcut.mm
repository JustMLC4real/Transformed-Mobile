#include "launcher/home_shortcut.h"
#include "guest.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

namespace
{
	NSData* PictureOf(UIImage* icon)
	{
		constexpr CGFloat kSize = 180; // pixels: the largest that a home screen shows
		UIGraphicsImageRendererFormat* const format = [UIGraphicsImageRendererFormat preferredFormat];
		format.scale = 1;
		UIGraphicsImageRenderer* const renderer = [[UIGraphicsImageRenderer alloc] initWithSize:CGSizeMake(kSize, kSize)
																						 format:format];
		return [renderer PNGDataWithActions:^(UIGraphicsImageRendererContext*) {
			[icon drawInRect:CGRectMake(0, 0, kSize, kSize)];
		}];
	}

	NSData* ProfileFor(UIImage* icon, const std::string& about)
	{
		NSString* const name = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleDisplayName"];
		NSDictionary* const shortcut = @{
			@"PayloadType" : @"com.apple.webClip.managed",
			@"PayloadVersion" : @1,
			@"PayloadIdentifier" : @"nl.sasrt.shortcut.icon",
			@"PayloadUUID" : NSUUID.UUID.UUIDString,
			@"PayloadDisplayName" : name,
			@"Label" : name,
			@"Icon" : PictureOf(icon),
			@"URL" : @"transformed-mobile://open",
			@"IsRemovable" : @YES,
			@"TargetApplicationBundleIdentifier" : NSBundle.mainBundle.bundleIdentifier,
			@"FullScreen" : @YES, // (else Safari comes in between)
			@"Precomposed" : @YES,
		};
		NSDictionary* const profile = @{
			@"PayloadType" : @"Configuration",
			@"PayloadVersion" : @1,
			@"PayloadIdentifier" : @"nl.sasrt.shortcut",
			@"PayloadUUID" : NSUUID.UUID.UUIDString,
			@"PayloadDisplayName" : name,
			@"PayloadDescription" : @(about.c_str()),
			@"PayloadContent" : @[ shortcut ],
		};
		return [NSPropertyListSerialization dataWithPropertyList:profile
														  format:NSPropertyListXMLFormat_v1_0
														 options:0
														   error:nil];
	}

	void SendAll(int to, const void* data, size_t size)
	{
		const char* at = static_cast<const char*>(data);
		while (size)
		{
			const ssize_t sent = send(to, at, size, 0);
			if (sent <= 0)
			{
				return;
			}
			at += sent;
			size -= size_t(sent);
		}
	}

	// Waits a second for it.
	bool HasSomething(int socket)
	{
		pollfd look = {socket, POLLIN, 0};
		return poll(&look, 1, 1000) > 0;
	}

	// Gives the profile to whoever asks, which only this device can. Safari may ask more than once.
	void Serve(int server, NSData* profile)
	{
		const int client = accept(server, nullptr, nullptr);
		if (client < 0)
		{
			return;
		}
		char asked[4096];
		if (HasSomething(client))
		{
			recv(client, asked, sizeof(asked), 0);
		}
		const std::string head = "HTTP/1.1 200 OK\r\nContent-Type: application/x-apple-aspen-config\r\nContent-Length: " +
								 std::to_string(profile.length) + "\r\nConnection: close\r\n\r\n";
		SendAll(client, head.data(), head.size());
		SendAll(client, profile.bytes, profile.length);
		close(client);
	}

	// Gives the port, or 0.
	int Listen(int& server)
	{
		server = socket(AF_INET, SOCK_STREAM, 0);
		sockaddr_in address = {};
		address.sin_family = AF_INET;
		address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		socklen_t size = sizeof(address);
		const bool isOpen = server >= 0 && !bind(server, reinterpret_cast<sockaddr*>(&address), size) &&
							!listen(server, 4) && !getsockname(server, reinterpret_cast<sockaddr*>(&address), &size);
		return isOpen ? ntohs(address.sin_port) : 0;
	}
} // namespace

bool OfferShortcut(UIImage* icon, const std::string& about)
{
	constexpr int kStays = 25; // seconds: iOS lets the app go on for about 30 behind Safari
	int server = -1;
	const int port = Listen(server);
	if (!port)
	{
		Log("no shortcut: %s", strerror(errno));
		close(server);
		return false;
	}
	NSData* const profile = ProfileFor(icon, about);
	UIApplication* const app = UIApplication.sharedApplication;
	const UIBackgroundTaskIdentifier stay = [app beginBackgroundTaskWithExpirationHandler:nil];
	std::thread(
		[=]
		{
			for (const NSTimeInterval end = CACurrentMediaTime() + kStays; CACurrentMediaTime() < end;)
			{
				if (HasSomething(server))
				{
					Serve(server, profile);
				}
			}
			close(server);
			dispatch_async(dispatch_get_main_queue(), ^{ [app endBackgroundTask:stay]; });
		})
		.detach();
	NSString* const page = [NSString stringWithFormat:@"http://127.0.0.1:%d/SonicTransformed.mobileconfig", port];
	[app openURL:[NSURL URLWithString:page] options:@{} completionHandler:nil];
	return true;
}
