// What moves on the page that shows the copying (menu/copying_page.h): the slot machine, and the game's saving icon. They are made of
// layers, which the device puts together by itself, as the files are being copied meanwhile.
#pragma once
#include "apple.h"
#include "menu/parts.h"
#include "menu/slot_machine.h"

// It moves as long as it is in a window. unit: how large the menu's units are.
@interface SlotMachineView : UIView
- (instancetype)initWithFrame:(CGRect)frame parts:(const menu::Parts*)parts machine:(menu::SlotMachine*)machine;
@end

@interface SavingIconView : UIView
- (instancetype)initWithFrame:(CGRect)frame parts:(const menu::Parts*)parts;
@end
