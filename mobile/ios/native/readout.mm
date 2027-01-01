#include "readout.h"
#include "battery_heat.h"
#include "game_screen.h"
#include "guest.h"
#include "menu/letters.h"
#include <exception>
#include <mach/mach.h>
#include <memory>

namespace
{
	enum Numbers
	{
		kWithMemory = 2,
		kWithWarmth = 3
	};

	std::string Memory()
	{
		task_vm_info_data_t info = {};
		mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
		task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count);
		char text[32];
		snprintf(text, sizeof(text), "   %.2f GB", double(info.phys_footprint) / (1 << 30));
		return text;
	}

	std::string Warmth()
	{
		if (const std::optional<float> degrees = BatteryDegrees())
		{
			return "   " + std::to_string(std::lround(*degrees)) + "°C";
		}
		return "   HEAT " + std::to_string(int(NSProcessInfo.processInfo.thermalState) + 1) + "/4";
	}
} // namespace

// It is a view of its own over the picture, so the game itself has nothing to do for it.
@interface ReadoutView : UIView
@end

@implementation ReadoutView
{
	std::unique_ptr<menu::Letters> _letters;
	int _numbers, _framesBefore;
	CFTimeInterval _timeBefore; // 0: nothing to compare with
	std::string _text;
}

- (instancetype)initOver:(UIView*)view numbers:(int)numbers pictures:(const std::string&)pictures
{
	const CGSize size = view.bounds.size;
	if (self = [super initWithFrame:CGRectMake(size.width * .2, 0, size.width * .6, size.height * .04)])
	{
		_letters = std::make_unique<menu::Letters>(pictures, "bold");
		_numbers = numbers;
		self.opaque = NO;
		self.userInteractionEnabled = NO;
		__weak ReadoutView* const weakSelf = self;
		[NSTimer scheduledTimerWithTimeInterval:1 repeats:YES block:^(NSTimer* timer) {
			weakSelf ? [weakSelf count] : [timer invalidate];
		}];
	}
	return self;
}

- (void)count
{
	const int frames = GameFrames();
	const CFTimeInterval time = CACurrentMediaTime();
	if (_timeBefore)
	{
		_text = std::to_string(std::lround((frames - _framesBefore) / (time - _timeBefore))) + " FPS";
		_text += _numbers >= kWithMemory ? Memory() : "";
		_text += _numbers >= kWithWarmth ? Warmth() : "";
		[self setNeedsDisplay];
	}
	_framesBefore = frames;
	_timeBefore = time;
}

- (void)drawRect:(CGRect)area
{
	menu::Canvas canvas(UIGraphicsGetCurrentContext());
	const float high = float(self.bounds.size.height) * .55f, middle = float(self.bounds.size.width) / 2, y = high * 1.4f;
	const float edge = high / 9;
	for (int down = -1; down <= 1; ++down)
	{
		for (int across = -1; across <= 1; ++across)
		{
			_letters->Draw(canvas, _text, middle + float(across) * edge, y + float(down) * edge, high, menu::Align::kRound,
				0xFF000000);
		}
	}
	_letters->Draw(canvas, _text, middle, y, high, menu::Align::kRound, menu::kWhite);
}

@end

UIView* ShowReadout(UIView* over, int numbers, const std::string& pictures)
{
	try
	{
		UIView* const readout = [[ReadoutView alloc] initOver:over numbers:numbers pictures:pictures];
		[over addSubview:readout];
		return readout;
	}
	catch (const std::exception& error)
	{
		Log("no numbers over the game: %s", error.what());
		return nil;
	}
}
