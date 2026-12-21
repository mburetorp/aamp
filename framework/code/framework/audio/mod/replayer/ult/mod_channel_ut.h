// ----------------------------------------------------------------
// File: mod_channel_ut.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_channel.h>
#include "mod_sequencer_ut.h"

// ----------------------------------------------------------------
// Class:		FModuleChannel_UT
// Description:	Ultra Tracker channel
// ----------------------------------------------------------------
class FModuleChannel_UT : public FModuleChannel
{
public:
	// Flags of the GUS voice control byte
	enum
	{
		CONTROL_16BIT					= F_BIT(2),
		CONTROL_LOOP					= F_BIT(3),
		CONTROL_BIDIRECTIONAL			= F_BIT(4),
		CONTROL_BACKWARDS				= F_BIT(6),
	};

	// Effects of both columns
	enum
	{
		EFFECT_ARPEGGIO					= 0x0,
		EFFECT_PORTA_UP					= 0x1,
		EFFECT_PORTA_DOWN				= 0x2,
		EFFECT_TONE_PORTA				= 0x3,
		EFFECT_VIBRATO					= 0x4,
		EFFECT_SPECIAL					= 0x5,
		EFFECT_TREMOLO					= 0x7,
		EFFECT_SAMPLE_OFFSET			= 0x9,
		EFFECT_VOLUME_SLIDE				= 0xA,
		EFFECT_BALANCE					= 0xB,
		EFFECT_VOLUME					= 0xC,
		EFFECT_PATTERN_BREAK			= 0xD,
		EFFECT_EXTENDED					= 0xE,
		EFFECT_SPEED					= 0xF,
	};

	// E commands, the high nibble of the param
	enum
	{
		EXTENDED_VIBRATO_STRENGTH		= 0x0,
		EXTENDED_FINE_PORTA_UP			= 0x1,
		EXTENDED_FINE_PORTA_DOWN		= 0x2,
		EXTENDED_TRACK_DELAY			= 0x8,
		EXTENDED_RETRIGGER				= 0x9,
		EXTENDED_FINE_VOLUME_UP			= 0xA,
		EXTENDED_FINE_VOLUME_DOWN		= 0xB,
		EXTENDED_NOTE_CUT				= 0xC,
		EXTENDED_NOTE_DELAY				= 0xD,
	};

	// Nibbles of the param of effect 5
	enum
	{
		SPECIAL_NO_LOOP					= 0x1,
		SPECIAL_BACKWARDS				= 0x2,
		SPECIAL_TOGGLE_BIDI				= 0x3,
		SPECIAL_STOP_LOOP				= 0xC,
	};

	// States of the vibrato, arpeggio and tremolo flags
	enum
	{
		WAVE_OFF						= 0,
		WAVE_ENDED						= 1,
		WAVE_RUNNING					= 2,
	};

public:
	explicit FModuleChannel_UT(FModuleSequencer_UT* pSequencer);
	~FModuleChannel_UT() = default;

	// Called every time a new pattern is played
	virtual void ResetPattern(FModuleState*) override { }
	// Run tick 0 of a row
	virtual void ProcessRow(FModuleState*, const FModuleNote&) override;
	// Run a tick after tick 0
	virtual void ProcessEffects(FModuleState*) override;

	// Compute final volume including the global volume (0 - 8192)
	virtual void ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const override;
	// Compute frequency from current period
	virtual int ComputeFinalFrequency() const override { return int(m_Rate); }
	// Returns true if the voice has a rate
	virtual bool HasFinalPeriod() const override { return m_Rate > 0; }

	// Update the GUS voice after the tick
	void UpdateVoice();

private:
	// Read the row on the tick selected by the track delay
	void RunTick(int Tick);
	// Read the cell and fade the voice for a new note
	void ReadCell(const uint8* pCell);
	// Run the effects of the row
	void RunRow(const uint8* pCell);
	// Start the voice of the row
	void StartRowVoice(const uint8* pCell);
	// Run the slides of a tick after the row
	void RunSlides(int Tick);
	// Run the effects of every tick
	void RunEveryTick(int Tick, const uint8* pCell);

	// Apply effect 5 on the row
	void RunRowSpecial(uint8 Param);
	// Run an E command on the row
	void RunRowExtended(uint8 Param, const uint8* pCell);
	// Start the note with the selected loop and direction
	void StartNote();
	// Apply effect 5 to loop mode and direction
	void StartNoteSpecial(uint8 Param);

