// ----------------------------------------------------------------
// File: mod_channel_mt.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_channel.h>
#include "mod_sequencer_mt.h"

// ----------------------------------------------------------------
// Class:		FModuleChannel_MT
// Description:	MultiTracker channel
// ----------------------------------------------------------------
class FModuleChannel_MT : public FModuleChannel
{
public:
	static constexpr uint8 MAX_VOLUME	= 64;
	static constexpr uint8 MAX_PAN		= 15;

	// Effects and the E commands MultiTracker plays
	enum
	{
		EFFECT_ARPEGGIO					= 0x0,
		EFFECT_PORTA_UP					= 0x1,
		EFFECT_PORTA_DOWN				= 0x2,
		EFFECT_TONE_PORTA				= 0x3,
		EFFECT_VIBRATO					= 0x4,
		EFFECT_TONE_PORTA_VOLUME_SLIDE	= 0x5,
		EFFECT_VIBRATO_VOLUME_SLIDE		= 0x6,
		EFFECT_TREMOLO					= 0x7,
		EFFECT_SAMPLE_OFFSET			= 0x9,
		EFFECT_VOLUME_SLIDE				= 0xA,
		EFFECT_POSITION_JUMP			= 0xB,
		EFFECT_SET_VOLUME				= 0xC,
		EFFECT_PATTERN_BREAK			= 0xD,
		EFFECT_EXTENDED					= 0xE,
		EFFECT_SET_TEMPO				= 0xF,
	};

	// Extended E commands
	enum
	{
		EXTENDED_FINE_PORTA_UP			= 0x1,
		EXTENDED_FINE_PORTA_DOWN		= 0x2,
		EXTENDED_SET_FINETUNE			= 0x5,
		EXTENDED_SET_PAN				= 0x8,
		EXTENDED_RETRIGGER				= 0x9,
		EXTENDED_FINE_VOLUME_UP			= 0xA,
		EXTENDED_FINE_VOLUME_DOWN		= 0xB,
		EXTENDED_NOTE_CUT				= 0xC,
		EXTENDED_NOTE_DELAY				= 0xD,
		EXTENDED_PATTERN_DELAY			= 0xE,
	};

public:
	explicit FModuleChannel_MT(FModuleSequencer_MT* pSequencer);
	~FModuleChannel_MT() = default;

	// Called every time a new pattern is played
	virtual void ResetPattern(FModuleState*) override { }
	// Finish the previous row before reading the new event
	virtual void ProcessRow(FModuleState*, const FModuleNote&) override;
	// Run the effect after tick 0
	virtual void ProcessEffects(FModuleState*) override;

	// Compute final volume including the global volume (0 - 8192)
	virtual void ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const override;
	// Compute frequency from current period
	virtual int ComputeFinalFrequency() const override { return int(m_Rate); }
	// Returns true if the voice has a rate
	virtual bool HasFinalPeriod() const override { return m_Rate > 0; }

	// Returns the frequency of a note with a finetune in the units of MultiTracker
	static uint32 GetNoteFrequency(int Note, sint8 FineTune);

private:
	// Process one tick and update the GUS voice
	void ProcessTick(int TickCounter);
	// Read the row event
	void ProcessRowEvent(const FModuleNote& Note);
	// Run the effect of the row on a tick
	void ProcessTickEffect(int TickCounter);
	// Start the GUS voice after processing the row
	void StartRowVoice();
	// Start the voice at the given byte offset
	void StartVoice(uint32 Offset);
	// Set mixer rate and volume from the channel
	void SendMixer();

	// Slide pitch by the given period change
	void SlideFrequency(sint32 Slide);
	// Slide towards the target note
	void DoTonePorta(bool bReachTarget);
	// Set the frequency around the base frequency
	void DoVibrato();
	// Vary volume around the row volume
	void DoTremolo();
	// Slide volume up or down by the effect parameter
	void DoVolumeSlide();

private:
	FModuleSequencer_MT* m_pSequencer;

	uint32 m_Frequency = 0;					// Frequency in units of about 0.3 Hz on GUS
	uint32 m_BaseFrequency = 0;				// Frequency vibrato plays around
	uint32 m_PortaTarget = 0;				// Frequency of the tone portamento target
	uint32 m_PortaSpeed = 0;				// Tone portamento speed in the pseudo period
	uint32 m_Rate = 0;						// Rate GUS plays, 0 for none
	uint16 m_Param = 0;						// Effect param of the row, the slide in the pseudo period for 1xx and 2xx
	uint8 m_Effect = 0;						// Effect of the row, 0 after a tone portamento reached the target
	uint8 m_Note = 0;						// Last note that played, 0 for none
	uint8 m_iInstrument = 0;				// Sample number, 0 for none
	sint8 m_Volume = 0;						// 0 - 64
	sint8 m_TremoloVolume = 0;				// Volume tremolo plays around
	sint8 m_FineTune = 0;					// Finetune of the sample
	uint8 m_VibratoParam = 0;				// Vibrato speed in the high and depth in the low nibble
	uint8 m_TremoloParam = 0;				// Tremolo speed in the high and depth in the low nibble
	uint8 m_WavePosition = 0;				// Vibrato and tremolo position, 0 - 63
	uint8 m_SentVolume = 0;					// Volume the mixer plays
	bool m_bKeyOn = false;					// Voice plays, a note cut stops it
	bool m_bStarted = false;				// GUS driver started the voice, else it starts at the next key on
};
