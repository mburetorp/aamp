// ----------------------------------------------------------------
// File: mod_channel_dt.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_channel.h>
#include "mod_sequencer_dt.h"

// ----------------------------------------------------------------
// Class:		FModuleChannel_DT
// Description:	Digitrakker channel
// ----------------------------------------------------------------
class FModuleChannel_DT : public FModuleChannel
{
public:
	static constexpr uint16 NO_LOOP_ROW	= 0xFFFF;		// Loop row of a channel without E60
	static constexpr uint8 NO_VOICE_PAN	= 0xFF;			// No pan sent to the voice yet
	static constexpr uint8 MAX_VOLUME	= 254;
	static constexpr uint8 NOTE_OFF		= 0xFF;

	// Envelope states
	enum
	{
		ENVELOPE_SUSTAINED				= 1,
		ENVELOPE_RELEASED				= 2,
	};

	// Flags of GUS voice control byte that the channel keeps
	enum
	{
		CONTROL_16BIT					= F_BIT(2),
		CONTROL_LOOP					= F_BIT(3),
		CONTROL_BIDIRECTIONAL			= F_BIT(4),
		CONTROL_CHANGED					= F_BIT(7),		// E8x changed the loop of the voice
	};

	// Flags of the envelope bytes of an instrument entry, with the envelope number in the low bits
	enum
	{
		ENTRY_USED						= 0x40,
		ENTRY_ENVELOPE					= 0x80,
		ENTRY_ENVELOPE_MASK				= 0x3F,
	};

	// Column effects, where 1 - 6 are G - L in the second column
	enum
	{
		EFFECT_NONE						= 0x0,
		EFFECT_PORTA_UP					= 0x1,
		EFFECT_PORTA_DOWN				= 0x2,
		EFFECT_TONE_PORTA				= 0x3,
		EFFECT_VIBRATO					= 0x4,
		EFFECT_ARPEGGIO					= 0x5,
		EFFECT_VOLUME_UP				= 0x1,
		EFFECT_VOLUME_DOWN				= 0x2,
		EFFECT_MULTI_RETRIGGER			= 0x3,
		EFFECT_TREMOLO					= 0x4,
		EFFECT_TREMOR					= 0x5,
		EFFECT_SET_BPM					= 0x7,
		EFFECT_SET_PAN					= 0x8,
		EFFECT_SET_ENVELOPE				= 0x9,
		EFFECT_POSITION_JUMP			= 0xB,
		EFFECT_MAIN_VOLUME				= 0xC,
		EFFECT_PATTERN_BREAK			= 0xD,
		EFFECT_EXTENDED					= 0xE,
		EFFECT_SET_SPEED				= 0xF,
	};

	// E commands, the high nibble of the param
	enum
	{
		EXTENDED_PAN_LEFT				= 0x1,
		EXTENDED_PAN_RIGHT				= 0x2,
		EXTENDED_VIBRATO_WAVE			= 0x4,
		EXTENDED_SET_FINETUNE			= 0x5,
		EXTENDED_PATTERN_LOOP			= 0x6,
		EXTENDED_TREMOLO_WAVE			= 0x7,
		EXTENDED_SAMPLE_STATUS			= 0x8,
		EXTENDED_RETRIGGER				= 0x9,
		EXTENDED_MAIN_VOLUME_UP			= 0xA,
		EXTENDED_MAIN_VOLUME_DOWN		= 0xB,
		EXTENDED_NOTE_CUT				= 0xC,
		EXTENDED_NOTE_DELAY				= 0xD,
		EXTENDED_PATTERN_DELAY			= 0xE,
		EXTENDED_SAMPLE_OFFSET			= 0xF,
	};

	// Effect column with the effect state
	struct LColumn
	{
		// Write a 16-bit value
		void SetWord(int i, uint16 Value) { m_aData[i] = uint8(Value); m_aData[i + 1] = uint8(Value >> 8); }
		// Returns a word of the data
		uint16 GetWord(int i) const { return uint16(m_aData[i] | m_aData[i + 1] << 8); }

