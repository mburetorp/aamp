// ----------------------------------------------------------------
// File: mod_channel_psm.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_channel.h>
#include "mod_sequencer_psm.h"

// ----------------------------------------------------------------
// Class:		FModuleChannel_PSM
// Description:	MASI MLPR channel
// ----------------------------------------------------------------
class FModuleChannel_PSM : public FModuleChannel
{
public:
	static constexpr uint8 NOTE_NONE			= 0x00;
	static constexpr uint8 NOTE_OFF				= 0xFF;
	static constexpr uint16 PERIOD_LIMIT_MIN	= 0x1C4;
	static constexpr uint16 PERIOD_LIMIT_MAX	= 0xD60;
	static constexpr uint32 PERIOD_CLOCK		= 0xDCB000;
	static constexpr uint32 PERIOD_SCALE		= 0x21000;
	static constexpr uint8 MAX_VOLUME			= 0x7F;

	// Effects
	enum
	{
		EFFECT_FINE_VOLUME_UP					= 0x01,
		EFFECT_VOLUME_UP						= 0x02,
		EFFECT_FINE_VOLUME_DOWN					= 0x03,
		EFFECT_VOLUME_DOWN						= 0x04,
		EFFECT_VOLUME_UP_CONTINUE				= 0x05,		// No param, slides with the last one
		EFFECT_FINE_PORTA_UP					= 0x0B,
		EFFECT_PORTA_UP							= 0x0C,
		EFFECT_FINE_PORTA_DOWN					= 0x0D,
		EFFECT_PORTA_DOWN						= 0x0E,
		EFFECT_TONE_PORTA						= 0x0F,
		EFFECT_TONE_PORTA_VOLUME_UP				= 0x10,
		EFFECT_TONE_PORTA_VOLUME_DOWN			= 0x11,
		EFFECT_VIBRATO							= 0x15,
		EFFECT_VIBRATO_WAVEFORM					= 0x16,
		EFFECT_VIBRATO_VOLUME_UP				= 0x17,
		EFFECT_VIBRATO_VOLUME_DOWN				= 0x18,
		EFFECT_TREMOLO							= 0x1F,
		EFFECT_TREMOLO_WAVEFORM					= 0x20,
		EFFECT_SAMPLE_OFFSET					= 0x29,		// Three param bytes, low byte first
		EFFECT_RETRIG							= 0x2A,
		EFFECT_NOTE_CUT							= 0x2B,
		EFFECT_NOTE_DELAY						= 0x2C,
		EFFECT_SAMPLE_OFFSET_REPEAT				= 0x2D,		// No param, the last sample offset
		EFFECT_PATTERN_BREAK					= 0x34,
		EFFECT_PATTERN_LOOP						= 0x35,
		EFFECT_PATTERN_DELAY					= 0x36,
		EFFECT_SET_SPEED						= 0x3D,
		EFFECT_SET_TEMPO						= 0x3E,
		EFFECT_ARPEGGIO							= 0x47,
		EFFECT_FINETUNE							= 0x48,
		EFFECT_SET_PANNING						= 0x49,
		EFFECT_COUNT							= 0x50,
	};

public:
	explicit FModuleChannel_PSM(FModuleSequencer_PSM* pSequencer);
	~FModuleChannel_PSM() = default;

	// Called every time a new pattern is played
	virtual void ResetPattern(FModuleState*) override { }
	// Read the row event
	virtual void ProcessRow(FModuleState*, const FModuleNote&) override;
	// Run the effect after tick 0 and on repeated rows
	virtual void ProcessEffects(FModuleState*) override;

	// Compute final volume including the global volume (0 - 8192)
	virtual void ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const override;
	// Compute frequency from current period
	virtual int ComputeFinalFrequency() const override { return int(m_MixRate); }
	// Returns true if the voice has a rate
	virtual bool HasFinalPeriod() const override { return m_MixRate > 0; }

	// Update the virtual channel from the voice
	void UpdateFromVoice();

