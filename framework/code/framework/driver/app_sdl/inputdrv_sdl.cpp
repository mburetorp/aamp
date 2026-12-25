// ----------------------------------------------------------------
// File: inputdrv_sdl.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <SDL3/SDL.h>
#include <framework/base/time/stepinfo.h>
#include "inputdrv_sdl.h"

F_CLASS_REGISTER_EX(FInputDriver_SDL, "InputDrv");

// SDL only reports a real mouse instance id in relative mode and SDL_TOUCH_MOUSEID for touch, so this driver maps all pointer input onto a single device slot
static constexpr int MOUSE_DEVICE = 0;

// ----------------------------------------------------------------
// Function:	TranslateSDLScanCode
// Description:	N/A
// ----------------------------------------------------------------
static int TranslateSDLScanCode(SDL_Scancode Scancode)
{
	switch (Scancode)
	{
		case SDL_SCANCODE_0:			return F_INPUT_KEY_0;
		case SDL_SCANCODE_1:			return F_INPUT_KEY_1;
		case SDL_SCANCODE_2:			return F_INPUT_KEY_2;
		case SDL_SCANCODE_3:			return F_INPUT_KEY_3;
		case SDL_SCANCODE_4:			return F_INPUT_KEY_4;
		case SDL_SCANCODE_5:			return F_INPUT_KEY_5;
		case SDL_SCANCODE_6:			return F_INPUT_KEY_6;
		case SDL_SCANCODE_7:			return F_INPUT_KEY_7;
		case SDL_SCANCODE_8:			return F_INPUT_KEY_8;
		case SDL_SCANCODE_9:			return F_INPUT_KEY_9;
		case SDL_SCANCODE_A:			return F_INPUT_KEY_A;
		case SDL_SCANCODE_B:			return F_INPUT_KEY_B;
		case SDL_SCANCODE_C:			return F_INPUT_KEY_C;
		case SDL_SCANCODE_D:			return F_INPUT_KEY_D;
		case SDL_SCANCODE_E:			return F_INPUT_KEY_E;
		case SDL_SCANCODE_F:			return F_INPUT_KEY_F;
		case SDL_SCANCODE_G:			return F_INPUT_KEY_G;
		case SDL_SCANCODE_H:			return F_INPUT_KEY_H;
		case SDL_SCANCODE_I:			return F_INPUT_KEY_I;
		case SDL_SCANCODE_J:			return F_INPUT_KEY_J;
		case SDL_SCANCODE_K:			return F_INPUT_KEY_K;
		case SDL_SCANCODE_L:			return F_INPUT_KEY_L;
		case SDL_SCANCODE_M:			return F_INPUT_KEY_M;
		case SDL_SCANCODE_N:			return F_INPUT_KEY_N;
		case SDL_SCANCODE_O:			return F_INPUT_KEY_O;
		case SDL_SCANCODE_P:			return F_INPUT_KEY_P;
		case SDL_SCANCODE_Q:			return F_INPUT_KEY_Q;
		case SDL_SCANCODE_R:			return F_INPUT_KEY_R;
		case SDL_SCANCODE_S:			return F_INPUT_KEY_S;
		case SDL_SCANCODE_T:			return F_INPUT_KEY_T;
		case SDL_SCANCODE_U:			return F_INPUT_KEY_U;
		case SDL_SCANCODE_V:			return F_INPUT_KEY_V;
		case SDL_SCANCODE_W:			return F_INPUT_KEY_W;
		case SDL_SCANCODE_X:			return F_INPUT_KEY_X;
		case SDL_SCANCODE_Y:			return F_INPUT_KEY_Y;
		case SDL_SCANCODE_Z:			return F_INPUT_KEY_Z;
		case SDL_SCANCODE_SPACE:		return F_INPUT_KEY_SPACE;
		case SDL_SCANCODE_ESCAPE:		return F_INPUT_KEY_ESC;
		case SDL_SCANCODE_F1:			return F_INPUT_KEY_F1;
		case SDL_SCANCODE_F2:			return F_INPUT_KEY_F2;
		case SDL_SCANCODE_F3:			return F_INPUT_KEY_F3;
		case SDL_SCANCODE_F4:			return F_INPUT_KEY_F4;
		case SDL_SCANCODE_F5:			return F_INPUT_KEY_F5;
		case SDL_SCANCODE_F6:			return F_INPUT_KEY_F6;
		case SDL_SCANCODE_F7:			return F_INPUT_KEY_F7;
		case SDL_SCANCODE_F8:			return F_INPUT_KEY_F8;
		case SDL_SCANCODE_F9:			return F_INPUT_KEY_F9;
		case SDL_SCANCODE_F10:			return F_INPUT_KEY_F10;
		case SDL_SCANCODE_F11:			return F_INPUT_KEY_F11;
		case SDL_SCANCODE_F12:			return F_INPUT_KEY_F12;
		case SDL_SCANCODE_UP:			return F_INPUT_KEY_UP;
		case SDL_SCANCODE_DOWN:			return F_INPUT_KEY_DOWN;
		case SDL_SCANCODE_LEFT:			return F_INPUT_KEY_LEFT;
		case SDL_SCANCODE_RIGHT:		return F_INPUT_KEY_RIGHT;
		case SDL_SCANCODE_LSHIFT:		return F_INPUT_KEY_LSHIFT;
		case SDL_SCANCODE_RSHIFT:		return F_INPUT_KEY_RSHIFT;
		case SDL_SCANCODE_LCTRL:		return F_INPUT_KEY_LCTRL;
		case SDL_SCANCODE_RCTRL:		return F_INPUT_KEY_RCTRL;
		case SDL_SCANCODE_LALT:			return F_INPUT_KEY_LALT;
		case SDL_SCANCODE_RALT:			return F_INPUT_KEY_RALT;
		case SDL_SCANCODE_TAB:			return F_INPUT_KEY_TAB;
		case SDL_SCANCODE_RETURN:		return F_INPUT_KEY_RETURN;
		case SDL_SCANCODE_KP_ENTER:		return F_INPUT_KEY_RETURN; // TODO: Create a unique code for KP enter
		case SDL_SCANCODE_BACKSPACE:	return F_INPUT_KEY_BACKSPACE;
		case SDL_SCANCODE_INSERT:		return F_INPUT_KEY_INSERT;
		case SDL_SCANCODE_DELETE:		return F_INPUT_KEY_DELETE;
		case SDL_SCANCODE_PAGEUP:		return F_INPUT_KEY_PAGEUP;
		case SDL_SCANCODE_PAGEDOWN:		return F_INPUT_KEY_PAGEDOWN;
		case SDL_SCANCODE_HOME:			return F_INPUT_KEY_HOME;
		case SDL_SCANCODE_END:			return F_INPUT_KEY_END;
		default:						return -1;
	}
}

