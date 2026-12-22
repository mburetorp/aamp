// ----------------------------------------------------------------
// File: mod_channel_pt.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_channel.h>
#include "mod_sequencer_pt.h"

// ----------------------------------------------------------------
// Class:		FModuleChannel_PT
// Description:	Protracker channel
// ----------------------------------------------------------------
class FModuleChannel_PT : public FModuleChannel
{
	using LTracker = FModuleSong_PT::LTracker;

public:
	static constexpr int PORTA_PERIOD_MIN	= 113;			// B-3
	static constexpr int PORTA_PERIOD_MAX	= 856;			// C-1
	static constexpr int NOTE_PT_MIN		= 12;			// C-1 in the MOD period table
	static constexpr int NOTE_PT_MAX		= 47;			// B-3 in the MOD period table
	static constexpr uint8 PANNING_SURROUND	= 0xA4;			// Surround when FLAG_FULL_PANNING is not set

	// Replayer flags
	enum : uint32
	{
		FLAG_NTSC_FREQUENCY					= F_BIT(0),
		FLAG_PORTA_LIMITS					= F_BIT(1),		// Portamento stops at the PT note range
		FLAG_PAULA_LIMITS					= F_BIT(2),		// Paula plays no higher than B-3
		FLAG_PT_SAMPLE_OFFSET				= F_BIT(3),		// Protracker 9xx adds to the sample start that every trigger uses and only an instrument number resets
		FLAG_ENABLE_PANNING					= F_BIT(4),		// Enable 8xx panning
		FLAG_FULL_PANNING					= F_BIT(5),		// 8xx pans with full range 0x00 - 0xFF instead of 0x00 - 0x80
	};

	// Effects
	enum
	{
		EFFECT_ARPEGGIO						= 0x0,
		EFFECT_PORTA_UP						= 0x1,
		EFFECT_PORTA_DOWN					= 0x2,
		EFFECT_TONE_PORTA					= 0x3,
		EFFECT_VIBRATO						= 0x4,
		EFFECT_VOLSLIDE_TONE_PORTA			= 0x5,
		EFFECT_VOLSLIDE_VIBRATO				= 0x6,
		EFFECT_TREMOLO						= 0x7,
		EFFECT_SET_PANNING					= 0x8,
		EFFECT_SAMPLE_OFFSET				= 0x9,
		EFFECT_VOLUME_SLIDE					= 0xA,
		EFFECT_PATTERN_JUMP					= 0xB,
		EFFECT_SET_VOLUME					= 0xC,
		EFFECT_PATTERN_BREAK				= 0xD,
		EFFECT_E_COMMANDS					= 0xE,
		EFFECT_SET_SPEED					= 0xF
	};

	// Extended effects (Exy)
	enum
	{
		EFFECT_E_FINE_PORTA_UP				= 0x1,
		EFFECT_E_FINE_PORTA_DOWN			= 0x2,
		EFFECT_E_SET_GLISSANDO_CTRL			= 0x3,
		EFFECT_E_SET_VIBRATO_CTRL			= 0x4,
		EFFECT_E_SET_FINETUNE				= 0x5,
		EFFECT_E_PATTERN_REPEAT				= 0x6,
		EFFECT_E_SET_TREMOLO_CTRL			= 0x7,
		EFFECT_E_RETRIG						= 0x9,
		EFFECT_E_FINE_VOLSLIDE_UP			= 0xA,
		EFFECT_E_FINE_VOLSLIDE_DOWN			= 0xB,
		EFFECT_E_NOTE_CUT					= 0xC,
		EFFECT_E_NOTE_DELAY					= 0xD,
		EFFECT_E_PATTERN_DELAY				= 0xE
	};

public:
	explicit FModuleChannel_PT(FModuleSequencer_PT* pSequencer);
	~FModuleChannel_PT() = default;

	// Called every time a new pattern is played
	virtual void ResetPattern(FModuleState*) override {}
	// Returns the encoded loop state or 0 outside a loop
	virtual uint32 GetPatternLoopState() const override { return m_PatternRepeatCount >= 0 ? uint32(m_PatternRepeatStart) << 16 | uint32(m_PatternRepeatCount + 1) : 0; }
	// Start the voice at the 9xx sample offset
	virtual void RetrigVoice() override;
	// Read the row event
	virtual void ProcessRow(FModuleState* pState, const FModuleNote& Note) override;
	// Run effects after tick 0 and on every tick of a repeated row
	virtual void ProcessEffects(FModuleState* pState) override;

