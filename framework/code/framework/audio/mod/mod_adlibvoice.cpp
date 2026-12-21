// ----------------------------------------------------------------
// File: mod_adlibvoice.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/audio/base/mixer/mixer.h>
#include <framework/audio/mod/replayer/mod_instrument.h>
#include "mod_adlibvoice.h"

extern "C"
{
#include <sdk/opl2/opl2/opl2.h>
}

// First operator register of each channel
constexpr uint8 OPL_OPERATOR_OFFSET[] = { 0x00, 0x01, 0x02, 0x08, 0x09, 0x0A, 0x10, 0x11, 0x12 };
// Frames rendered by the chip at a time
constexpr uint32 OPL_BUFFER_FRAMES = 256;

// ----------------------------------------------------------------
// Function:	FModuleAdlibVoice
// Description:	N/A
// ----------------------------------------------------------------
FModuleAdlibVoice::FModuleAdlibVoice()
{
	m_pChip = OPL2_Create();

	// ST3 starts every channel with an empty instrument
	m_aRegisters[0x01] = 0x20;

	for (int i = 0; i < NUM_CHANNELS; i++)
	{
		m_aRegisters[0x40 + OPL_OPERATOR_OFFSET[i]] = 63;
		m_aRegisters[0x43 + OPL_OPERATOR_OFFSET[i]] = 63;
	}
}

// ----------------------------------------------------------------
// Function:	~FModuleAdlibVoice
// Description:	N/A
// ----------------------------------------------------------------
FModuleAdlibVoice::~FModuleAdlibVoice()
{
	OPL2_Destroy(m_pChip);
}

// ----------------------------------------------------------------
// Function:	SetInstrument
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAdlibVoice::SetInstrument(int iChannel, const FModuleAdlibInstrument* pInstrument)
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	LChannel& rChannel = m_aChannels[iChannel];
	rChannel.m_pInstrument = pInstrument;

	// Modulator and carrier registers followed by the feedback and connection
	const uint8* pRegisters = pInstrument->m_aRegisters;
	const int Offset = OPL_OPERATOR_OFFSET[iChannel];
	for (int Register = 0x20; Register <= 0x80; Register += 0x20)
	{
		Write(Register + Offset, *pRegisters++);
		Write(Register + Offset + 3, *pRegisters++);
	}

	Write(0xE0 + Offset, *pRegisters++);
	Write(0xE3 + Offset, *pRegisters++);
	Write(0xC0 + iChannel, *pRegisters);

	WriteVolume(iChannel);
}

// ----------------------------------------------------------------
// Function:	SetVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAdlibVoice::SetVolume(int iChannel, int Volume)
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	m_aChannels[iChannel].m_Volume = Volume;
	WriteVolume(iChannel);
}

// ----------------------------------------------------------------
// Function:	SetMute
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAdlibVoice::SetMute(int iChannel, bool bMute)
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	if (bMute)
		m_MuteMask |= uint16(1 << iChannel);
	else
		m_MuteMask &= uint16(~(1 << iChannel));
}

// ----------------------------------------------------------------
// Function:	SetFrequency
// Description:	Sets the block and frequency number with ST3 arithmetic
// ----------------------------------------------------------------
void FModuleAdlibVoice::SetFrequency(int iChannel, int Frequency)
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	uint32 Hz = uint32(Frequency) << 1;
	int Block = 0;
	while (Hz >= 3125)
	{
		Block++;
		Hz >>= 1;
	}

	const int FrequencyNumber = int((Hz << 10) / 3125);
	const uint8 KeyOnBit = m_aRegisters[0xB0 + iChannel] & 0x20;

	Write(0xA0 + iChannel, uint8(FrequencyNumber));
	Write(0xB0 + iChannel, uint8(Block << 2 | FrequencyNumber >> 8 | KeyOnBit));
}

// ----------------------------------------------------------------
// Function:	KeyOn
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAdlibVoice::KeyOn(int iChannel, bool bRetrig)
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	const uint8 Value = m_aRegisters[0xB0 + iChannel];

	if (bRetrig)
		Write(0xB0 + iChannel, uint8(Value & ~0x20));

	Write(0xB0 + iChannel, uint8(Value | 0x20));
}

// ----------------------------------------------------------------
// Function:	KeyOff
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAdlibVoice::KeyOff(int iChannel)
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	Write(0xB0 + iChannel, uint8(m_aRegisters[0xB0 + iChannel] & ~0x20));
}

