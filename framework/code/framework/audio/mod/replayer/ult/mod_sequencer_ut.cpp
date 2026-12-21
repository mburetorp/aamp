// ----------------------------------------------------------------
// File: mod_sequencer_ut.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/audio/mod/replayer/mod_replayer.h>
#include "mod_sequencer_ut.h"
#include "mod_channel_ut.h"

constexpr uint8 UT_DEFAULT_SPEED		= 6;
constexpr uint8 UT_DEFAULT_BPM			= 125;
constexpr uint8 UT_MIN_BPM				= 0x30;		// F below this sets the speed
constexpr uint32 UT_TIMER_DIVIDEND		= 7812;		// GUS timer counts 7812 / BPM + 1 steps of 320 us
constexpr uint32 UT_TIMER_TEMPO_256		= 2000000;	// 7812.5 * 256, the tempo in 1/256 BPM is this / steps

// ----------------------------------------------------------------
// Function:	FModuleSequencer_UT
// Description:	N/A
// ----------------------------------------------------------------
FModuleSequencer_UT::FModuleSequencer_UT(const FModuleSong* pSong, FModuleState* pState)
	: FModuleSequencer(pState)
	, m_pSong(static_cast<const FModuleSong_UT*>(pSong))
{
	F_ASSERT(pSong->IsTracker(FModuleTracker::ULTRA_TRACKER));
}

// ----------------------------------------------------------------
// Function:	CreateChannel
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel* FModuleSequencer_UT::CreateChannel()
{
	return new FModuleChannel_UT(this);
}

// ----------------------------------------------------------------
// Function:	CollectVirtualChannels
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_UT::CollectVirtualChannels(const FArray<FModuleChannel*>& Channels, FArray<FModuleVirtualChannel*>& rVirtualChannels)
{
	m_Channels.SetNum(Channels.GetNum());
	for (int i = 0; i < Channels.GetNum(); i++)
		m_Channels[i] = static_cast<FModuleChannel_UT*>(Channels[i]);

	FModuleSequencer::CollectVirtualChannels(Channels, rVirtualChannels);
}

// ----------------------------------------------------------------
// Function:	SetStartOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_UT::SetStartOrder(const int iOrder)
{
	m_Speed = UT_DEFAULT_SPEED;
	m_BreakRow = NO_BREAK;
	m_pState->SetSpeed(m_Speed);
	SetTimerTempo(UT_DEFAULT_BPM);

	return FModuleSequencer::SetStartOrder(iOrder);
}

// ----------------------------------------------------------------
// Function:	ResetRow
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_UT::ResetRow()
{
	if (m_BreakRow == NO_BREAK)
		return false;

	m_pState->SetRow(FModuleSong_UT::ROWS);

	return true;
}

// ----------------------------------------------------------------
// Function:	SetNextOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_UT::SetNextOrder()
{
	const int Row = m_BreakRow != NO_BREAK ? m_BreakRow : 0;
	m_BreakRow = NO_BREAK;

	return m_pState->SetNextOrder(Row);
}

// ----------------------------------------------------------------
// Function:	ProcessVirtualChannels
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_UT::ProcessVirtualChannels()
{
	for (FModuleChannel_UT* pChannel : m_Channels)
		pChannel->UpdateVoice();
}

// ----------------------------------------------------------------
// Function:	DoSetSpeed
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_UT::DoSetSpeed(const uint8 Param)
{
	if (Param < UT_MIN_BPM)
	{
		m_Speed = Param;
		m_pState->SetSpeed(m_Speed);
	}
	else
	{
		SetTimerTempo(Param);
	}
}

// ----------------------------------------------------------------
// Function:	DoPatternBreak
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_UT::DoPatternBreak(const uint8 Param)
{
	const int Row = (Param >> 4) * 10 + (Param & 0xF);
	m_BreakRow = uint8(Row < FModuleSong_UT::ROWS ? Row : 0);
}

// ----------------------------------------------------------------
// Function:	CheckSpeed
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_UT::CheckSpeed()
{
	if (m_Speed == 0)
	{
		m_Speed = UT_DEFAULT_SPEED;
		m_pState->SetSpeed(m_Speed);
		SetTimerTempo(UT_DEFAULT_BPM);
	}
}

// ----------------------------------------------------------------
// Function:	SetTimerTempo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_UT::SetTimerTempo(const uint8 Bpm)
{
	// Use 8 fractional bits to match timer
	const uint32 Tempo256 = UT_TIMER_TEMPO_256 / (UT_TIMER_DIVIDEND / Bpm + 1);
	m_pState->SetTempo(int(Tempo256 >> 8), int(Tempo256 & 0xFF));
}
