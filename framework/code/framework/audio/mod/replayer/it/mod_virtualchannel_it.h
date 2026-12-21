// ----------------------------------------------------------------
// File: mod_virtualchannel_it.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_virtualchannel.h>
#include "mod_song_it.h"

class FModuleChannel_IT;
class FModuleSequencer_IT;

// ----------------------------------------------------------------
// Class:		FModuleVirtualChannel_IT
// Description:	Impulse Tracker slave channel
// ----------------------------------------------------------------
class FModuleVirtualChannel_IT : public FModuleVirtualChannel
{
	friend class FModuleChannel_IT;
	friend class FModuleSequencer_IT;

	// Position of an envelope
	struct LEnvelopeState
	{
		int32 m_Value = 0;									// Value in 16.16 fixed point
		int32 m_Delta = 0;									// Value step per tick
		uint16 m_Tick = 0;									// Tick of the envelope
		uint16 m_CurNode = 0;								// Point the envelope runs from in the low byte
		uint16 m_NextTick = 0;								// Tick of the point the envelope runs toward
	};

public:
	static constexpr int PAN_SURROUND	= 100;				// Pan of a surround slave or channel
	static constexpr int HOST_DISOWNED	= 0x80;				// Set in the host channel number of a slave that the host has let go

	// Slave flags
	enum
	{
		FLAG_CHAN_ON					= F_BIT(0),
		FLAG_RECALC_PAN					= F_BIT(1),
		FLAG_NOTE_OFF					= F_BIT(2),
		FLAG_FADEOUT					= F_BIT(3),
		FLAG_RECALC_VOLUME				= F_BIT(4),
		FLAG_FREQ_CHANGE				= F_BIT(5),
		FLAG_UPDATE_MIXER_VOLUME		= F_BIT(6),
		FLAG_NEW_NOTE					= F_BIT(8),
		FLAG_NOTE_STOP					= F_BIT(9),
		FLAG_LOOP_CHANGED				= F_BIT(10),
		FLAG_CHANNEL_MUTED				= F_BIT(11),
		FLAG_VOLUME_ENV_ON				= F_BIT(12),
		FLAG_PANENV_ON					= F_BIT(13),
		FLAG_PITCHENV_ON				= F_BIT(14),
		FLAG_PAN_CHANGED				= F_BIT(15)
	};

public:
	explicit FModuleVirtualChannel_IT(FModuleSequencer_IT* pSequencer) { m_pSequencer = pSequencer; }
	~FModuleVirtualChannel_IT() = default;

	// Compute final volume (0 - 8192)
	virtual void ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const override;
	// Returns the frequency in Hz
	virtual int ComputeFinalFrequency() const override { return GetPeriod(); }

	// Update sample volume, pan and auto vibrato
	void UpdateSample();
	// Update instrument envelopes, fadeout, volume, pan and auto vibrato
	void UpdateInstrument();
	// Update the voice and advance the mixer by one tick
	void UpdateMixer(int nMixSamples);
	// Undo temporary volume and frequency changes
	void RestoreTickValues();
	// Recalculate the final volume and pan on the next update
	void RecalculateVolume() { m_Flags |= FLAG_RECALC_PAN | FLAG_RECALC_VOLUME; }
	// Copy slave state and retain the current voice
	void CopySlave(const FModuleVirtualChannel_IT& Source);
	// Returns the host channel of the slave or nullptr
	const FModuleChannel_IT* GetHost() const { return m_pHost; }
	// Returns the value a letter of a MIDI macro sends for the slave or -1 for a letter that sends nothing
	int GetMacroValue(int Letter, int GlobalVolume) const;

	// Raise pitch or lower it for negative values
	void PitchSlideUp(int SlideValue);
	// Lower pitch or raise it for negative values
	void PitchSlideDown(int SlideValue) { PitchSlideUp(-SlideValue); }
	// Slide pitch in steps of 1/768 octave
	void PitchSlideUpLinear(int SlideValue);
	// Slide pitch in Amiga periods
	void PitchSlideUpAmiga(int SlideValue);

	// Returns the value of the IT2 sine (0), ramp down (1) or square (2) waveform at a position
	static int8 GetFineWaveform(int Waveform, uint8 Position);

private:
	// Apply sample auto vibrato
	void UpdateAutoVibrato();
	// Use the sustain loop until note off if available
	void GetLoopInformation();
	// Stop the slave at the sample end
	void EndSample();
	// Stop the slave when a slide takes the frequency out of range
	void CutSlide();
	// Advance the mix position by the requested sample count
	void StepPosition(int32 Delta, uint32 nSamples);
	// Advance a silent voice
	void StepZeroVolume(uint32 nSamples);
	// Advance the voice, returns the number of samples mixed
	uint32 StepMixed(uint32 nSamples);
	// Returns the IT song
	const FModuleSong_IT* GetSong() const;