	// Returns the number of param bytes an effect has
	static int GetEffectParamCount(int Effect);
	// Convert a packed MLPR note to a semitone index
	static int GetNoteNumber(uint8 Note) { return (Note >> 4) * 12 + (Note & 0xF); }

private:
	// Returns true if the playing song has the channel
	bool IsActive() const { return GetChannel() < m_pSequencer->GetNumSongChannels(); }
	// Returns the period of a note
	uint16 GetPeriod(uint8 Note) const;

	// Read the event and start the note
	void ReadEvent(const FModuleNote& Note);
	// Load the instrument sample header
	void LoadInstrument(bool bKeepVolume);
	// Send period and volume to the voice
	void SendVoice();

	// Run the effect on tick 0
	void ProcessTickZeroEffect();
	// Run the effect on the other ticks
	void ProcessTickEffect();

	// Slide the volume up
	void SlideVolumeUp(uint8 Slide);
	// Slide the volume down
	void SlideVolumeDown(uint8 Slide);
	// Slide volume up, reusing the last step for 0
	void DoVolumeUp();
	// Slide volume down, reusing the last step for 0
	void DoVolumeDown();
	// Slide the period down
	void DoPortaUp(int Speed);
	// Slide the period up
	void DoPortaDown(int Speed);
	// Slide to the target, reusing the last speed for 0
	void DoTonePorta(int Speed);
	// Apply vibrato to the output period
	void DoVibrato();
	// Apply tremolo to the output volume
	void DoTremolo();
	// Restart the voice every param ticks
	void DoRetrig();
	// Cut the volume on the param tick
	void DoNoteCut();
	// Restart the voice on the param tick
	void DoNoteDelay();
	// Cycle through the three arpeggio pitches
	void DoArpeggio();

private:
	FModuleSequencer_PSM* m_pSequencer;
	int32 m_Tick = 0;										// Tick of the row
	uint32 m_C4Frequency = 0x2100;							// C4 rate, 2100h after a clear
	uint32 m_Position = 0;									// Sample position of the next start
	uint32 m_SavedPosition = 0;								// Last sample offset
	uint32 m_MixRate = 0;									// Driver rate
	uint32 m_nMixStarts = 0;								// Voice starts the mixer has seen
	uint16 m_Period = 0;									// Current period
	uint16 m_PortaTarget = 0;								// Tone portamento target
	uint16 m_SendPeriod = 0;								// Period sent on the tick or 0
	uint8 m_iMixVoice = FModuleSequencer_PSM::NO_VOICE;		// Voice the mixer follows
	uint8 m_MixLevelL = 0;									// Driver left level, 0 - 127
	uint8 m_MixLevelR = 0;									// Driver right level, 0 - 127
	uint8 m_iVoice = FModuleSequencer_PSM::NO_VOICE;		// Driver voice or NO_VOICE
	uint8 m_Note = NOTE_NONE;								// Note of the row
	uint8 m_LastNote = NOTE_NONE;							// Last note, for the arpeggio
	uint8 m_Instrument = 0;									// Last instrument
	uint8 m_Effect = 0;										// Effect of the row
	uint8 m_Param = 0;										// Last effect param
	uint8 m_Volume = 0;										// 0 - 127, may be raw sample volume above
	uint8 m_SendVolume = FModuleSequencer_PSM::NO_VOLUME;	// Volume sent on the tick or NO_VOLUME
	uint8 m_VolumeSlide = 0;								// Last volume slide, bit 7 set for up
	uint8 m_PortaSpeed = 0;									// Tone portamento speed
	uint8 m_Vibrato = 0;									// Speed in the high and depth in the low nibble
	uint8 m_VibratoPosition = 0;							// Vibrato position, bit 7 for negative
	uint8 m_Tremolo = 0;									// Speed in the high and depth in the low nibble
	uint8 m_TremoloPosition = 0;							// Tremolo position, bit 7 for negative
	uint8 m_Waveforms = 0;									// Vibrato in the low and tremolo in the high nibble
	uint8 m_iHeaderSample = 0;								// Sample number of the loaded header
	uint8 m_HeaderType2 = 0;								// Surround and centre bits of the loaded header
	bool m_bInstrumentLoaded = false;						// Event loaded a header
};