	// Compute final volume from the volume, tremolo and panning
	virtual void ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const override;
	// Compute frequency from the final period
	virtual int ComputeFinalFrequency() const override;

	// Returns the replayer flags to use for a tracker
	static uint32 GetReplayerFlags(LTracker Tracker);

private:
	// Set the sample of the instrument
	void HandleNewInstrument();
	// Trigger a note and return the note period
	int HandleNewNote();
	// Run the effects on tick 0
	void InitEffects(FModuleState* pState, int NotePeriod);

	// Returns the period with all modifiers applied
	int ComputeFinalPeriod() const;
	// Returns the period of a note at a finetune
	int ComputeNotePeriod(int Note, int FineTune) const;
	// Returns the period for the transposed note
	int ComputeArpeggioPeriod(int nNotes) const;

	// Restore sample volume
	void ResetInstrument();
	// Raise the period to lower pitch
	void RaisePeriod(int Delta);
	// Lower the period to raise pitch
	void LowerPeriod(int Delta);

	// Slide the volume
	void DoVolumeSlide(int UpSpeed, int DownSpeed);
	// Slide the pitch up
	void DoPortaUp(int Speed);
	// Slide the pitch down
	void DoPortaDown(int Speed);
	// Store the tone portamento target and speed
	void InitTonePorta(int NotePeriod, uint8 Speed);
	// Slide the period to the target
	void UpdateTonePorta();
	// Trigger the note again on every interval
	void DoRetrig(int Interval, int Tick);
	// Set volume to 0 on the delay tick
	void DoNoteCut(int Delay, int CurrentTick);
	// Trigger the delayed note on the delay tick
	void DoNoteDelay(FModuleState* pState, int Delay);
	// Cycle through the base note and two arpeggio notes
	void DoArpeggio(int Tick);
	// Store the vibrato speed and depth
	void InitVibrato(uint8 Speed, uint8 Depth);
	// Apply vibrato to the period
	void UpdateVibrato();
	// Store the tremolo speed and depth
	void InitTremolo(uint8 Speed, uint8 Depth);
	// Apply tremolo to the volume
	void UpdateTremolo();
	// Set panning in the song 8xx range
	void DoSetPanning(uint8 Param);
	// Start the note at the offset
	void DoSampleOffset(int SampleOffset);
	// Add the offset to the sample start on every 9xx row
	void DoProtrackerSampleOffset(int SampleOffset);
	// Move the sample start by the offset if it stays before loop end or data length
	bool AddSampleOffset();
	// Set the loop start or jump back to it
	void DoPatternRepeat(FModuleState* pState, int Count);

	// Returns true if the row has a tone portamento
	bool IsTonePortamento() const;
	// Returns true if the row has an EDx with a delay
	bool IsNoteDelay() const;
	// Returns true if PT keeps the previous period on tick 0
	bool IsPeriodKept() const;
	// Returns true if a FLAG_* flag is set
	bool HasSongFlag(uint32 Flag) const { return GetSong()->HasFlag(Flag); }
	// Returns the finetune of the row or sample
	int32 GetFineTune() const;
	// Returns the PT song
	const FModuleSong_PT* GetSong() const { return m_pSequencer->GetSong(); }

private:
	FModuleSequencer_PT* m_pSequencer;
	int32 m_SampleOffset = 0;
	int32 m_SampleStart = 0;								// Sample start moved by 9xx with FLAG_PT_SAMPLE_OFFSET
	int32 m_PatternRepeatStart = 0;
	int32 m_PatternRepeatCount = -1;
	int32 m_TonePortaPeriod = 0;
	uint8 m_TonePortaSpeed = 0;
	uint8 m_GlissandoControl = 0;
	uint8 m_VibratoPosition = 32;
	uint8 m_VibratoControl = 0;
	uint8 m_VibratoSpeed = 0;
	uint8 m_VibratoDepth = 0;
	uint8 m_TremoloPosition = 32;
	uint8 m_TremoloControl = 0;
	uint8 m_TremoloSpeed = 0;
	uint8 m_TremoloDepth = 0;
};
