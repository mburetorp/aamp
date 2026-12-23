// ----------------------------------------------------------------
// File: mod_virtualchannel.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include "mod_virtualchannel.h"

// ----------------------------------------------------------------
// Function:	Initialize
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::Initialize(const FModuleSong* pSong, int iVirtualChannel, int iChannel)
{
	F_ASSERT(iVirtualChannel >= 0 && iVirtualChannel < F_MOD_MAX_VIRTUAL_CHANNELS);

	m_pSong = pSong;
	m_iVirtualChannel = uint16(iVirtualChannel);

	SetChannel(iChannel);
}

// ----------------------------------------------------------------
// Function:	SetChannel
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::SetChannel(int iChannel)
{
	F_ASSERT(iChannel >= 0 && iChannel < F_MOD_MAX_CHANNELS);

	m_iChannel = uint8(iChannel);
}

// ----------------------------------------------------------------
// Function:	RetrigVoice
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::RetrigVoice()
{
	// New note starts on the sustain loop again
	m_MixerChanges |= F_MOD_MIXERCHANGE_RETRIG;
	m_MixerChanges &= ~(F_MOD_MIXERCHANGE_STOP | F_MOD_MIXERCHANGE_RESUME | F_MOD_MIXERCHANGE_RELEASE_SUSTAIN_LOOP | F_MOD_MIXERCHANGE_DIRECTION | F_MOD_MIXERCHANGE_POSITION | F_MOD_MIXERCHANGE_SWAP_SAMPLE);
	m_bPlaying = true;
	m_bBackwards = false;
}

// ----------------------------------------------------------------
// Function:	StopVoice
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::StopVoice()
{
	if (m_bPlaying)
	{
		m_MixerChanges |= F_MOD_MIXERCHANGE_STOP;
		m_bPlaying = false;
	}

	m_MixerChanges &= ~(F_MOD_MIXERCHANGE_RETRIG | F_MOD_MIXERCHANGE_RESUME | F_MOD_MIXERCHANGE_SWAP_SAMPLE);
}

// ----------------------------------------------------------------
// Function:	ResumeVoice
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::ResumeVoice()
{
	if (!m_bPlaying)
	{
		m_MixerChanges |= F_MOD_MIXERCHANGE_RESUME;
		m_MixerChanges &= ~(F_MOD_MIXERCHANGE_STOP | F_MOD_MIXERCHANGE_RETRIG);
		m_bPlaying = true;
	}
}

// ----------------------------------------------------------------
// Function:	QueueSampleSwap
// Description:	Stopped channel plays again when the loop starts
// ----------------------------------------------------------------
void FModuleVirtualChannel::QueueSampleSwap()
{
	if (m_pSample != nullptr && m_pSample->m_Waveform.GetLoopMode() != FModuleWaveform::LLoopMode::NONE)
		m_bPlaying = true;

	m_MixerChanges |= F_MOD_MIXERCHANGE_SWAP_SAMPLE;
}

// ----------------------------------------------------------------
// Function:	SetBackwards
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::SetBackwards(bool bBackwards)
{
	if (m_bBackwards != bBackwards)
	{
		m_bBackwards = bBackwards;
		m_MixerChanges |= F_MOD_MIXERCHANGE_DIRECTION;
	}
}

// ----------------------------------------------------------------
// Function:	SetPosition
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::SetPosition(int Position)
{
	F_ASSERT(Position >= 0);

	m_Position = Position;
	m_MixerChanges |= F_MOD_MIXERCHANGE_POSITION;
}

