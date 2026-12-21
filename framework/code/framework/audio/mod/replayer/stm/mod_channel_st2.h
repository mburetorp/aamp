// ----------------------------------------------------------------
// File: mod_channel_st2.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_channel.h>
#include "mod_sequencer_st2.h"

// ----------------------------------------------------------------
// Class:		FModuleChannel_ST2
// Description:	Scream Tracker 2 channel
// ----------------------------------------------------------------
class FModuleChannel_ST2 : public FModuleChannel
{
public:
	static constexpr uint32 RATE_SCALE			= 36072500;
	static constexpr uint16 PERIOD_LIMIT_MIN	= 551;
	static constexpr uint8 SLIDE_SCALE			= 10;
	static constexpr uint8 MAX_VOLUME			= 64;
	static constexpr uint8 NO_VOLUME			= 65;
	static constexpr uint8 NOTE_NONE			= 0xFF;
	static constexpr uint8 NOTE_OFF				= 0xFE;

	// Effects, J is arpeggio and does nothing
	enum
	{
		EFFECT_SET_TEMPO						= 0x01,
		EFFECT_PATTERN_JUMP						= 0x02,
		EFFECT_PATTERN_BREAK					= 0x03,
		EFFECT_VOLUME_SLIDE						= 0x04,
		EFFECT_PORTA_DOWN						= 0x05,
		EFFECT_PORTA_UP							= 0x06,
		EFFECT_TONE_PORTA						= 0x07,
		EFFECT_VIBRATO							= 0x08,
		EFFECT_TREMOR							= 0x09,
	};

public:
	explicit FModuleChannel_ST2(FModuleSequencer_ST2* pSequencer);
	~FModuleChannel_ST2() = default;

	// Called every time a new pattern is played
	virtual void ResetPattern(FModuleState*) override { }
	// Read the row event
	virtual void ProcessRow(FModuleState*, const FModuleNote&) override;
	// Run the effect after tick 0
	virtual void ProcessEffects(FModuleState*) override;

	// Compute final volume including the global volume (0 - 8192)
	virtual void ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const override;
	// Compute frequency from current period
	virtual int ComputeFinalFrequency() const override { return int(m_Rate); }
	// Returns true if the voice has a rate
	virtual bool HasFinalPeriod() const override { return m_Rate > 0; }

	// Returns the period at a position in the period table
	static uint16 GetTablePeriod(int Position);

private:
	// Returns the note index or NOTE_OFF for a note off
	int GetNotePosition() const { return m_Note == NOTE_OFF ? NOTE_OFF : m_Note / 12 * 16 + m_Note % 12; }

	// Advance the sample position by one tick
	void StepPosition();
	// Read the note, sample and volume of the row
	void TriggerNote();
	// Load the selected sample header
	void LoadSample();
	// Continue the voice in the loaded sample
	void SwapSample();
	// Start the loaded sample at the sample position
	void StartVoice();
	// Set rate from period
	void SendPeriod();
	// Set volume
	void SendVolume();

	// Run the effect on tick 0
	void ProcessRowEffect();
	// Run the effect after tick 0
	void ProcessTickEffect();

	// Slide volume up or down
	void DoVolumeSlide();
	// Slide the period to the target
	void DoTonePorta();
	// Set the period around the target
	void DoVibrato();
	// Alternate between silence and note volume
	void DoTremor();

private:
	FModuleSequencer_ST2* m_pSequencer;

	uint32 m_Position = 0;							// Sample position, 16 fraction bits
	uint32 m_Rate = 0;								// Mixer rate, 0 below the period limit
	uint16 m_Period = 0;							// Current period
	uint16 m_PortaTarget = 0;						// Note period restored after vibrato
	uint16 m_LoopStart = FModuleSong_ST2::NO_LOOP;	// Loop start, NO_LOOP without a loop
	uint16 m_LoopEnd = 0;							// Loop end or sample length, 0 after a note off
	uint16 m_MixVolume = 0;							// Volume with the global volume, silent above 64
	uint8 m_Note = NOTE_NONE;						// Note of the row, NOTE_NONE or NOTE_OFF
	uint8 m_iSample = 0;							// Sample number of the row
	uint8 m_VolumeColumn = NO_VOLUME;				// Volume of the row
	uint8 m_Effect = 0;								// Effect of the row
	uint8 m_Param = 0;								// Effect param of the row
	uint8 m_iLoadedSample = 0;						// Sample number of the sample data, 0 for none
	uint8 m_iVoiceSample = 0;						// Sample number the voice plays, 0 for none
	uint8 m_Volume = 0;								// 0 - 64, silent above
	uint8 m_NoteVolume = 0;							// Volume tremor returns to
	uint8 m_VibratoPosition = 0;					// Vibrato position, 0 - 7Eh in steps of 2
	uint8 m_TremorCounter = 0;						// Ticks left in the tremor state
	bool m_bTremorOn = false;						// Tremor plays the volume
};
