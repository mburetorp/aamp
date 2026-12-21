// ----------------------------------------------------------------
// File: mod_song_it.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod.h>

// ----------------------------------------------------------------
// Class:		FModuleInstrument_IT
// Description:	Impulse Tracker instrument
// ----------------------------------------------------------------
class FModuleInstrument_IT : public FModuleInstrument
{
public:
	// Action on the previous note of a channel when a new note plays
	enum LNewNoteAction : uint8
	{
		NNA_CUT,
		NNA_CONTINUE,
		NNA_NOTE_OFF,
		NNA_NOTE_FADE
	};

	// Check for a note of the same channel and instrument already playing
	enum LDuplicateCheckType : uint8
	{
		DCT_OFF,
		DCT_NOTE,
		DCT_SAMPLE,
		DCT_INSTRUMENT
	};

	// Action on a duplicate note
	enum LDuplicateCheckAction : uint8
	{
		DCA_CUT,
		DCA_NOTE_OFF,
		DCA_NOTE_FADE
	};

	FModuleInstrument_IT() = default;
	explicit FModuleInstrument_IT(const FModuleInstrument& Instrument) : FModuleInstrument(Instrument) { }
	~FModuleInstrument_IT() = default;

public:
	LEnvelope m_PitchEnvelope;								// Pitch or filter envelope parameters
	LNewNoteAction m_NewNoteAction = NNA_CUT;				// New note action
	LDuplicateCheckType m_DuplicateCheckType = DCT_OFF;		// Duplicate check type
	LDuplicateCheckAction m_DuplicateCheckAction = DCA_CUT;	// Duplicate check action
	sint8 m_PitchPanSeparation = 0;							// -32 - 32
	uint8 m_PitchPanCenter = 0;								// Note number
	uint8 m_GlobalVolume = 128;								// 0 - 128
	uint8 m_Panning = 32;									// 0 - 64
	uint8 m_RandomVolume = 0;								// 0 - 100
	uint8 m_RandomPanning = 0;								// 0 - 64
	uint8 m_FilterCutoff = 0;								// 0 - 127 with bit 7 set when the instrument sets it
	uint8 m_FilterResonance = 0;							// 0 - 127 with bit 7 set when the instrument sets it
	uint8 m_MIDIChannel = 0;								// 0 for none, 1 - 16, 17 for the host channel and above 128 for no MIDI
	uint8 m_MIDIProgram = 0;								// MIDI program
	bool m_bPanning = false;								// Instrument sets the channel panning
};

// ----------------------------------------------------------------
// Class:		FModuleSong_IT
// Description:	Impulse Tracker .it
// ----------------------------------------------------------------
class FModuleSong_IT final : public FModuleSong
{
	friend class FModuleSongLoader;

public:
	FModuleSong_IT() : FModuleSong(FModuleTracker::IMPULSE_TRACKER) { FMemory::Fill(m_aInitialChannelVolume, sizeof(m_aInitialChannelVolume), 64); }
	~FModuleSong_IT() = default;

	// Returns true if a FModuleChannel_IT::SONG_FLAG_* flag is set
	bool HasFlag(int Flag) const { return (m_Flags & Flag) != 0; }
	// Returns the initial volume of a channel (0 - 64)
	int GetInitialChannelVolume(int i) const { return m_aInitialChannelVolume[i]; }
	// Returns the MIDI configuration or an empty array
	const FArray<char>& GetMIDIConfiguration() const { return m_MIDIConfiguration; }
	// Returns an instrument by index
	const FModuleInstrument_IT& GetInstrument(int i) const { return static_cast<const FModuleInstrument_IT&>(FModuleSong::GetInstrument(i)); }

private:
	FArray<char> m_MIDIConfiguration;						// 9 MIDI commands, 16 SFx macros and 128 Zxx macros of 32 characters, empty if there are none
	uint8 m_aInitialChannelVolume[F_MOD_MAX_CHANNELS];		// Volume for all channels, 0 - 64
	uint16 m_Flags = 0;										// FModuleChannel_IT::SONG_FLAG_*
};