		uint8 m_RowEffect = 0;							// Row effect repeated on pattern delay
		uint8 m_Param = 0;
		uint8 m_Effect = 0;								// Tick effect cleared by fine slides
		uint8 m_aData[8] = {};							// Effect state, the E command * 2 first for E
	};

	// Envelope as the channel runs it
	struct LEnvelope
	{
		uint8 m_iEnvelope = 0;
		uint8 m_State = 0;								// 1 at the sustain point, 2 released
		uint8 m_Point = 0;
		uint8 m_Ticks = 0;								// 0 ended, 1 loads the next point
		uint16 m_Value = 0;								// 8.8, the high byte 0 - 63
		uint16 m_Step = 0;								// Added on the ticks of a segment
	};

public:
	explicit FModuleChannel_DT(FModuleSequencer_DT* pSequencer);
	~FModuleChannel_DT() = default;

	// Clear the pattern loop row
	virtual void ResetPattern(FModuleState*) override;
	// Read the cell and run row effects
	virtual void ProcessRow(FModuleState*, const FModuleNote&) override;
	// Run a later tick or repeat a delayed row
	virtual void ProcessEffects(FModuleState*) override;
	// Returns the pattern loop row and count of the channel
	virtual uint32 GetPatternLoopState() const override { return m_LoopCount != 0 ? uint32(m_LoopRow) << 8 | m_LoopCount : 0; }

	// Compute final volume including the global volume (0 - 8192)
	virtual void ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const override;
	// Compute frequency from current period
	virtual int ComputeFinalFrequency() const override { return int(m_Rate); }
	// Returns true if the voice has a rate
	virtual bool HasFinalPeriod() const override { return m_Rate > 0; }

	// Update fadeout, envelopes, pan and auto vibrato
	void UpdateChannel();
	// Update the GUS voice after the tick
	void UpdateVoice();

private:
	// Run row effects without rereading the cell on a delayed repeat
	void RunRow(int iPattern, int Row, bool bRepeat);
	// Run effects after tick 0
	void RunTick(int Tick);
	// Read the cell note, instrument and volume
	void ReadNote(const uint8* pCell);
	// Prepare the sample for playback
	void StartSample();

	// Run the first column effect on the row
	void RunRowEffect1(const uint8* pCell);
	// Run the second column effect on the row
	void RunRowEffect2(const uint8* pCell);
	// Run a row effect supported by either column
	void RunRowSharedEffect(LColumn& rColumn, uint8 Param, const uint8* pCell);
	// Run an E command on the row
	void RunRowExtended(LColumn& rColumn, uint8 Param, const uint8* pCell);
	// Run the first column effect on a tick
	void RunTickEffect1(int Tick);
	// Run the second column effect on a tick
	void RunTickEffect2();
	// Run an E command on a tick
	void RunTickExtended(LColumn& rColumn);

	// Start a pitch slide or apply a fine slide once
	void DoPortamento(LColumn& rColumn, uint8 Param, int Direction);
	// Set the vibrato period
	void DoVibrato(LColumn& rColumn);
	// Set the tremolo volume
	void DoTremolo(LColumn& rColumn);
	// Add to the volume up to 254
	void AddVolume(uint8 Value);
	// Reduce volume to a minimum of 0
	void SubtractVolume(uint8 Value);
	// Schedule a note cut by the last tick
	void SetNoteCut(LColumn& rColumn, uint8 Ticks);

	// Run an envelope for a tick
	void RunEnvelope(LEnvelope& rEnvelope, FModuleSong_DT::LEnvelope Kind);
	// Restart the envelope on the next tick
	void StartEnvelope(LEnvelope& rEnvelope, uint8 iEnvelope);

