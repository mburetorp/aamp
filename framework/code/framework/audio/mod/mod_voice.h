// ----------------------------------------------------------------
// File: mod_voice.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <atomic>
#include "replayer/mod_waveform.h"

struct FAudioMixInfo;

// ----------------------------------------------------------------
// Class:		FModuleVoice
// Description:	N/A
// ----------------------------------------------------------------
class FModuleVoice
{
public:
	// Start voice at the specified offset on the sustain loop if the waveform has one
	bool Start(uint SampleOffset);
	// Stop voice with a short fade out
	bool Stop();
	// Resume a stopped voice
	bool Resume();
	// Leave the sustain loop for the normal loop or no loop
	void ReleaseSustainLoop();
	// Play backwards or forwards from the current position, outside of a ping-pong loop
	void SetBackwards(bool bBackwards);
	// Move a playing voice to a sample offset
	void SetPosition(uint SampleOffset);
	// Set mute
	void SetMute(bool bMute) { m_bMute = bMute; }
	// Set volume
	void SetVolume(float32 Left, float32 Right) { m_aVolume[0] = Left; m_aVolume[1] = Right; }
	// Set sample rate
	void SetSampleRate(uint SampleRate) { m_SampleRate = SampleRate; }
	// Set whether a stereo waveform plays the average of the waveform channels on both sides
	void SetDownmix(bool bDownmix) { m_bDownmix = bDownmix; }
	// Set resonant filter cutoff (0 - 32385 or -1 for off) and resonance (0 - 127)
	void SetResonantFilter(int Cutoff, int Resonance) { m_FilterCutoff = Cutoff; m_FilterResonance = Resonance; }
	// Set waveform and looping parameters
	void SetWaveform(const FModuleWaveform*);
	// Set resample interpolation (thread-safe)
	void SetInterpolation(bool bInterpolation);

	// Continue in the loop of another waveform when the current loop or sample ends, returns false if not playing
	bool QueueWaveformLoop(const FModuleWaveform* pWaveform);
	// Play to waveform end and queue a loop of the same waveform
	void DeferLoop();
	// Replace waveform with one with the same length and properties
	void ReplaceWaveform(const FModuleWaveform* pOld, const FModuleWaveform* pNew);
	// Copy RMS from other voice
	void CopyRMS(const FModuleVoice& Source) { m_MeanSquareEnvelope = Source.m_MeanSquareEnvelope; }

	// Returns true if currently playing
	bool IsPlaying() const;
	// Returns RMS without any volume applied
	float32 GetRMS() const { return FMath::Sqrt(m_MeanSquareEnvelope); }

	// Reset
	void Reset(const FAudioMixInfo&);
	// Mix audio
	void Mix(const FAudioMixInfo&, float32 OuterVolume);

private:
	// Set the loop a new note starts on
	void SetStartLoop();
	// Set the loop to play
	void SetLoop(FModuleWaveform::LLoopMode, uint LoopStart, uint LoopEnd);
	// Switch to the queued waveform
	void ApplyWaveformSwap();

	// Returns the mix flags for the current state
	uint32 ComputeMixFlags(float32 TargetVolumeL, float32 TargetVolumeR) const;
	// Select the mix loop for the active flags, returns the frames left unmixed
	template <uint32 TMixFlags, uint32 TFlag>
	uint32 MixSelect(uint32 MixFlags, const FAudioMixInfo&, float32 OuterVolume, float32 TargetVolumeL, float32 TargetVolumeR);
	// Mix with the loop specialized for the mix flags and loop mode, returns the frames left unmixed
	template <uint32 TMixFlags, FModuleWaveform::LLoopMode TLoopMode>
	uint32 MixFrames(const FAudioMixInfo&, float32 OuterVolume, float32 TargetVolumeL, float32 TargetVolumeR);

private:
	FModuleWaveform const* m_pWaveform = nullptr;
	FModuleWaveform const* m_pSwapWaveform = nullptr;
	sint64 m_Position = 0;
	sint64 m_ResumePosition = -1;
	sint64 m_WaveformEnd = 0;
	sint64 m_LoopStart = 0;
	sint64 m_LoopEnd = 0;
	sint64 m_Speed = 0;
	uint32 m_SampleRate = 0;
	sint32 m_FilterCutoff = -1;
	sint32 m_FilterResonance = 0;
	float32 m_aVolume[2] = { 0.0f, 0.0f };
	float32 m_aCurrentVolume[2] = { 0.0f, 0.0f };
	float32 m_aFilterHistory[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float32 m_MeanSquareEnvelope = 0.0f;
	uint8 m_Flags = 0;
	uint8 m_ResumeFlags = 0;
	FModuleWaveform::LLoopMode m_LoopMode = FModuleWaveform::LLoopMode::NONE;
	bool m_bMute = false;
	bool m_bDownmix = false;

	std::atomic<bool> m_bInterpolation = true;
};
