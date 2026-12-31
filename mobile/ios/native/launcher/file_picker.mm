#include "launcher/file_picker.h"
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

@interface FilePicker : NSObject <UIDocumentPickerDelegate>
@property(nonatomic) std::function<void(NSURL*)> chosen;
@end

@implementation FilePicker

- (void)documentPicker:(UIDocumentPickerViewController*)picker didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls
{
	if (urls.count)
	{
		self.chosen(urls.firstObject);
	}
}

@end

namespace
{
	void Show(UIDocumentPickerViewController* picker, UIViewController* over, std::function<void(NSURL*)> chosen)
	{
		static FilePicker* s_waiting; // (the picker itself doesn't keep it)
		s_waiting = [FilePicker new];
		s_waiting.chosen = std::move(chosen);
		picker.delegate = s_waiting;
		[over presentViewController:picker animated:YES completion:nil];
	}

	// For testing: SASRT_CHOOSE=name;name;... are files and folders in the app's documents, one for each time that something is to be
	// chosen, as nothing can press the buttons of iOS's own screen. nil: there is none.
	NSURL* NextOfTest()
	{
		static int s_count;
		const char* const names = getenv("SASRT_CHOOSE");
		NSArray<NSString*>* const all = names ? [@(names) componentsSeparatedByString:@";"] : @[];
		if (s_count >= int(all.count))
		{
			return nil;
		}
		NSString* const documents = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES).firstObject;
		return [NSURL fileURLWithPath:[documents stringByAppendingPathComponent:all[NSUInteger(s_count++)]]];
	}

	void Pick(UIViewController* over, UTType* kind, std::function<void(NSURL*)> chosen)
	{
		if (NSURL* const named = NextOfTest())
		{
			chosen(named);
			return;
		}
		Show([[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[ kind ]], over, std::move(chosen));
	}
} // namespace

void PickFile(UIViewController* over, std::function<void(NSURL*)> chosen)
{
	Pick(over, UTTypeData, std::move(chosen));
}

void PickFolder(UIViewController* over, std::function<void(NSURL*)> chosen)
{
	Pick(over, UTTypeFolder, std::move(chosen));
}

void PickPlaceFor(UIViewController* over, NSURL* file, std::function<void(NSURL*)> done)
{
	Show([[UIDocumentPickerViewController alloc] initForExportingURLs:@[ file ] asCopy:YES], over, std::move(done));
}
