// ----------------------------------------------------------------
// File: mod_virtualchannel.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include "mod.h"
#include "mod_replayer.h"

// ----------------------------------------------------------------
// Class:		FModuleVirtualChannel
// Description:	Voice controlled by a tracker channel
// ----------------------------------------------------------------
class FModuleVirtualChannel
{
public:
	virtual ~FModuleVirtualChannel() = default;

	// Compute final volume including the global volume (0 - 8192)
	virtual void ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const pure;
	// Compute frequency from current period
	virtual int ComputeFinalFrequency() const pure;
	// Returns true if the final period is above 0
	virtual bool HasFinalPeriod() const { return m_Period > 0; }

	// Initialize virtual channel with the index and the pattern channel that owns it
	void Initialize(const FModuleSong* pModule, int iVirtualChannel, int iChannel);
	// Set the pattern channel that owns the virtual channel
	void SetChannel(int iChannel);

	// Restart the voice at the configured sample offset
	virtual void RetrigVoice();
	// Stop voice
	void StopVoice();
	// Resume a stopped voice
	void ResumeVoice();
	// Leave the sustain loop of the voice
	void ReleaseSustainLoop() { m_MixerChanges |= F_MOD_MIXERCHANGE_RELEASE_SUSTAIN_LOOP; }
	// Continue in the loop of the active sample when the current loop or sample ends
	void QueueSampleSwap();
	// Turn the voice around at the current position
	void SetBackwards(bool);
	// Move a playing voice to a sample position
	void SetPosition(int Position);
	// Flag that a specific mixer state has changed
	void FlagMixerChange(int Flags) { m_MixerChanges |= Flags; }
	// Apply mixer changes to frame
	virtual void ApplyMixerChanges(FModuleFrame& rFrame);

	// Set muted on/off
	void SetMuted(bool);
	// Set volume
	void SetVolume(int);
	// Set volume add (tremolo)
	void SetVolumeAdd(int);
	// Set panning
	void SetPanning(int);
	// Set period add
	void SetPeriod(int);
	// Set period add (vibrato)
	void SetPeriodAdd(int);
	// Set second period add (instrument vibrato)
	void SetPeriodAdd2(int);
	// Set resonant filter cutoff (0 - 32385 or -1 for off) and resonance (0 - 127)
	void SetResonantFilter(int Cutoff, int Resonance);
	// Set sample position to use when restarting voice
	void SetTrigPosition(int Position) { m_TrigPosition = Position; }
	// Set whether the loop waits for the sample end
	void SetTrigDeferLoop(bool bDefer) { m_bTrigDeferLoop = bDefer; }
	// Set active instrument and sample
	void SetActiveInstrumentSample(int iInstrument, int iSample);
	// Set active instrument and sample from note number
	void SetActiveInstrumentSampleFromNote(int iInstrument, int Note);
	// Set active instrument and sample of a playing voice without restarting it
	void SwapActiveInstrumentSample(int iInstrument, int iSample);
	// Set active instrument without a sample, for an instrument that plays no samples
	void SwapActiveInstrument(int iInstrument);
	// Invalidate active instrument and sample
	void ClearActiveInstrumentSample();

	// Returns the index of the virtual channel
	F_INLINE int GetVirtualChannel() const { return m_iVirtualChannel; }
	// Returns the pattern channel that owns the virtual channel
	F_INLINE int GetChannel() const { return m_iChannel; }
	// Returns the volume
	F_INLINE int GetVolume() const { return m_Volume; }
	// Returns the volume add
	F_INLINE int GetVolumeAdd() const { return m_VolumeAdd; }
	// Returns the highest volume SetVolume allows
	F_INLINE int GetVolumeMax() const { return m_VolumeMax; }
	// Returns the panning
	F_INLINE int GetPanning() const { return m_Panning; }
	// Returns the period
	F_INLINE int GetPeriod() const { return m_Period; }
	// Returns the period add
	F_INLINE int GetPeriodAdd() const { return m_PeriodAdd; }
	// Returns the second period add
	F_INLINE int GetPeriodAdd2() const { return m_PeriodAdd2; }
	// Returns the resonant filter cutoff or -1 if off
	F_INLINE int GetFilterCutoff() const { return m_FilterCutoff; }
	// Returns the resonant filter resonance
	F_INLINE int GetFilterResonance() const { return m_FilterResonance; }
	// Returns a pointer to the active sample
	const FModuleSample* GetActiveSample() const { return m_pSample; }
	// Returns a pointer to the active instrument
	const FModuleInstrument* GetActiveInstrument() const { return m_pInstrument; }

	// Returns true if muted
	F_INLINE bool IsMuted() const { return m_bMuted; }
	// Returns true if playing
	F_INLINE bool IsPlaying() const { return m_bPlaying; }
	// Returns true if the voice plays backwards
	F_INLINE bool IsBackwards() const { return m_bBackwards; }

protected:
	// Set the highest volume SetVolume allows (0 - 64)
	void SetVolumeMax(int VolumeMax);
	// Returns the song
	const FModuleSong* GetSong() const { return m_pSong; }
	// Returns true if any of the F_MOD_MIXERCHANGE_* flags is set for this tick
	bool HasMixerChange(int Flags) const { return (m_MixerChanges & Flags) != 0; }

private:
	const FModuleSong* m_pSong = nullptr;				// Pointer to song
	const FModuleSample* m_pSample = nullptr;			// Pointer to active sample
	const FModuleInstrument* m_pInstrument = nullptr;	// Pointer to active instrument

	int32 m_TrigPosition = 0;
	int32 m_Position = 0;								// Position a playing voice moves to
	int32 m_Period = 0;									// Current channel period
	int32 m_PeriodAdd = 0;								// Used by effects (vibrato & arpeggio)
	int32 m_PeriodAdd2 = 0;								// Used by instrument auto-vibrato
	int32 m_Volume = 0;									// Current channel volume (0 - 64)
	int32 m_VolumeAdd = 0;								// Used by effects (tremolo)
	int32 m_FilterCutoff = -1;							// Resonant filter cutoff (0 - 32385) or -1 for off
	int32 m_iActiveInstrument = -1;						// Active instrument number
	int32 m_iActiveSample = -1;							// Active sample number
	uint16 m_iVirtualChannel = 0;						// Virtual channel index
	uint8 m_iChannel = 0;								// Pattern channel that owns the virtual channel
	uint16 m_MixerChanges = F_MOD_MIXERCHANGE_VOLUME;	// Mixer changes made in a tick (period, volume, pan)
	uint8 m_Panning = 128;								// Current channel pan (0 - 255)
	uint8 m_VolumeMax = 64;								// Highest channel volume (0 - 64)
	uint8 m_FilterResonance = 0;						// Resonant filter resonance (0 - 127)
	bool m_bMuted = false;								// Channel is muted
	bool m_bPlaying = false;							// Channel is playing
	bool m_bTrigDeferLoop = false;						// Loop waits for the sample end
	bool m_bBackwards = false;							// Voice plays backwards
};
