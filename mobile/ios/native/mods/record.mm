#include "mods/record.h"

namespace mods
{
	namespace
	{
		std::string Trimmed(NSString* text)
		{
			return [text stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet].UTF8String ?: "";
		}
	} // namespace

	NSString* const kInShort = @"inShort";

	ModPointer ModOf(NSDictionary* record)
	{
		const auto mod = std::make_shared<Mod>();
		mod->id = As<NSNumber>(record[@"_idRow"]).intValue;
		mod->name = Trimmed(As<NSString>(record[@"_sName"]));
		if (!mod->id || mod->name.empty())
		{
			return nullptr;
		}
		mod->inShort = Text(record[kInShort]);
		mod->maker = Text(As<NSDictionary>(record[@"_aSubmitter"])[@"_sName"]);
		mod->likes = As<NSNumber>(record[@"_nLikeCount"]).intValue;
		mod->views = As<NSNumber>(record[@"_nViewCount"]).intValue;
		for (id const each in As<NSArray>(As<NSDictionary>(record[@"_aPreviewMedia"])[@"_aImages"]))
		{
			NSDictionary* const image = As<NSDictionary>(each);
			const std::string folder = Text(image[@"_sBaseUrl"]) + "/", whole = Text(image[@"_sFile"]);
			const std::string small = Text(image[@"_sFile530"] ?: image[@"_sFile220"]);
			mod->smallPictures.push_back(folder + (small.empty() ? whole : small));
			mod->pictures.push_back(folder + whole);
		}
		NSData* const json = [NSJSONSerialization dataWithJSONObject:record options:0 error:nil];
		mod->record.assign(static_cast<const char*>(json.bytes), json.length);
		return mod;
	}
} // namespace mods
