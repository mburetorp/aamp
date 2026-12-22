// ----------------------------------------------------------------
// File: mod_waveform.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/base/base.h>

// ----------------------------------------------------------------
// Class:		FModuleWaveform
// Description:	N/A
// ----------------------------------------------------------------
class FModuleWaveform
{
public:
	enum class LLoopMode : uint8
	{
		NONE,
		FORWARD,
		BIDIRECTIONAL
	};

	FModuleWaveform() = default;
	FModuleWaveform(const FModuleWaveform&);
	~FModuleWaveform();

	// Allocate mono from signed 8 bit PCM
	void Allocate(const int8* pPCM, uint nSamples);
	// Allocate mono from signed 16 bit PCM
	void Allocate(const int16* pPCM, uint nSamples);
	// Allocate stereo from two channels of signed 8 bit PCM
	void AllocateStereo(const int8* pPCMLeft, const int8* pPCMRight, uint nSamples);
	// Allocate stereo from two channels of signed 16 bit PCM
	void AllocateStereo(const int16* pPCMLeft, const int16* pPCMRight, uint nSamples);
	// Create must be called after Allocate or AllocateStereo
	void Create(LLoopMode, uint LoopStart, uint LoopEnd, LLoopMode SustainLoopMode = LLoopMode::NONE, uint SustainLoopStart = 0, uint SustainLoopEnd = 0);
	// Free memory
	void Destroy();

	// Invert sample at position
	void InvertSample(uint iSample);

	// Returns channel PCM data or nullptr for the right channel of a mono sample
	const int16* GetPCM(int iChannel) const { return m_pPCM[iChannel]; }
	// Returns true if the waveform has a right channel
	bool IsStereo() const { return m_pPCM[1] != nullptr; }
	// Returns the loop mode
	LLoopMode GetLoopMode() const { return m_LoopMode; }
	// Returns the number of samples
	uint GetNumSamples() const { return m_nSamples; }
	// Returns the loop start sample position
	uint GetLoopStart() const { return m_LoopStart; }
	// Returns the loop end sample position
	uint GetLoopEnd() const { return m_LoopEnd; }
	// Returns the sustain loop mode used until voice release
	LLoopMode GetSustainLoopMode() const { return m_SustainLoopMode; }
	// Returns the sustain loop start sample position
	uint GetSustainLoopStart() const { return m_SustainLoopStart; }
	// Returns the sustain loop end sample position
	uint GetSustainLoopEnd() const { return m_SustainLoopEnd; }

	// Replace the data and loops with a copy of a waveform
	FModuleWaveform& operator = (const FModuleWaveform&);

private:
	// Allocate one channel from signed 8 bit PCM with room for the interpolation padding
	static int16* AllocateChannel(const int8* pPCM, uint nSamples);
	// Allocate one channel from signed 16 bit PCM with room for the interpolation padding
	static int16* AllocateChannel(const int16* pPCM, uint nSamples);

private:
	int16* m_pPCM[2] = {};
	uint32 m_nSamples = 0;
	uint32 m_LoopStart = 0;
	uint32 m_LoopEnd = 0;
	uint32 m_SustainLoopStart = 0;
	uint32 m_SustainLoopEnd = 0;
	LLoopMode m_LoopMode = LLoopMode::NONE;
	LLoopMode m_SustainLoopMode = LLoopMode::NONE;
};