	// Ramp volume towards the target over the given sample count
	static void RampVolume(int32& rVolume, int32 Destination, uint32 nSamples);
	// Advance the envelope one tick, returns true at the end
	static bool UpdateEnvelope(const FModuleInstrument::LEnvelope& Envelope, LEnvelopeState& rState, bool bSustainReleased);

private:
	using LLoopMode = FModuleWaveform::LLoopMode;

	FModuleSequencer_IT* m_pSequencer;
	FModuleChannel_IT* m_pHost = nullptr;					// Host channel that plays on the slave
	const FModuleSample* m_pSample = nullptr;				// Sample that plays
	const FModuleInstrument_IT* m_pInstrument = nullptr;	// Instrument that plays in instrument mode

	LEnvelopeState m_VolumeEnv;								// Position of the volume envelope
	LEnvelopeState m_PanEnv;								// Position of the pan envelope
	LEnvelopeState m_PitchEnv;								// Position of the pitch or filter envelope

	uint32 m_Frequency = 0;									// Frequency in Hz of the tick
	uint32 m_FrequencySet = 0;								// Frequency in Hz without the effects of the tick
	uint32 m_Delta32 = 0;									// Mix position step per sample in 16.16 fixed point
	uint32 m_Frac32 = 0;									// Fraction of the mix position
	int32 m_SamplingPosition = 0;							// Mix position
	int32 m_MixedPosition = 0;								// Mix position after the last mix, the log restarts the voice when the replayer moves it
	int32 m_LoopBegin = 0;									// Start of the loop that plays
	int32 m_LoopEnd = 0;									// End of the loop that plays
	int32 m_LeftVolume = 0;									// Left mixer volume (0 - 16384)
	int32 m_RightVolume = 0;								// Right mixer volume (0 - 16384)
	int32 m_OldLeftVolume = 0;								// Left mixer volume the volume ramp starts from
	int32 m_OldRightVolume = 0;								// Right mixer volume the volume ramp starts from
	int32 m_LastVolumeL = 0;								// Left final volume of the last VOLUME change
	int32 m_LastVolumeR = 0;								// Right final volume of the last VOLUME change
	LLoopMode m_LoopMode = LLoopMode::NONE;					// Mode of the loop that plays

	uint16 m_Flags = FLAG_NOTE_STOP;						// FLAG_* of the slave
	uint16 m_FinalVolume32768 = 0;							// Final volume (0 - 32768)
	uint16 m_FadeOut = 0;									// Fadeout volume (0 - 1024)
	uint16 m_AutoVibratoDepth = 0;							// Depth of the auto vibrato in 8.8 fixed point
	uint16 m_MIDIBank = 0;									// Filter cutoff of the filter envelope in the low byte and resonance in the high byte
	int16 m_iSample = 0;									// Song sample index
	int16 m_FilterCutoff = -1;								// Cutoff (0 - 32385) or -1 while the filter is off

	uint8 m_AutoVibratoPos = 0;								// Waveform position of the auto vibrato
	uint8 m_Volume = 0;										// Volume of the tick (0 - 64)
	uint8 m_VolumeSet = 0;									// Volume without the effects of the tick (0 - 64)
	uint8 m_ChannelVolume = 0;								// Channel volume (0 - 64)
	uint8 m_SampleVolume = 0;								// Sample global volume (0 - 128)
	uint8 m_Pan = 0;										// Pan of the tick (0 - 64 or PAN_SURROUND)
	uint8 m_PanSet = 0;										// Pan without the effects of the tick
	uint8 m_FinalPan = 0;									// Pan with the separation (0 - 64 or PAN_SURROUND)
	uint8 m_ShowPan = 0;									// Macro letter y sends pan after the envelope but before separation
	uint8 m_FilterQ = 0;									// Resonance (0 - 127)
	uint8 m_FinalVolume128 = 0;								// Final volume (0 - 128) that voice stealing compares
	uint8 m_Note = 0;										// Pattern note that started the slave
	uint8 m_Instrument = 0;									// Pattern instrument that started the slave
	uint8 m_HostChannelNum = 0;								// Host channel with HOST_DISOWNED
	uint8 m_NNA = 0;										// New note action of the instrument
	uint8 m_DCT = 0;										// Duplicate check type of the instrument
	uint8 m_DCA = 0;										// Duplicate check action of the instrument

	bool m_bLoopBackwards = false;							// Ping-pong loop direction
	bool m_bZeroVolumeMix = false;							// Mix routine steps the position without mixing
};
