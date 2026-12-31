// A stand-in for <xinput.h>: game pads. The host fills it from Android's (host/windows/input.cpp).
#pragma once
#include "windows.h"

#define XINPUT_GAMEPAD_DPAD_UP 1
#define XINPUT_GAMEPAD_DPAD_DOWN 2
#define XINPUT_GAMEPAD_DPAD_LEFT 4
#define XINPUT_GAMEPAD_DPAD_RIGHT 8
#define XINPUT_GAMEPAD_START 0x10
#define XINPUT_GAMEPAD_BACK 0x20
#define XINPUT_GAMEPAD_LEFT_THUMB 0x40
#define XINPUT_GAMEPAD_RIGHT_THUMB 0x80
#define XINPUT_GAMEPAD_LEFT_SHOULDER 0x100
#define XINPUT_GAMEPAD_RIGHT_SHOULDER 0x200
#define XINPUT_GAMEPAD_A 0x1000
#define XINPUT_GAMEPAD_B 0x2000
#define XINPUT_GAMEPAD_X 0x4000
#define XINPUT_GAMEPAD_Y 0x8000

typedef struct _XINPUT_GAMEPAD
{
	WORD wButtons;
	BYTE bLeftTrigger, bRightTrigger;
	SHORT sThumbLX, sThumbLY, sThumbRX, sThumbRY;
} XINPUT_GAMEPAD;

typedef struct _XINPUT_STATE
{
	DWORD dwPacketNumber;
	XINPUT_GAMEPAD Gamepad;
} XINPUT_STATE;

typedef struct _XINPUT_VIBRATION
{
	WORD wLeftMotorSpeed, wRightMotorSpeed;
} XINPUT_VIBRATION;

extern "C"
{
	DWORD XInputGetState(DWORD, XINPUT_STATE*);
	DWORD XInputSetState(DWORD, XINPUT_VIBRATION*);
}
