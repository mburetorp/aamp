// ----------------------------------------------------------------
// File: mod_sequencer_xt.cpp
//
// Emulates X-Tracker 1.03 on GUS
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/audio/mod/replayer/mod_replayer.h>
#include "mod_sequencer_xt.h"
#include "mod_channel_xt.h"

constexpr int XT_DEFAULT_TICK_FRAME_SPEED	= 33;
constexpr int XT_MIN_TIMER_SPEED			= 4;
constexpr int XT_MIN_VOICES					= 14;
constexpr int XT_MAX_SPEED					= 255;
constexpr uint32 XT_TIMER_DIVIDEND			= 50000;	// GUS timer counts 50000 / ((speed << shift) + speed) steps of 80 us
constexpr uint32 XT_TIMER_TEMPO_256			= 8000000;	// Tempo in 1/256 BPM is this / steps

// Shifts of the ticks of a row by tick frame speed / 8
constexpr uint8 XT_SHIFTS[33] = {
	6, 5, 4, 4, 3, 3, 3, 3, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

// ----------------------------------------------------------------
// Function:	FModuleSequencer_XT
// Description:	N/A
// ----------------------------------------------------------------
FModuleSequencer_XT::FModuleSequencer_XT(const FModuleSong* pSong, FModuleState* pState)
	: FModuleSequencer(pState)
	, m_pSong(static_cast<const FModuleSong_XT*>(pSong))
	, m_nVoices(FClamp(pSong->GetNumChannels(), XT_MIN_VOICES, MAX_TRACKS))
{
	F_ASSERT(pSong->IsTracker(FModuleTracker::X_TRACKER));
}

// ----------------------------------------------------------------
// Function:	CreateChannel
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel* FModuleSequencer_XT::CreateChannel()
{
	return new FModuleChannel_XT(this);
}

// ----------------------------------------------------------------
// Function:	CollectVirtualChannels
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_XT::CollectVirtualChannels(const FArray<FModuleChannel*>& Channels, FArray<FModuleVirtualChannel*>& rVirtualChannels)
{
	m_Channels.SetNum(Channels.GetNum());
	for (int i = 0; i < Channels.GetNum(); i++)
		m_Channels[i] = static_cast<FModuleChannel_XT*>(Channels[i]);

	FModuleSequencer::CollectVirtualChannels(Channels, rVirtualChannels);
}

// ----------------------------------------------------------------
// Function:	SetStartOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_XT::SetStartOrder(const int iOrder)
{
	m_Beat = 0;
	SetTickFrameSpeed(XT_DEFAULT_TICK_FRAME_SPEED);

	return FModuleSequencer::SetStartOrder(iOrder);
}

// ----------------------------------------------------------------
// Function:	ResetPattern
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_XT::ResetPattern()
{
	m_Beat = m_pSong->GetBeat(m_pState->GetPattern());
	SetBpm(m_Bpm);
}

// ----------------------------------------------------------------
// Function:	ProcessRow
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_XT::ProcessRow()
{
	const uint8* pGlobal = m_pSong->GetGlobalCell(m_pState->GetPattern(), m_pState->GetRow());
	const int Data = pGlobal[FModuleSong_XT::GLOBAL_DATA];

	switch (pGlobal[FModuleSong_XT::GLOBAL_EFFECT] & 7)
	{
		case GLOBAL_TICK_FRAME_SPEED:
			SetTickFrameSpeed(Data + 1);
			break;
		case GLOBAL_BPM:
			SetBpm(Data);
			break;
		case GLOBAL_BEAT:
			m_Beat = uint8(Data);
			SetBpm(m_Bpm);
			break;
		case GLOBAL_ROW_DELAY:
			m_pState->AddExtraTicks((Data << m_Shift) >> 4);
			break;
		case GLOBAL_SPEED_UP:
			if (m_Bpm != 0)
				SetBpm(FMin(m_Bpm + Data, XT_MAX_SPEED));
			else
				SetTickFrameSpeed(FMin(m_TickFrameSpeed + Data, XT_MAX_SPEED));
			break;
		case GLOBAL_SPEED_DOWN:
			if (m_Bpm != 0)
				SetBpm(FMax(m_Bpm - Data, 1));
			else
				SetTickFrameSpeed(FMax(m_TickFrameSpeed - Data, 1));
			break;
		default:
			break;
	}
}

// ----------------------------------------------------------------
// Function:	SetNextOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_XT::SetNextOrder()
{
	if (m_pState->GetOrder() == m_pSong->GetLoopEnd())
		return m_pState->WrapToOrder(m_pSong->GetRestartPosition(), 0);

	return m_pState->SetNextOrder(0);
}

// ----------------------------------------------------------------
// Function:	ProcessVirtualChannels
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_XT::ProcessVirtualChannels()
{
	for (FModuleChannel_XT* pChannel : m_Channels)
		pChannel->UpdateVoice();

	// Fades end long before the next tick
	for (int i = 0; i < m_nVoices; i++)
	{
		if (m_aVoiceStates[i] == VOICE_FADING)
			m_aVoiceStates[i] = VOICE_FREE;
	}
}

// ----------------------------------------------------------------
// Function:	AllocateVoice
// Description:	N/A
// ----------------------------------------------------------------
int FModuleSequencer_XT::AllocateVoice()
{
	int iVoice = -1;
	for (int i = 0; i < m_nVoices && iVoice < 0; i++)
	{
		if (m_aVoiceStates[i] == VOICE_FREE)
			iVoice = i;
	}
	for (int i = 0; i < m_nVoices && iVoice < 0; i++)
	{
		if (m_aVoiceStates[i] != VOICE_ACTIVE)
			iVoice = i;
	}

	if (iVoice >= 0)
		m_aVoiceStates[iVoice] = VOICE_ACTIVE;

	return iVoice;
}

// ----------------------------------------------------------------
// Function:	SetVoicePan
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_XT::SetVoicePan(int iVoice, const uint8 Pan)
{
	if (iVoice < 0)
	{
		iVoice = MAX_TRACKS - 1;
		for (FModuleChannel_XT* pChannel : m_Channels)
		{
			if (pChannel->GetGusVoice() == iVoice)
				pChannel->FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
		}
	}

	m_aVoicePans[iVoice] = Pan;
}

// ----------------------------------------------------------------
// Function:	GetNumTracks
// Description:	N/A
// ----------------------------------------------------------------
int FModuleSequencer_XT::GetNumTracks() const
{
	return m_pSong->GetNumTracks(m_pState->GetPattern());
}

// ----------------------------------------------------------------
// Function:	SetTickFrameSpeed
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_XT::SetTickFrameSpeed(const int Speed)
{
	m_TickFrameSpeed = Speed;
	m_Bpm = 0;
	SetTimer(Speed);
}

// ----------------------------------------------------------------
// Function:	SetBpm
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_XT::SetBpm(const int Bpm)
{
	const int TicksPerBeat = m_Beat >> 4;
	if (Bpm == 0 || TicksPerBeat == 0)
	{
		m_Bpm = 0;
		return;
	}

	m_Bpm = Bpm;
	m_TickFrameSpeed = FMin((Bpm & 0xFF) * TicksPerBeat / 15, XT_MAX_SPEED);
	SetTimer(m_TickFrameSpeed);
}

// ----------------------------------------------------------------
// Function:	SetTimer
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_XT::SetTimer(const int Speed)
{
	const int TimerSpeed = FMax(Speed, XT_MIN_TIMER_SPEED);
	m_Shift = XT_SHIFTS[TimerSpeed >> 3];
	m_pState->SetSpeed((1 << m_Shift) + 1);

	const uint32 Steps = ((XT_TIMER_DIVIDEND / uint32(TimerSpeed + (TimerSpeed << m_Shift))) & 0xFF) + 1;
	const uint32 Tempo256 = XT_TIMER_TEMPO_256 / Steps; // Use 8 fractional bits to match the tick timer
	m_pState->SetTempo(int(Tempo256 >> 8), int(Tempo256 & 0xFF));
}