// ----------------------------------------------------------------
// Function:	SetSeek
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAdlibVoice::SetSeek(bool bSeek)
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	m_bSeek = bSeek;

	if (!bSeek)
	{
		for (int i = 0; i < NUM_CHANNELS; i++)
			m_aRegisters[0xB0 + i] = uint8(m_aRegisters[0xB0 + i] & ~0x20);

		m_Writes.Clear();
		for (int i = 0; i < NUM_REGISTERS; i++)
			m_Writes.PushBack(uint16(i << 8 | m_aRegisters[i]));
	}
}

// ----------------------------------------------------------------
// Function:	Reset
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAdlibVoice::Reset(const FAudioMixInfo&)
{
}

// ----------------------------------------------------------------
// Function:	Mix
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAdlibVoice::Mix(const FAudioMixInfo& MixInfo, float32 OuterVolume)
{
	F_ASSERT(MixInfo.m_nChannels == 2);

	// Chip starts over with all registers on a new sample rate
	const bool bInit = MixInfo.m_SampleRate != m_ChipSampleRate;

	m_Mutex.Lock();

	if (bInit)
	{
		m_Writes.Clear();
		for (int i = 0; i < NUM_REGISTERS; i++)
			m_Writes.PushBack(uint16(i << 8 | m_aRegisters[i]));
	}

	FSwap(m_Writes, m_MixWrites);

	const uint16 MuteMask = m_MuteMask;

	m_Mutex.Unlock();

	if (bInit)
	{
		OPL2_Init(m_pChip, int32(MixInfo.m_SampleRate));
		m_ChipSampleRate = MixInfo.m_SampleRate;
	}

	for (const uint16 RegisterWrite : m_MixWrites)
		OPL2_WritePort(m_pChip, uint16(RegisterWrite >> 8), uint8(RegisterWrite));

	m_MixWrites.Clear();

	OPL2_SetChannelMuteMask(m_pChip, MuteMask);

	// OPL2 is mono and plays on both channels
	float32 aOutput[OPL_BUFFER_FRAMES];
	float32* pBuffer = MixInfo.m_pBuffer;

	for (uint32 nFramesLeft = MixInfo.m_nFrames; nFramesLeft > 0;)
	{
		const uint32 nFrames = FMin(nFramesLeft, OPL_BUFFER_FRAMES);

		FMemory::Zero(aOutput);
		OPL2_RenderSamples(m_pChip, aOutput, int32(nFrames));

		for (uint32 i = 0; i < nFrames; i++)
		{
			const float32 Sample = aOutput[i] * OuterVolume;
			pBuffer[0] += Sample;
			pBuffer[1] += Sample;
			pBuffer += 2;
		}

		nFramesLeft -= nFrames;
	}

	for (int i = 0; i < NUM_CHANNELS; i++)
		m_aRMS[i] = OPL2_GetChannelRMS(m_pChip, i);
}

// ----------------------------------------------------------------
// Function:	Write
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAdlibVoice::Write(int Register, uint8 Value)
{
	if (m_aRegisters[Register] == Value)
		return;

	m_aRegisters[Register] = Value;

	if (!m_bSeek)
		m_Writes.PushBack(uint16(Register << 8 | Value));
}

// ----------------------------------------------------------------
// Function:	WriteVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAdlibVoice::WriteVolume(int iChannel)
{
	const LChannel& rChannel = m_aChannels[iChannel];
	if (rChannel.m_pInstrument == nullptr)
		return;

	const int Volume = rChannel.m_Volume;
	const auto ScaleLevel = [Volume](uint8 Level)
	{
		int Output = 63 - (Level & 63);
		if (Volume < 63)
			Output = Output * (Volume != 0 ? Volume + 1 : 0) >> 6;

		return uint8((63 - Output) | (Level & 0xC0));
	};

	const uint8* pRegisters = rChannel.m_pInstrument->m_aRegisters;
	const int Offset = OPL_OPERATOR_OFFSET[iChannel];

	// ST3 scales the modulator only in additive mode
	if (pRegisters[10] & 1)
		Write(0x40 + Offset, ScaleLevel(pRegisters[2]));

	Write(0x43 + Offset, ScaleLevel(pRegisters[3]));
}
