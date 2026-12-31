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

	void Pick(UIViewController* over, UTType* kind, std::function<void(NSURL*)> chosen)
	{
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