// ----------------------------------------------------------------
// Function:	TranslateSDLGamepadButton
// Description:	N/A
// ----------------------------------------------------------------
static int TranslateSDLGamepadButton(uint8 Button)
{
	switch (Button)
	{
		case SDL_GAMEPAD_BUTTON_SOUTH:			return F_INPUT_GAMEPAD_A;
		case SDL_GAMEPAD_BUTTON_EAST:			return F_INPUT_GAMEPAD_B;
		case SDL_GAMEPAD_BUTTON_WEST:			return F_INPUT_GAMEPAD_X;
		case SDL_GAMEPAD_BUTTON_NORTH:			return F_INPUT_GAMEPAD_Y;
		case SDL_GAMEPAD_BUTTON_BACK:			return F_INPUT_GAMEPAD_BACK;
		case SDL_GAMEPAD_BUTTON_GUIDE:			return F_INPUT_GAMEPAD_GUIDE;
		case SDL_GAMEPAD_BUTTON_START:			return F_INPUT_GAMEPAD_START;
		case SDL_GAMEPAD_BUTTON_LEFT_STICK:		return F_INPUT_GAMEPAD_LSTICK;
		case SDL_GAMEPAD_BUTTON_RIGHT_STICK:	return F_INPUT_GAMEPAD_RSTICK;
		case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:	return F_INPUT_GAMEPAD_LSHOULDER;
		case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:	return F_INPUT_GAMEPAD_RSHOULDER;
		case SDL_GAMEPAD_BUTTON_DPAD_UP:		return F_INPUT_GAMEPAD_DPAD_UP;
		case SDL_GAMEPAD_BUTTON_DPAD_DOWN:		return F_INPUT_GAMEPAD_DPAD_DOWN;
		case SDL_GAMEPAD_BUTTON_DPAD_LEFT:		return F_INPUT_GAMEPAD_DPAD_LEFT;
		case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:		return F_INPUT_GAMEPAD_DPAD_RIGHT;
		default:								return -1;
	}
}