	// Returns true if either column has the effect
	bool HasEffect(uint8 Effect) const { return m_Effects >> 4 == Effect || (m_Effects & 0xF) == Effect; }
	// Returns true if either column has the E command
	bool HasExtended(uint8 Command) const;
	// Returns the period of a note of the sample, 0 past the table
	uint16 GetNotePeriod(int Note) const;
	// Set the frequency from a period
	void SetPeriodFrequency(uint16 Period);

	// Fade the voice down before a new note
	void FadeVoice();
	// Stop the voice and set the sample start address on the GUS
	void SetVoicePosition(int32 Start);
	// Start voice with control flags
	void SetVoiceControl(uint8 Control);
	// Set GUS volume
	void SetVoiceVolume(uint8 Volume);
	// Set GUS frequency
	void SendFrequency();

	// Returns the variant of the sample the voice control plays
	FModuleSong_UT::LSampleVariant GetVariant() const;

	// Keep the previous vibrato or tremolo value for each zero nibble
	static void SetWaveParam(uint8& rWave, uint8 Param);
	// Returns true if a param of effect 5 has the nibble in either half
	static bool HasSpecial(uint8 Param, uint8 Special) { return (Param & 0xF) == Special || Param >> 4 == Special; }

private:
	using LSampleVariant = FModuleSong_UT::LSampleVariant;

	FModuleSequencer_UT* m_pSequencer;
	int32 m_Frequency = 0;							// 57272720 / period + finetune Hz
	uint32 m_Offset = 0;							// Start offset of 9xx and 99xx
	uint32 m_Rate = 0;								// Rate GUS plays, 0 for none
	int32 m_iPattern = 0;							// Pattern of the playing tick
	int32 m_Row = 0;								// Row of the playing tick
	uint16 m_Period = 0;
	uint16 m_PortaTarget = 0;
	uint16 m_Slide = 0;								// 1xx, 2xx, E1x and E2x * 16
	uint16 m_PortaSpeed = 0;						// 3xx * 16
	uint8 m_iSample = 0;							// Sample number
	uint8 m_Volume = 0;								// 0 - 255
	uint8 m_Note = 0;								// Last note, 1 - 96
	uint8 m_Effects = 0;							// Effect 1 in the high nibble and effect 2 in the low nibble
	uint8 m_Param1 = 0;
	uint8 m_Param2 = 0;
	uint8 m_Control = 0;							// GUS voice control of the note
	uint8 m_Delay = 0;								// E8x, the tick the row is read on
	uint8 m_Retrigger = 0;							// E9x
	uint8 m_NoteCut = 0;							// ECx
	uint8 m_NoteDelay = 0;							// EDx
	uint8 m_VolumeSlide = 0;						// Axy
	uint8 m_FineVolumeSlide = 0;					// EAx in the high nibble and EBx in the low nibble
	uint8 m_Arpeggio = 0;
	uint8 m_Vibrato = 0;							// 4xy
	uint8 m_VibratoStrength = 2;					// E0x
	sint8 m_VibratoPos = 0;
	uint8 m_Tremolo = 0;							// 7xy
	sint8 m_TremoloPos = 0;
	uint8 m_VibratoFlag = WAVE_OFF;
	uint8 m_ArpeggioFlag = WAVE_OFF;
	uint8 m_TremoloFlag = WAVE_OFF;
	bool m_bVibrato = false;
	bool m_bTremolo = false;
	bool m_bPorta = false;
	bool m_bFrequencyChanged = false;				// Frequency is sent after the tick
	bool m_bVolumeChanged = false;					// Volume is sent after the tick

	// GUS voice
	int32 m_VoiceStart = 0;							// Start the driver set, relative to the start of the sample
	uint16 m_GusFrequency = 0;						// Frequency control word
	uint16 m_GusVolume = 0;							// 12-bit volume after the ramp
	uint8 m_GusPan = 0;								// 0 - 15
	uint8 m_VoiceControl = 0;
	uint8 m_iVoiceSample = 0;						// Sample number the voice plays
	LSampleVariant m_Variant;						// Variant of the sample the voice plays
	bool m_bVoiceRunning = false;					// GUS voice runs
	bool m_bVoicePositioned = false;				// True if the driver set a start the voice has not played from
};
