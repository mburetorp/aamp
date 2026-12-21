// ----------------------------------------------------------------
// File: mod_channel_xt.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_channel.h>
#include "mod_sequencer_xt.h"

// ----------------------------------------------------------------
// Class:		FModuleChannel_XT
// Description:	X-Tracker channel
// ----------------------------------------------------------------
class FModuleChannel_XT : public FModuleChannel
{
public:
	// Flags of the changes the driver sends to the voice
	enum
	{
		FLAG_ON						= F_BIT(0),
		FLAG_START					= F_BIT(2),
		FLAG_START_TYPE				= F_BIT(3),
		FLAG_FREQUENCY				= F_BIT(4),
		FLAG_VOLUME					= F_BIT(5),
		FLAG_PAN					= F_BIT(6),
		FLAG_KEPT					= F_BIT(0) | F_BIT(1) | F_BIT(7), // Flags a row keeps
		FLAG_RESTART				= FLAG_START | FLAG_FREQUENCY | FLAG_VOLUME | FLAG_PAN,
	};

	// Instrument effects
	enum
	{
		INSTRUMENT_STOP_SAMPLE		= 1,
		INSTRUMENT_STOP_LOOP		= 2,
		INSTRUMENT_RESTART			= 3,
		INSTRUMENT_SAMPLE_DELAY		= 4,
		INSTRUMENT_RETRIGGER		= 5,
		INSTRUMENT_OFFSET			= 6,		// 6 - 9 for each 64 KB
		INSTRUMENT_OFFSET_LAST		= 9,
		INSTRUMENT_INVERT			= 10,
	};

	// Note effects
	enum
	{
		NOTE_FINETUNE				= 1,
		NOTE_DELAY					= 2,
		NOTE_ARPEGGIO				= 3,
		NOTE_PORTA_UP				= 4,
		NOTE_PORTA_DOWN				= 5,
		NOTE_TONE_PORTA				= 6,
		NOTE_SCRATCH				= 7,
		NOTE_VIBRATO_SINE			= 8,
		NOTE_VIBRATO_TRIANGLE		= 9,
		NOTE_VIBRATO_SQUARE			= 10,
		NOTE_TREMOLO				= 11,
		NOTE_CUT					= 12,
	};

	// Volume effects
	enum
	{
		VOLUME_SLIDE_UP				= 1,
		VOLUME_SLIDE_DOWN			= 2,
		VOLUME_TREMOLO				= 3,
		VOLUME_VIBRATO_SINE			= 4,
		VOLUME_VIBRATO_TRIANGLE		= 5,
		VOLUME_VIBRATO_SQUARE		= 6,
		VOLUME_BALANCE				= 7,
		VOLUME_BALANCE_LEFT			= 8,
		VOLUME_BALANCE_RIGHT		= 9,
		VOLUME_BALANCE_VIBRATO		= 10,
	};


	// What the driver does to the voice on FLAG_START_TYPE
	enum
	{
		START_STOP,
		START_STOP_LOOP,
		START_INVERT,
		START_POSITION,
	};

	// Effects that run on the ticks after the row, one of each column
	enum LTickEffect
	{
		TICK_NONE,
		TICK_SAMPLE_DELAY,
		TICK_RETRIGGER,
		TICK_NOTE_DELAY,
		TICK_ARPEGGIO,
		TICK_SLIDE_UP,
		TICK_SLIDE_DOWN,
		TICK_SCRATCH_UP,
		TICK_SCRATCH_DOWN,
		TICK_VIBRATO_SINE,
		TICK_VIBRATO_TRIANGLE,
		TICK_VIBRATO_SQUARE,
		TICK_NOTE_TREMOLO,
		TICK_NOTE_CUT,
		TICK_VOLUME_UP,
		TICK_VOLUME_DOWN,
		TICK_VOLUME_TREMOLO,
		TICK_VOLUME_SINE,
		TICK_VOLUME_TRIANGLE,
		TICK_VOLUME_SQUARE,
		TICK_BALANCE_LEFT,
		TICK_BALANCE_RIGHT,
		TICK_BALANCE_VIBRATO,
	};

public:
	explicit FModuleChannel_XT(FModuleSequencer_XT* pSequencer);
	~FModuleChannel_XT() = default;

