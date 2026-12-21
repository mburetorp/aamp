// ----------------------------------------------------------------
// File: mod_channel_psm16.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_channel.h>
#include "mod_sequencer_psm16.h"

// ----------------------------------------------------------------
// Class:		FModuleChannel_PSM16
// Description:	MASI LPR channel
// ----------------------------------------------------------------
class FModuleChannel_PSM16 : public FModuleChannel
{
public:
	static constexpr uint32 RATE_SCALE			= 0x6B;
	static constexpr uint16 PERIOD_LIMIT_MIN	= 0x71;
	static constexpr uint16 PERIOD_LIMIT_MAX	= 0x358;
	static constexpr uint8 MAX_VOLUME			= 0x40;
	static constexpr uint8 PERIOD_TABLE_NOTES	= FModuleUtil::MOD_PERIOD_NOTES + 1;

	// Effects
	enum
	{
		EFFECT_FINE_VOLUME_UP					= 0x01,
		EFFECT_VOLUME_UP						= 0x02,
		EFFECT_FINE_VOLUME_DOWN					= 0x03,
		EFFECT_VOLUME_DOWN						= 0x04,
		EFFECT_FINE_PORTA_UP					= 0x0A,
		EFFECT_PORTA_UP							= 0x0B,
		EFFECT_FINE_PORTA_DOWN					= 0x0C,
		EFFECT_PORTA_DOWN						= 0x0D,
		EFFECT_TONE_PORTA						= 0x0E,
		EFFECT_GLISSANDO						= 0x0F,
		EFFECT_TONE_PORTA_VOLUME_UP				= 0x10,
		EFFECT_TONE_PORTA_VOLUME_DOWN			= 0x11,
		EFFECT_VIBRATO							= 0x14,
		EFFECT_VIBRATO_WAVEFORM					= 0x15,
		EFFECT_VIBRATO_VOLUME_UP				= 0x16,
		EFFECT_VIBRATO_VOLUME_DOWN				= 0x17,
		EFFECT_TREMOLO							= 0x1E,
		EFFECT_TREMOLO_WAVEFORM					= 0x1F,
		EFFECT_SAMPLE_OFFSET					= 0x28,
		EFFECT_RETRIG							= 0x29,
		EFFECT_NOTE_CUT							= 0x2A,
		EFFECT_NOTE_DELAY						= 0x2B,
		EFFECT_PATTERN_JUMP						= 0x32,
		EFFECT_PATTERN_BREAK					= 0x33,
		EFFECT_PATTERN_LOOP						= 0x34,
		EFFECT_PATTERN_DELAY					= 0x35,
		EFFECT_SET_SPEED						= 0x3C,
		EFFECT_SET_TEMPO						= 0x3D,
		EFFECT_ARPEGGIO							= 0x46,
		EFFECT_FINETUNE							= 0x47,
		EFFECT_SET_PANNING						= 0x48,
	};

public:
	explicit FModuleChannel_PSM16(FModuleSequencer_PSM16* pSequencer);
	~FModuleChannel_PSM16() = default;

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

	// Set pan for the next start (0 - 15)
	void SetStartPanning(uint8 Panning) { m_Panning = Panning; }

	// Returns the period at the given index or 0 outside the table
	static uint16 GetTablePeriod(int Position);

private:
	// Returns true if the channel runs the effects
	bool IsPlayChannel() const { return GetChannel() < m_pSequencer->GetSong()->GetNumPlayChannels(); }
	// Returns the period of a note with the finetune of the channel
	uint16 GetNotePeriod(uint8 Note) const { return GetTablePeriod((m_Finetune & 0xF) * PERIOD_TABLE_NOTES + Note - 1); }

	// Load the instrument sample header
	void LoadInstrument();
	// Set the note as the portamento target
	void SetTonePortaTarget();

	// Set voice volume
	void SendVolume(uint8 Volume);
	// Set voice rate for nonzero periods
	void SendPeriod(uint16 Period);
	// Start the sample or stop the voice if no sample can play
	void StartVoice();
	// Play the voice from the new position
	void RestartVoice();

	// Run the effect on tick 0
	void ProcessTickZeroEffect();
	// Run the effect on the other ticks
	void ProcessTickEffect();

	// Slide the volume up by the param
	void DoVolumeUp();
	// Slide the volume down by the param
	void DoVolumeDown();
	// Slide the period down
	void DoPortaUp();
	// Slide the period up
	void DoPortaDown();
	// Slide to the target in semitone steps when glissando is on
	void DoTonePorta();
	// Apply vibrato to the output period
	void DoVibrato();
	// Apply tremolo to the output volume
	void DoTremolo();
	// Restart the voice every param ticks
	void DoRetrig();
	// Cut the volume on the param tick
	void DoNoteCut();
	// Start the note on the param tick
	void DoNoteDelay();
	// Restart the voice and advance the next start position
	void DoSampleOffset();
	// Cycle through the three arpeggio pitches
	void DoArpeggio();

private:
	FModuleSequencer_PSM16* m_pSequencer;
	int32 m_Tick = 0;						// Tick of the row
	uint32 m_Position = 0;					// Sample position of the next start
	uint32 m_Offset = 0;					// Sample offset of the row
	uint32 m_MixRate = 0;					// Driver rate
	uint16 m_C2Frequency = 0;				// C2 rate of the sample header
	uint16 m_Period = 0;					// Current period
	uint16 m_PortaTarget = 0;				// Tone portamento target, 0 for none
	uint8 m_MixVolume = 0;					// Driver volume, 0 - 64
	uint8 m_MixPanning = 0;					// Driver pan, 0 - 15
	uint8 m_Note = 0;						// Note of the row, 1 - 61
	uint8 m_LastNote = 0;					// Note the period is at
	uint8 m_PortaNote = 0;					// Tone portamento target note
	uint8 m_Instrument = 0;					// Instrument of the row
	uint8 m_iSample = 0;					// Instrument - 1
	uint8 m_Effect = 0;						// Effect of the row
	uint8 m_Param = 0;						// Effect param of the row
	uint8 m_Volume = 0;						// 0 - 64, may be raw sample volume above
	uint8 m_Finetune = 0;					// Finetune in the low nibble
	uint8 m_PortaSpeed = 0;					// Tone portamento speed
	uint8 m_Vibrato = 0;					// Speed in the high and depth in the low nibble
	uint8 m_VibratoPosition = 0;			// Vibrato position, bit 7 for negative
	uint8 m_Tremolo = 0;					// Speed in the high and depth in the low nibble
	uint8 m_TremoloPosition = 0;			// Tremolo position, bit 7 for negative
	uint8 m_Waveforms = 0;					// Vibrato in the low and tremolo in the high nibble
	uint8 m_Glissando = 0;					// Glissando when not 0
	uint8 m_Panning = 0;					// 0 - 15, sent at the next start
	bool m_bPortaUp = false;				// Tone portamento up in pitch
	bool m_bHasInstrument = false;			// Instrument has loaded
};