	// Returns the loop variant of a sample the voice control plays
	FModuleSong_DT::LSampleVariant GetControlVariant(int iSample) const;
	// Returns the song sample index of a sample variant
	int GetSongSample(int iSample, FModuleSong_DT::LSampleVariant Variant) const { return iSample + Variant * FModuleSong_DT::MAX_SAMPLES; }
	// Returns the param or the last one for 0
	static uint8 GetMemory(uint8& rMemory, uint8 Param);
	// Returns the param with each nibble of 0 taken from the last one
	static uint8 GetNibbleMemory(uint8& rMemory, uint8 Param);

private:
	FModuleSequencer_DT* m_pSequencer;
	FModuleSong_DT::LSampleVariant m_Variant = FModuleSong_DT::SAMPLE_VARIANT_NONE;
	LEnvelope m_aEnvelopes[FModuleSong_DT::NUM_ENVELOPES];
	LColumn m_aColumns[2];					// Effect columns
	uint32 m_Offset = 0;					// Start offset in bytes, sent with the start
	uint32 m_SampleEnd = 0;					// Last voice byte limits EFx
	uint32 m_C4Frequency = 0;				// Sample C4 frequency tuned by E5x
	uint32 m_Rate = 0;						// Rate GUS plays, 0 for none
	int16 m_AutoVibrato = 0;				// Period offset of the auto vibrato
	uint16 m_Period = 0;					// GUS plays C4 frequency * 3421 / period Hz
	uint16 m_NotePeriod = 0;				// Period of the note on the row, 0 for none
	uint16 m_PortaTarget = 0;				// Period tone portamento slides to
	uint16 m_FadeVolume = 0;				// FFFFh - 0
	uint16 m_FadeSpeed = 0;
	uint16 m_FadeStep = 0;					// Fadeout speed after a key off, else 0
	uint16 m_LoopRow = NO_LOOP_ROW;			// Row before E60
	uint8 m_Volume = 0;						// 0 - 254, where tremolo can reach 255
	uint8 m_TickVolume = 0;					// Volume at the start of the tick
	uint8 m_Note = 0;						// 1 - 254, 0 after a key off
	uint8 m_iInstrument = 0;				// Instrument number, 0 for none
	uint8 m_iSample = 0;					// Sample number - 1, FFh for none
	uint8 m_Control = 0;					// GUS voice control the start sets and E8x changes
	uint8 m_GusVolume = 0;					// Index of GUS volume table
	uint8 m_GusPan = 0;						// Last pan the driver compared (0 - 127)
	uint8 m_VoicePan = NO_VOICE_PAN;		// Pan of the GUS voice
	uint8 m_AutoVibratoPos = 0;
	uint8 m_AutoVibratoSweep = 0;			// 0 - 255
	uint8 m_AutoVibratoSpeed = 0;
	uint8 m_AutoVibratoDepth = 0;
	uint8 m_AutoVibratoSweepStep = 0;		// 255 / (sweep + 1)
	uint8 m_AutoVibratoForm = 0;
	uint8 m_VibratoPos = 0;					// 0 - 3F
	uint8 m_TremoloPos = 0;					// 0 - 3F
	uint8 m_LoopCount = 0;
	uint8 m_PortaParam = 0;					// Last params of the effects with memory
	uint8 m_VibratoParam = 0;
	uint8 m_TremoloParam = 0;
	uint8 m_SlideParam = 0;					// 1xx and 2xx
	uint8 m_VolumeSlideParam = 0;			// G and H
	uint8 m_ArpeggioParam = 0;
	uint8 m_TremorParam = 0;
	uint8 m_RetriggerParam = 0;				// I and E9
	uint8 m_PanSlideParam = 0;				// E1 and E2
	uint8 m_MainVolumeParam = 0;			// EA and EB
	uint8 m_iVoiceInstrument = 0;			// Instrument number the voice started with
	uint8 m_iVoiceSample = 0;				// Sample the voice plays
	bool m_bStart = false;					// Driver starts the voice
};