	// Called every time a new pattern is played
	virtual void ResetPattern(FModuleState*) override { }
	// Read the track row
	virtual void ProcessRow(FModuleState*, const FModuleNote&) override;
	// Run effects after tick 0
	virtual void ProcessEffects(FModuleState*) override;

	// Compute final volume including the global volume (0 - 8192)
	virtual void ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const override;
	// Compute frequency from current period
	virtual int ComputeFinalFrequency() const override;
	// Allow zero frequency to hold the sample position
	virtual bool HasFinalPeriod() const override { return true; }

	// Send tick changes to the GUS voice
	void UpdateVoice();
	// Returns the GUS voice of the track, -1 for none
	int GetGusVoice() const { return m_iVoice; }

private:
	// Read a cell and start the cell effects
	void ReadCell(const uint8* pCell);
	// Start an instrument effect
	void StartInstrumentEffect(uint8 Effect, uint8 Data);
	// Start a note effect and restart vibrato when the effect changes
	void StartNoteEffect(uint8 Effect, uint8 Data, bool bChanged);
	// Start a volume effect and restart vibrato when the effect changes
	void StartVolumeEffect(uint8 Effect, uint8 Data, bool bChanged);
	// Run the instrument effect of a tick
	void RunInstrumentEffect();
	// Run the note effect for this tick
	void RunNoteEffect(int TicksLeft);
	// Run the volume effect of a tick
	void RunVolumeEffect();
	// Apply vibrato around the center pitch unless the result is negative
	void SetVibratoPitch(int Delta, bool bNegative);
	// Apply vibrato around the base volume unless the result is negative
	void SetVibratoVolume(uint8 Delta, bool bNegative);
	// Returns the GUS frequency control of the pitch of the sample
	uint16 ComputeGusFrequency() const;
	// Fade out the GUS voice
	void StopGusVoice();

	// Returns the step a tick of the ticks after the row adds for a slide of Data / 1 row
	uint16 GetSlideStep(uint8 Data) const;
	// Returns the step of a counter that runs over 1 / (high nibble + 1) of a row
	uint16 GetCounterStep(uint8 Data) const;
	// Returns the step of a wave with (high nibble + 1) periods a row
	uint16 GetWaveStep(uint8 Data) const;
	// Returns the ticks of a phase of a tremolo of (nibble + 1) / 16 of a row
	uint8 GetTremoloTicks(uint8 Nibble) const;

private:
	FModuleSequencer_XT* m_pSequencer;

	uint16 m_Pitch = 0;							// 1/16 semitones, 16 for C-0
	uint16 m_InstrumentA = 0;					// Step of the effect, the offset or the volume before the instrument
	uint16 m_InstrumentB = 0;					// Counter of the effect or the 64 KB range of the offset
	uint16 m_NoteA = 0;							// Step of the effect or the pitch before the note
	uint16 m_NoteB = 0;							// Counter or phase of the effect
	uint16 m_NoteC = 0;							// Target, center or tremolo state of the effect
	uint16 m_VolumeA = 0;						// Step of the effect or the volume of the tremolo
	uint16 m_VolumeB = 0;						// Counter or phase of the effect
	uint16 m_VolumeC = 0;						// Base and depth or tremolo state of the effect
	uint8 m_Flags = FLAG_ON;					// Changes the driver sends to the voice
	uint8 m_iSample = 0;						// Sample number
	uint8 m_BufferNote = 0;						// Target of the tone portamento
	uint8 m_StartType = START_STOP;				// What FLAG_START_TYPE does to the voice
	uint8 m_Volume = 0;							// 0 - 255
	uint8 m_Pan = 0;							// 0 - 255
	uint8 m_LastNoteEffect = 0;					// Same effect again goes on with the same wave
	uint8 m_LastVolumeEffect = 0;				// Same effect again goes on with the same wave
	LTickEffect m_InstrumentEffect = TICK_NONE;	// Effects of the columns on the ticks after the row
	LTickEffect m_NoteEffect = TICK_NONE;		// Effects of the columns on the ticks after the row
	LTickEffect m_VolumeEffect = TICK_NONE;		// Effects of the columns on the ticks after the row

	// GUS voice
	uint16 m_GusVolume = 0;						// 12-bit volume
	sint8 m_iVoice = -1;						// GUS voice of the track, -1 for none
	bool m_bStarted = false;					// Track has read the pan from the song
};