// ----------------------------------------------------------------
// Function:	Install
// Description:	N/A
// ----------------------------------------------------------------
bool FInputDriver_SDL::Install(uint Flags)
{
	m_SDLSubSystems = SDL_INIT_EVENTS;

	if (Flags & F_INPUT_INSTALL_FLAG_GAMEPAD)
		m_SDLSubSystems |= SDL_INIT_GAMEPAD;

	SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, Flags & F_INPUT_INSTALL_FLAG_FOCUS_CLICKTHROUGH ? "1" : "0");

	if (SDL_InitSubSystem(m_SDLSubSystems) == false)
	{
		FLog::Error("[FInputDriver_SDL] SDL_InitSubSystem(%d) failed with error message '%s'", m_SDLSubSystems, SDL_GetError());
		return false;
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	Uninstall
// Description:	N/A
// ----------------------------------------------------------------
void FInputDriver_SDL::Uninstall()
{
	for (int i = 0; i < F_INPUT_MAX_DEVICES; i++)
	{
		if (m_aGamepads[i].m_pGamepad != nullptr)
		{
			SDL_CloseGamepad(m_aGamepads[i].m_pGamepad);
			m_aGamepads[i] = LGamepad();
		}
	}

	if (m_SDLSubSystems)
	{
		SDL_QuitSubSystem(m_SDLSubSystems);
		m_SDLSubSystems = 0;
	}
}

// ----------------------------------------------------------------
// Function:	ShowSystemMouseCursor
// Description:	N/A
// ----------------------------------------------------------------
void FInputDriver_SDL::ShowSystemMouseCursor()
{
	SDL_ShowCursor();
}

// ----------------------------------------------------------------
// Function:	HideSystemMouseCursor
// Description:	N/A
// ----------------------------------------------------------------
void FInputDriver_SDL::HideSystemMouseCursor()
{
	SDL_HideCursor();
}

// ----------------------------------------------------------------
// Function:	OnSystemUpdate
// Description:	N/A
// ----------------------------------------------------------------
void FInputDriver_SDL::OnSystemUpdate(const FStepInfo& StepInfo)
{
	// SDL stops delivering gamepad events in the background, so clear the state or a held stick stays deflected
	if (SDL_GetKeyboardFocus() == nullptr)
	{
		for (int i = 0; i < F_INPUT_MAX_DEVICES; i++)
		{
			if (m_aGamepads[i].m_pGamepad != nullptr)
				ClearGamepadState(i);
		}
	}

	m_State->Tick(StepInfo);
}

// ----------------------------------------------------------------
// Function:	HandleSDLEvent
// Description:	N/A
// ----------------------------------------------------------------
bool FInputDriver_SDL::HandleSDLEvent(const SDL_Event& Event)
{
	FInputEvent InputEvent;

	switch (Event.type)
	{
		case SDL_EVENT_TEXT_INPUT:
			InputEvent.ConstructTextEvent(0, Event.text.windowID, Event.text.text);
			m_State->AddEvent(InputEvent);
			return true;
		case SDL_EVENT_KEY_UP:
		case SDL_EVENT_KEY_DOWN:
		{
			const int ScanCode = TranslateSDLScanCode(Event.key.scancode);
			if (ScanCode != -1)
			{
				if (Event.type == SDL_EVENT_KEY_DOWN)
				{
					m_State->UpdateScanCode(0, Event.key.windowID, (FInputScanCode)ScanCode, 1.0f);

					if (Event.key.repeat)
					{
						InputEvent.ConstructScanCodeEvent(0, Event.key.windowID, (FInputScanCode)ScanCode, 1.0f, F_INPUT_FLAG_PRESS | F_INPUT_FLAG_REPEAT);
						m_State->AddEvent(InputEvent);
					}
				}
				else if (Event.type == SDL_EVENT_KEY_UP)
					m_State->UpdateScanCode(0, Event.key.windowID, (FInputScanCode)ScanCode, 0.0f);
			}
			return true;
		}
		case SDL_EVENT_MOUSE_MOTION:
		{
			SDL_Window* pSDLWindow = SDL_GetWindowFromID(Event.motion.windowID);
			const float32 PixelDensity = pSDLWindow != nullptr ? SDL_GetWindowPixelDensity(pSDLWindow) : 1.0f;
			m_State->UpdateMouse(MOUSE_DEVICE, Event.motion.windowID, vec2(Event.motion.x, Event.motion.y) * PixelDensity, vec2(Event.motion.xrel, Event.motion.yrel));
			return true;
		}
		case SDL_EVENT_MOUSE_WHEEL:
			if (Event.wheel.y > 0)
			{
				m_State->UpdateScanCode(MOUSE_DEVICE, Event.wheel.windowID, F_INPUT_MOUSE_WHEEL_POS, Event.wheel.y, F_INPUT_FLAG_PRESS);
				m_State->UpdateScanCode(MOUSE_DEVICE, Event.wheel.windowID, F_INPUT_MOUSE_WHEEL_POS, 0, F_INPUT_FLAG_RELEASE);
			}
			else if (Event.wheel.y < 0)
			{
				m_State->UpdateScanCode(MOUSE_DEVICE, Event.wheel.windowID, F_INPUT_MOUSE_WHEEL_NEG, -Event.wheel.y, F_INPUT_FLAG_PRESS);
				m_State->UpdateScanCode(MOUSE_DEVICE, Event.wheel.windowID, F_INPUT_MOUSE_WHEEL_NEG, 0, F_INPUT_FLAG_RELEASE);
			}
			return true;
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP:
		{
			// Swap middle button (scroll) and right button
			int Button = Event.button.button;
			if (Button == 2 || Button == 3)
				Button ^= 1;

			const float32 Value = Event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? 1.0f : 0.0f;
			const int ExtraEventFlags = Event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && Event.button.clicks % 2 == 0 ? F_INPUT_FLAG_DOUBLE_CLICK : 0;
			m_State->UpdateScanCode(MOUSE_DEVICE, Event.button.windowID, FInputScanCode(F_INPUT_MOUSE_0 + Button - 1), Value, 0, ExtraEventFlags);

			return true;
		}
		case SDL_EVENT_GAMEPAD_ADDED:
			AddGamepad(Event.gdevice.which);
			return true;
		case SDL_EVENT_GAMEPAD_REMOVED:
			RemoveGamepad(Event.gdevice.which);
			return true;
		case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
		case SDL_EVENT_GAMEPAD_BUTTON_UP:
		{
			const int iDevice = FindGamepadSlot(Event.gbutton.which);
			const int ScanCode = TranslateSDLGamepadButton(Event.gbutton.button);

			if (iDevice != -1 && ScanCode != -1)
				m_State->UpdateScanCode(iDevice, 0, FInputScanCode(ScanCode), Event.gbutton.down ? 1.0f : 0.0f);

			return true;
		}
		case SDL_EVENT_GAMEPAD_AXIS_MOTION:
		{
			const int iDevice = FindGamepadSlot(Event.gaxis.which);
			if (iDevice == -1)
				return true;

			// SDL reports the full signed range for sticks and the positive half for triggers
			const float32 Value = FMax(float32(Event.gaxis.value) / 32767.0f, -1.0f);

			switch (Event.gaxis.axis)
			{
				case SDL_GAMEPAD_AXIS_LEFTX:
					UpdateGamepadAxis(iDevice, F_INPUT_GAMEPAD_LEFTX_POS, F_INPUT_GAMEPAD_LEFTX_NEG, Value);
					break;
				case SDL_GAMEPAD_AXIS_LEFTY:
					UpdateGamepadAxis(iDevice, F_INPUT_GAMEPAD_LEFTY_POS, F_INPUT_GAMEPAD_LEFTY_NEG, Value);
					break;
				case SDL_GAMEPAD_AXIS_RIGHTX:
					UpdateGamepadAxis(iDevice, F_INPUT_GAMEPAD_RIGHTX_POS, F_INPUT_GAMEPAD_RIGHTX_NEG, Value);
					break;
				case SDL_GAMEPAD_AXIS_RIGHTY:
					UpdateGamepadAxis(iDevice, F_INPUT_GAMEPAD_RIGHTY_POS, F_INPUT_GAMEPAD_RIGHTY_NEG, Value);
					break;
				case SDL_GAMEPAD_AXIS_LEFT_TRIGGER:
					m_State->UpdateAnalogScanCode(iDevice, 0, F_INPUT_GAMEPAD_LTRIGGER, Value);
					break;
				case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER:
					m_State->UpdateAnalogScanCode(iDevice, 0, F_INPUT_GAMEPAD_RTRIGGER, Value);
					break;
			}

			return true;
		}
	}

	return false;
}

// ----------------------------------------------------------------
// Function:	AddGamepad
// Description:	N/A
// ----------------------------------------------------------------
void FInputDriver_SDL::AddGamepad(uint32 InstanceId)
{
	if (FindGamepadSlot(InstanceId) != -1)
		return;

	for (int i = 0; i < F_INPUT_MAX_DEVICES; i++)
	{
		if (m_aGamepads[i].m_pGamepad != nullptr)
			continue;

		// SDL only sends events for a gamepad once it is opened
		SDL_Gamepad* pGamepad = SDL_OpenGamepad(InstanceId);
		if (pGamepad == nullptr)
		{
			FLog::Warning("[FInputDriver_SDL] SDL_OpenGamepad(%u) failed with error message '%s'", InstanceId, SDL_GetError());
			return;
		}

		m_aGamepads[i].m_pGamepad = pGamepad;
		m_aGamepads[i].m_InstanceId = InstanceId;

		FLog::Info("[FInputDriver_SDL] Gamepad '%s' connected on device %d", SDL_GetGamepadName(pGamepad), i);

		return;
	}

	FLog::Warning("[FInputDriver_SDL] Ignoring gamepad %u, all %d device slots are in use", InstanceId, F_INPUT_MAX_DEVICES);
}

// ----------------------------------------------------------------
// Function:	RemoveGamepad
// Description:	N/A
// ----------------------------------------------------------------
void FInputDriver_SDL::RemoveGamepad(uint32 InstanceId)
{
	const int iDevice = FindGamepadSlot(InstanceId);
	if (iDevice == -1)
		return;

	SDL_CloseGamepad(m_aGamepads[iDevice].m_pGamepad);
	m_aGamepads[iDevice] = LGamepad();

	// Clear the state so a pad unplugged while deflected cannot leave an axis or button stuck down
	ClearGamepadState(iDevice);

	FLog::Info("[FInputDriver_SDL] Gamepad disconnected on device %d", iDevice);

	// A slot just freed, so pick up any pad that was ignored when the slots were full
	ScanGamepads();
}

// ----------------------------------------------------------------
// Function:	ScanGamepads
// Description:	N/A
// ----------------------------------------------------------------
void FInputDriver_SDL::ScanGamepads()
{
	int nGamepads = 0;
	SDL_JoystickID* pInstanceIds = SDL_GetGamepads(&nGamepads);
	if (pInstanceIds == nullptr)
		return;

	for (int i = 0; i < nGamepads; i++)
		AddGamepad(pInstanceIds[i]);

	SDL_free(pInstanceIds);
}

// ----------------------------------------------------------------
// Function:	ClearGamepadState
// Description:	N/A
// ----------------------------------------------------------------
void FInputDriver_SDL::ClearGamepadState(int iDevice)
{
	for (int ScanCode = F_INPUT_SCANCODE_GAMEPAD_START; ScanCode < F_INPUT_SCANCODE_GAMEPAD_START + F_INPUT_SCANCODE_GAMEPAD_NUM; ScanCode++)
		m_State->UpdateScanCode(iDevice, 0, FInputScanCode(ScanCode), 0.0f);
}

// ----------------------------------------------------------------
// Function:	FindGamepadSlot
// Description:	N/A
// ----------------------------------------------------------------
int FInputDriver_SDL::FindGamepadSlot(uint32 InstanceId) const
{
	for (int i = 0; i < F_INPUT_MAX_DEVICES; i++)
	{
		if (m_aGamepads[i].m_pGamepad != nullptr && m_aGamepads[i].m_InstanceId == InstanceId)
			return i;
	}

	return -1;
}

// ----------------------------------------------------------------
// Function:	UpdateGamepadAxis
// Description:	Split a signed axis into its positive and negative scan codes
// ----------------------------------------------------------------
void FInputDriver_SDL::UpdateGamepadAxis(int iDevice, FInputScanCode Positive, FInputScanCode Negative, float32 Value)
{
	m_State->UpdateAnalogScanCode(iDevice, 0, Positive, Value > 0.0f ? Value : 0.0f);
	m_State->UpdateAnalogScanCode(iDevice, 0, Negative, Value < 0.0f ? -Value : 0.0f);
}
