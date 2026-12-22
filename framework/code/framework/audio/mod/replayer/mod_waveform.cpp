// ----------------------------------------------------------------
// File: mod_waveform.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/memory/memory.h>
#include "mod_waveform.h"

// ----------------------------------------------------------------
// Function:	FModuleWaveform
// Description:	N/A
// ----------------------------------------------------------------
FModuleWaveform::FModuleWaveform(const FModuleWaveform& Other)
{
	*this = Other;
}

// ----------------------------------------------------------------
// Function:	~FModuleWaveform
// Description:	N/A
// ----------------------------------------------------------------
FModuleWaveform::~FModuleWaveform()
{
	Destroy();
}

// ----------------------------------------------------------------
// Function:	operator=
// Description:	N/A
// ----------------------------------------------------------------
FModuleWaveform& FModuleWaveform::operator=(const FModuleWaveform& Other)
{
	if (this != &Other)
	{
		Destroy();

		// Copy each channel including interpolation padding
		for (int iChannel = 0; iChannel < 2; iChannel++)
		{
			if (Other.m_pPCM[iChannel] != nullptr)
			{
				m_pPCM[iChannel] = new int16 [Other.m_nSamples + 2];
				FMemory::Copy(m_pPCM[iChannel], Other.m_pPCM[iChannel], (Other.m_nSamples + 2) * sizeof(int16));
			}
		}

		m_nSamples = Other.m_nSamples;
		m_LoopStart = Other.m_LoopStart;
		m_LoopEnd = Other.m_LoopEnd;
		m_SustainLoopStart = Other.m_SustainLoopStart;
		m_SustainLoopEnd = Other.m_SustainLoopEnd;
		m_LoopMode = Other.m_LoopMode;
		m_SustainLoopMode = Other.m_SustainLoopMode;
	}

	return *this;
}

// ----------------------------------------------------------------
// Function:	Allocate
// Description:	N/A
// ----------------------------------------------------------------
void FModuleWaveform::Allocate(const int8* pPCM, uint nSamples)
{
	Destroy();

	if (nSamples > 0)
	{
		m_pPCM[0] = AllocateChannel(pPCM, nSamples);
		m_nSamples = nSamples;
	}
}

// ----------------------------------------------------------------
// Function:	Allocate
// Description:	N/A
// ----------------------------------------------------------------
void FModuleWaveform::Allocate(const int16* pPCM, uint nSamples)
{
	Destroy();

	if (nSamples > 0)
	{
		m_pPCM[0] = AllocateChannel(pPCM, nSamples);
		m_nSamples = nSamples;
	}
}

// ----------------------------------------------------------------
// Function:	AllocateStereo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleWaveform::AllocateStereo(const int8* pPCMLeft, const int8* pPCMRight, uint nSamples)
{
	Destroy();

	if (nSamples > 0)
	{
		m_pPCM[0] = AllocateChannel(pPCMLeft, nSamples);
		m_pPCM[1] = AllocateChannel(pPCMRight, nSamples);
		m_nSamples = nSamples;
	}
}

// ----------------------------------------------------------------
// Function:	AllocateStereo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleWaveform::AllocateStereo(const int16* pPCMLeft, const int16* pPCMRight, uint nSamples)
{
	Destroy();

	if (nSamples > 0)
	{
		m_pPCM[0] = AllocateChannel(pPCMLeft, nSamples);
		m_pPCM[1] = AllocateChannel(pPCMRight, nSamples);
		m_nSamples = nSamples;
	}
}

// ----------------------------------------------------------------
// Function:	Create
// Description:	N/A
// ----------------------------------------------------------------
void FModuleWaveform::Create(LLoopMode LoopMode, uint LoopStart, uint LoopEnd, LLoopMode SustainLoopMode, uint SustainLoopStart, uint SustainLoopEnd)
{
	F_ASSERT(m_pPCM[0] != nullptr);

	if (LoopMode != LLoopMode::NONE)
		F_ASSERT(LoopStart < LoopEnd && LoopEnd <= m_nSamples);
	if (SustainLoopMode != LLoopMode::NONE)
		F_ASSERT(SustainLoopStart < SustainLoopEnd && SustainLoopEnd <= m_nSamples);

	m_LoopStart = LoopStart;
	m_LoopEnd = LoopEnd;
	m_LoopMode = LoopMode;
	m_SustainLoopStart = SustainLoopStart;
	m_SustainLoopEnd = SustainLoopEnd;
	m_SustainLoopMode = SustainLoopMode;

	// Padding needed by interpolation
	for (int16* pPCM : m_pPCM)
	{
		if (pPCM != nullptr)
		{
			pPCM[m_nSamples] = pPCM[m_nSamples - 1];
			pPCM[m_nSamples + 1] = pPCM[m_nSamples - 1];
		}
	}
}

// ----------------------------------------------------------------
// Function:	Destroy
// Description:	N/A
// ----------------------------------------------------------------
void FModuleWaveform::Destroy()
{
	delete [] m_pPCM[0];
	delete [] m_pPCM[1];
	m_pPCM[0] = nullptr;
	m_pPCM[1] = nullptr;
	m_nSamples = 0;
}

// ----------------------------------------------------------------
// Function:	InvertSample
// Description:	N/A
// ----------------------------------------------------------------
void FModuleWaveform::InvertSample(const uint iSample)
{
	F_ASSERT(iSample < m_nSamples);

	for (int16* pPCM : m_pPCM)
	{
		if (pPCM != nullptr)
		{
			pPCM[iSample] = int16(pPCM[iSample] ^ 0xFFFF);

			// Padding needed by interpolation
			if (iSample == m_nSamples - 1)
			{
				pPCM[m_nSamples] = pPCM[iSample];
				pPCM[m_nSamples + 1] = pPCM[iSample];
			}
		}
	}
}

// ----------------------------------------------------------------
// Function:	AllocateChannel
// Description:	N/A
// ----------------------------------------------------------------
int16* FModuleWaveform::AllocateChannel(const int8* pPCM, uint nSamples)
{
	int16* pChannel = new int16 [nSamples + 2];

	for (uint i = 0; i < nSamples; i++)
		pChannel[i] = pPCM[i] << 8;

	return pChannel;
}

// ----------------------------------------------------------------
// Function:	AllocateChannel
// Description:	N/A
// ----------------------------------------------------------------
int16* FModuleWaveform::AllocateChannel(const int16* pPCM, uint nSamples)
{
	int16* pChannel = new int16 [nSamples + 2];
	FMemory::Copy(pChannel, pPCM, nSamples * 2);

	return pChannel;
}
