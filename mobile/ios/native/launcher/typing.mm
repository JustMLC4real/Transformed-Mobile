#include "launcher/typing.h"

@interface TypingField : UITextField <UITextFieldDelegate>
@end

@implementation TypingField
{
	__weak MenuView* _menu;
}

- (instancetype)initUnder:(MenuView*)menu with:(const WantedText&)wanted
{
	self = [super initWithFrame:CGRectMake(0, 0, 1, 1)];
	_menu = menu;
	self.text = @(wanted.now.c_str());
	self.alpha = 0;
	self.delegate = self;
	self.returnKeyType = wanted.key;
	self.keyboardAppearance = UIKeyboardAppearanceDark;
	self.autocorrectionType = UITextAutocorrectionTypeNo;
	self.autocapitalizationType = UITextAutocapitalizationTypeNone;
	self.spellCheckingType = UITextSpellCheckingTypeNo;
	[self addTarget:self action:@selector(textChanged) forControlEvents:UIControlEventEditingChanged];
	[menu.superview insertSubview:self belowSubview:menu];
	return self;
}

- (std::string)typed
{
	return self.text.UTF8String ?: "";
}

- (void)textChanged
{
	[_menu renewTyped];
}

- (BOOL)textFieldShouldReturn:(UITextField*)field
{
	[_menu answer:0];
	return NO;
}

@end

void AskToType(MenuView* menu, const WantedText& wanted)
{
	TypingField* const field = [[TypingField alloc] initUnder:menu with:wanted];
	menu::Question question = {wanted.title, "", wanted.buttons, {}};
	for (const auto& action : wanted.actions)
	{
		question.actions.push_back(
			[field, action]
			{
				[field removeFromSuperview];
				action([field typed]);
			});
	}
	question.actions.push_back([field] { [field removeFromSuperview]; });
	question.typed = [field] { return [field typed]; };
	question.typeOn = [field] { [field becomeFirstResponder]; };
	[menu ask:question];
	// (not at once: the field of a question before this one may just be going, and the keyboard goes with it)
	dispatch_async(dispatch_get_main_queue(), ^{ [field becomeFirstResponder]; });
}
