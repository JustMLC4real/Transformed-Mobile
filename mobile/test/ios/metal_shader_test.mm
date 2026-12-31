// Translates every shader in a folder (*.cso or *.sm3_dxbc) to Metal's language as JustMTL does, in the ways that the game may
// want it, and has this Mac's Metal compile each. For metal_shader_test.py.
//
// usage: metal_shader_test <folder> [<folder for the texts>]
#import <Metal/Metal.h>
#include "justmtl/metal_shader.h"
#include <atomic>
#include <cstdio>
#include <map>
#include <mutex>
#include <string>

namespace
{
	enum Way
	{
		kPlain,
		kAlphaTest,
		kCompared, // with depths to compare with or to read, textures that give four texels, and a place that isn't filled
		kBlendsTwo,
		kWhole, // it is sure that it leaves out no pixel
		kWays
	};

	bool WritesColour(const shader::Program& program, int number)
	{
		for (const shader::Instruction& instruction : program.instructions)
		{
			if (instruction.hasTarget && instruction.target.file == shader::File::kPixelOut &&
				instruction.target.index == number)
			{
				return true;
			}
		}
		return false;
	}

	bool IsTried(int way, const shader::Program& program)
	{
		return way == kPlain ||
			   (program.stage == shader::Stage::kPixel && (way != kBlendsTwo || WritesColour(program, 1)));
	}

	justmtl::Variant VariantOf(int way, const shader::Program& program)
	{
		const int kGreaterEqual = 7;
		justmtl::Variant variant;
		variant.alphaTest = way == kAlphaTest || way == kCompared ? kGreaterEqual : 0;
		variant.roundsAlpha = way == kAlphaTest;
		variant.blendsTwo = way == kBlendsTwo;
		variant.absent = way == kCompared ? 2 : 0;
		variant.isWhole = way == kWhole;
		for (int i = 0; way == kCompared && i < shader::kSamplers; ++i)
		{
			const bool isFlat = program.samplers[i] == shader::TextureKind::k2D;
			variant.compared |= (isFlat && i % 3 == 0) << i;
			variant.fours |= (isFlat && i % 3 == 1) << i;
			variant.depths |= (isFlat && i % 3 != 0) << i;
		}
		return variant;
	}
} // namespace

int main(int count, char** arguments)
{
	@autoreleasepool
	{
		if (count < 2)
		{
			puts("usage: metal_shader_test <folder> [<folder for the texts>]");
			return 2;
		}
		id<MTLDevice> const device = MTLCreateSystemDefaultDevice();
		MTLCompileOptions* const options = [MTLCompileOptions new];
		options.languageVersion = MTLLanguageVersion2_4; // that of iOS 15
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
		options.fastMathEnabled = NO; // (what iOS 15 has)
		options.preserveInvariance = YES;
		NSString* const folder = @(arguments[1]);
		NSString* const out = count > 2 ? @(arguments[2]) : nil;
		NSMutableArray<NSString*>* const names = [NSMutableArray new];
		for (NSString* name in [NSFileManager.defaultManager contentsOfDirectoryAtPath:folder error:nil])
		{
			if ([@[ @"cso", @"sm3_dxbc" ] containsObject:name.pathExtension])
			{
				[names addObject:name];
			}
		}
		std::atomic<int> made{0}, wrong{0}, unread{0};
		std::mutex lock;
		std::mutex* const telling = &lock;
		std::map<std::string, int> kinds;
		std::map<std::string, int>* const kindsOfErrors = &kinds;
		std::atomic<int>*const madeCount = &made, *const wrongCount = &wrong, *const unreadCount = &unread;
		dispatch_apply(names.count, DISPATCH_APPLY_AUTO, ^(size_t number) {
			NSData* const data = [NSData dataWithContentsOfFile:[folder stringByAppendingPathComponent:names[number]]];
			const auto tell = [&](const std::string& error)
			{
				std::lock_guard<std::mutex> hold(*telling);
				if ((*kindsOfErrors)[error]++ == 0)
				{
					printf("%s: %s\n", names[number].UTF8String, error.c_str());
				}
			};
			shader::Program program;
			std::string error;
			if (!shader::Parse(static_cast<const uint32_t*>(data.bytes), data.length / 4, program, error))
			{
				++*unreadCount;
				tell(error);
				return;
			}
			shader::KeepPreciseWhereItShows(program);
			for (int way = 0; way < kWays; ++way)
			{
				if (!IsTried(way, program))
				{
					continue;
				}
				++*madeCount;
				const justmtl::Shader shader = justmtl::Translate(program, VariantOf(way, program), {}, error);
				if (shader.text.empty())
				{
					++*wrongCount;
					tell("not translated: " + error);
					continue;
				}
				NSString* const text = @(shader.text.c_str());
				if (out)
				{
					NSString* const name = [NSString stringWithFormat:@"%@-%d.metal", names[number].stringByDeletingPathExtension, way];
					[text writeToFile:[out stringByAppendingPathComponent:name] atomically:NO encoding:NSUTF8StringEncoding error:nil];
				}
				NSError* problem = nil;
				id<MTLLibrary> const library = [device newLibraryWithSource:text options:options error:&problem];
				if (![library newFunctionWithName:@(justmtl::kFunctionName)])
				{
					++*wrongCount;
					tell(problem.localizedDescription.UTF8String ?: "no function");
				}
			}
		});
		printf("%lu shaders, %d not read; %d texts, %d wrong, on %s\n", (unsigned long)names.count, int(unread), int(made),
			int(wrong), device.name.UTF8String);
		return wrong || unread || !names.count;
	}
}