// ----------------------------------------------------------------
// Function:	ApplyMixerChanges
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::ApplyMixerChanges(FModuleFrame& rFrame)
{
	// Period
	if (m_MixerChanges & F_MOD_MIXERCHANGE_PERIOD && HasFinalPeriod())
		rFrame.m_Events.PushBack(FModuleEvent(FModuleEvent::RATE, m_iChannel, m_iVirtualChannel, ComputeFinalFrequency(), 0));

	// Volume or panning
	if (m_MixerChanges & (F_MOD_MIXERCHANGE_VOLUME | F_MOD_MIXERCHANGE_PANNING))
	{
		if (!m_bMuted)
		{
			int VolumeL; // 0 - 8192
			int VolumeR; // 0 - 8192
			ComputeFinalVolume(VolumeL, VolumeR);

			rFrame.m_Events.PushBack(FModuleEvent(FModuleEvent::VOLUME, m_iChannel, m_iVirtualChannel, VolumeL, VolumeR));
		}
		else
		{
			rFrame.m_Events.PushBack(FModuleEvent(FModuleEvent::VOLUME, m_iChannel, m_iVirtualChannel, 0, 0));
		}
	}

	// Resonant filter
	if (m_MixerChanges & F_MOD_MIXERCHANGE_RESONANT_FILTER)
		rFrame.m_Events.PushBack(FModuleEvent(FModuleEvent::RESONANT_FILTER, m_iChannel, m_iVirtualChannel, m_FilterCutoff, m_FilterResonance));

	// Retrig
	if (m_MixerChanges & F_MOD_MIXERCHANGE_RETRIG && m_pInstrument != nullptr)
	{
		F_ASSERT(!(m_MixerChanges & F_MOD_MIXERCHANGE_STOP));

		rFrame.m_Events.PushBack(FModuleEvent(FModuleEvent::SAMPLE, m_iChannel, m_iVirtualChannel, m_iActiveInstrument, m_iActiveSample));
		rFrame.m_Events.PushBack(FModuleEvent(FModuleEvent::START, m_iChannel, m_iVirtualChannel, m_TrigPosition, m_bTrigDeferLoop ? 1 : 0));

		m_TrigPosition = 0;
		m_bTrigDeferLoop = false;
	}

	// Instrument or sample change of a playing voice
	else if (m_MixerChanges & F_MOD_MIXERCHANGE_SAMPLE && m_pInstrument != nullptr)
	{
		rFrame.m_Events.PushBack(FModuleEvent(FModuleEvent::SAMPLE, m_iChannel, m_iVirtualChannel, m_iActiveInstrument, m_iActiveSample));
	}

	// Queued sample swap
	else if (m_MixerChanges & F_MOD_MIXERCHANGE_SWAP_SAMPLE)
	{
		rFrame.m_Events.PushBack(FModuleEvent(FModuleEvent::SWAP_SAMPLE, m_iChannel, m_iVirtualChannel, m_iActiveInstrument, m_iActiveSample));
	}

	// Position and direction, after a retrig so that they apply to the new note
	if (m_MixerChanges & F_MOD_MIXERCHANGE_POSITION)
		rFrame.m_Events.PushBack(FModuleEvent(FModuleEvent::POSITION, m_iChannel, m_iVirtualChannel, m_Position, 0));
	if (m_MixerChanges & F_MOD_MIXERCHANGE_DIRECTION)
		rFrame.m_Events.PushBack(FModuleEvent(FModuleEvent::DIRECTION, m_iChannel, m_iVirtualChannel, m_bBackwards ? 1 : 0, 0));

	// Release sustain loop, after a retrig so that it applies to the new note
	if (m_MixerChanges & F_MOD_MIXERCHANGE_RELEASE_SUSTAIN_LOOP)
		rFrame.m_Events.PushBack(FModuleEvent(FModuleEvent::RELEASE_SUSTAIN_LOOP, m_iChannel, m_iVirtualChannel, 0, 0));

	// Stop
	if (m_MixerChanges & F_MOD_MIXERCHANGE_STOP)
	{
		F_ASSERT(!(m_MixerChanges & F_MOD_MIXERCHANGE_RETRIG));
		rFrame.m_Events.PushBack(FModuleEvent(FModuleEvent::STOP, m_iChannel, m_iVirtualChannel, 0, 0));
	}

	// Resume
	if (m_MixerChanges & F_MOD_MIXERCHANGE_RESUME)
	{
		F_ASSERT(!(m_MixerChanges & F_MOD_MIXERCHANGE_STOP));
		rFrame.m_Events.PushBack(FModuleEvent(FModuleEvent::RESUME, m_iChannel, m_iVirtualChannel, 0, 0));
	}

	m_MixerChanges = 0;
}

// ----------------------------------------------------------------
// Function:	SetMuted
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::SetMuted(bool bMuted)
{
	if (bMuted != m_bMuted)
	{
		m_bMuted = bMuted;
		m_MixerChanges |= F_MOD_MIXERCHANGE_VOLUME;
	}
}

// ----------------------------------------------------------------
// Function:	SetVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::SetVolume(int Volume)
{
	Volume = FClamp(Volume, 0, int(m_VolumeMax));

	if (m_Volume != Volume || m_bMuted)
	{
		m_bMuted = false;
		m_Volume = Volume;
		m_MixerChanges |= F_MOD_MIXERCHANGE_VOLUME;
	}
}

// ----------------------------------------------------------------
// Function:	SetVolumeAdd
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::SetVolumeAdd(int Add)
{
	if (m_VolumeAdd != Add)
	{
		m_VolumeAdd = Add;
		m_MixerChanges |= F_MOD_MIXERCHANGE_VOLUME;
	}
}

