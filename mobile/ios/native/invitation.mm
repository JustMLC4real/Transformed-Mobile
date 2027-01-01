#include "invitation.h"
#include "menu/words.h"
#include "online/calls.h"

@implementation Invitation
{
	__weak UIViewController* _controller;
	NSTimer* _look;
}

- (instancetype)initOver:(UIViewController*)controller
{
	constexpr double kEvery = .3; // seconds
	self = [super init];
	_controller = controller;
	__weak Invitation* const weakSelf = self;
	_look = [NSTimer scheduledTimerWithTimeInterval:kEvery repeats:YES block:^(NSTimer*) { [weakSelf look]; }];
	return self;
}

- (void)stop
{
	[_look invalidate];
}

- (void)look
{
	const std::string code = CodeToSend();
	if (code.empty() || _controller.presentedViewController)
	{
		return;
	}
	const std::string message = menu::Say("Race with me in Transformed Mobile! The code is %s", {code});
	UIActivityViewController* const ways = [[UIActivityViewController alloc] initWithActivityItems:@[ @(message.c_str()) ]
																			  applicationActivities:nil];
	UIView* const view = _controller.view;
	ways.popoverPresentationController.sourceView = view; // (an iPad shows them beside something)
	ways.popoverPresentationController.sourceRect = CGRectMake(CGRectGetMidX(view.bounds), CGRectGetMidY(view.bounds), 0, 0);
	ways.popoverPresentationController.permittedArrowDirections = 0;
	[_controller presentViewController:ways animated:YES completion:nil];
}

@end
