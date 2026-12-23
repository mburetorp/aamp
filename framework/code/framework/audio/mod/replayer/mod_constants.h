// ----------------------------------------------------------------
// File: mod_constants.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/base/base.h>

// Global mod related constants

// Limits
inline constexpr int F_MOD_MAX_CHANNELS			= 64;
inline constexpr int F_MOD_MAX_VIRTUAL_CHANNELS	= 256;
inline constexpr int F_MOD_MAX_ORDERS			= 1024;
inline constexpr int F_MOD_MAX_NOTES			= 120;			// 10 octaves
inline constexpr int F_MOD_MAX_ENVELOPE_POINTS	= 25;
inline constexpr int F_MOD_DEFAULT_ROW_LIMIT	= 1024 * 1024;	// Most rows of the order list to track

// Special notes
inline constexpr uint8 F_MOD_NOTE_KEY_OFF		= 0x7F;
inline constexpr uint8 F_MOD_NOTE_CUT			= 0x7E;
inline constexpr uint8 F_MOD_NOTE_FADE			= 0x7D;

// Mixer changes
enum
{
	F_MOD_MIXERCHANGE_PERIOD					= F_BIT(0),
	F_MOD_MIXERCHANGE_VOLUME					= F_BIT(1),
	F_MOD_MIXERCHANGE_RESONANT_FILTER			= F_BIT(2),
	F_MOD_MIXERCHANGE_RETRIG					= F_BIT(3),
	F_MOD_MIXERCHANGE_STOP						= F_BIT(4),
	F_MOD_MIXERCHANGE_RESUME					= F_BIT(5),
	F_MOD_MIXERCHANGE_RELEASE_SUSTAIN_LOOP		= F_BIT(6),
	F_MOD_MIXERCHANGE_SAMPLE					= F_BIT(7),		// Instrument or sample of a playing voice changed without a restart
	F_MOD_MIXERCHANGE_DIRECTION					= F_BIT(8),		// Playing voice turned around at the current position
	F_MOD_MIXERCHANGE_POSITION					= F_BIT(9),		// Playing voice moved to another position
	F_MOD_MIXERCHANGE_PANNING					= F_BIT(10),
	F_MOD_MIXERCHANGE_SWAP_SAMPLE				= F_BIT(11),	// Continue in the loop of the active sample when the current loop or sample ends
};

// Loop mode
enum class FModuleLoopMode
{
	AUTO,
	NEVER,
	ALWAYS
};