// ----------------------------------------------------------------
// Function:	SetPanning
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::SetPanning(int Panning)
{
	Panning = FClamp(Panning, 0, 255);

	if (m_Panning != Panning)
	{
		m_Panning = uint8(Panning);
		m_MixerChanges |= F_MOD_MIXERCHANGE_PANNING;
	}
}

// ----------------------------------------------------------------
// Function:	SetPeriod
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::SetPeriod(int Period)
{
	F_ASSERT(Period >= 0);

	if (m_Period != Period)
	{
		m_Period = Period;
		m_MixerChanges |= F_MOD_MIXERCHANGE_PERIOD;
	}
}

// ----------------------------------------------------------------
// Function:	SetPeriodAdd
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::SetPeriodAdd(int Add)
{
	if (m_PeriodAdd != Add)
	{
		m_PeriodAdd = Add;
		m_MixerChanges |= F_MOD_MIXERCHANGE_PERIOD;
	}
}

// ----------------------------------------------------------------
// Function:	SetPeriodAdd2
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::SetPeriodAdd2(int Add)
{
	if (m_PeriodAdd2 != Add)
	{
		m_PeriodAdd2 = Add;
		m_MixerChanges |= F_MOD_MIXERCHANGE_PERIOD;
	}
}

// ----------------------------------------------------------------
// Function:	SetResonantFilter
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::SetResonantFilter(int Cutoff, int Resonance)
{
	F_ASSERT(Cutoff >= -1 && Cutoff <= 127 * 512);
	F_ASSERT(Resonance >= 0 && Resonance <= 127);

	if (m_FilterCutoff != Cutoff || m_FilterResonance != Resonance)
	{
		m_FilterCutoff = Cutoff;
		m_FilterResonance = uint8(Resonance);
		m_MixerChanges |= F_MOD_MIXERCHANGE_RESONANT_FILTER;
	}
}

// ----------------------------------------------------------------
// Function:	SetActiveInstrumentSample
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::SetActiveInstrumentSample(int iInstrument, int iSample)
{
	F_ASSERT(m_pSong->IsValidInstrument(iInstrument));
	F_ASSERT(m_pSong->GetInstrument(iInstrument).IsValidSampleIndex(iSample));

	m_iActiveInstrument = iInstrument;
	m_pInstrument = &m_pSong->GetInstrument(iInstrument);

	m_iActiveSample = iSample;
	m_pSample = &m_pInstrument->GetSample(iSample);
}

// ----------------------------------------------------------------
// Function:	SetActiveInstrumentSampleFromNote
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::SetActiveInstrumentSampleFromNote(int iInstrument, int Note)
{
	F_ASSERT(m_pSong->IsValidNote(iInstrument, Note));

	m_iActiveInstrument = iInstrument;
	m_pInstrument = &m_pSong->GetInstrument(iInstrument);

	m_iActiveSample = m_pInstrument->GetSampleIndexForNote(Note);
	m_pSample = &m_pInstrument->GetSample(m_iActiveSample);
}

// ----------------------------------------------------------------
// Function:	SwapActiveInstrumentSample
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::SwapActiveInstrumentSample(int iInstrument, int iSample)
{
	SetActiveInstrumentSample(iInstrument, iSample);
	m_MixerChanges |= F_MOD_MIXERCHANGE_SAMPLE;
}

// ----------------------------------------------------------------
// Function:	SwapActiveInstrument
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::SwapActiveInstrument(int iInstrument)
{
	F_ASSERT(iInstrument >= 0 && iInstrument < m_pSong->GetNumInstruments());

	m_iActiveInstrument = iInstrument;
	m_pInstrument = &m_pSong->GetInstrument(iInstrument);

	m_iActiveSample = -1;
	m_pSample = nullptr;

	m_MixerChanges |= F_MOD_MIXERCHANGE_SAMPLE;
}

// ----------------------------------------------------------------
// Function:	ClearActiveInstrumentSample
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::ClearActiveInstrumentSample()
{
	m_iActiveInstrument = -1;
	m_iActiveSample = -1;

	m_pInstrument = nullptr;
	m_pSample = nullptr;
}

// ----------------------------------------------------------------
// Function:	SetVolumeMax
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel::SetVolumeMax(int VolumeMax)
{
	F_ASSERT(VolumeMax >= 0 && VolumeMax <= 64);
	m_VolumeMax = uint8(VolumeMax);
}
