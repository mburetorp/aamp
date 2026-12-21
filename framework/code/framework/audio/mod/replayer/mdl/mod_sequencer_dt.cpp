// ----------------------------------------------------------------
// File: mod_sequencer_dt.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/audio/mod/replayer/mod_replayer.h>
#include "mod_sequencer_dt.h"
#include "mod_channel_dt.h"

constexpr uint64 DT_PIT_FREQUENCY		= 1193182;	// Timer runs at 1193182 / 2385 Hz
constexpr uint64 DT_PIT_DIVISOR			= 2385;
constexpr uint64 DT_TIMER_STEP_DIVISOR	= 1250;		// Timer adds BPM * 2^32 / 1250 and ticks when it carries
constexpr uint8 DT_MIN_BPM				= 3;		// BPM below this stops the song

// ----------------------------------------------------------------
// Function:	FModuleSequencer_DT
// Description:	N/A
// ----------------------------------------------------------------
FModuleSequencer_DT::FModuleSequencer_DT(const FModuleSong* pSong, FModuleState* pState)
	: FModuleSequencer(pState)
	, m_pSong(static_cast<const FModuleSong_DT*>(pSong))
{
	F_ASSERT(pSong->IsTracker(FModuleTracker::DIGITRAKKER));
}

// ----------------------------------------------------------------
// Function:	CreateChannel
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel* FModuleSequencer_DT::CreateChannel()
{
	return new FModuleChannel_DT(this);
}

// ----------------------------------------------------------------
// Function:	CollectVirtualChannels
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_DT::CollectVirtualChannels(const FArray<FModuleChannel*>& Channels, FArray<FModuleVirtualChannel*>& rVirtualChannels)
{
	m_Channels.SetNum(Channels.GetNum());
	for (int i = 0; i < Channels.GetNum(); i++)
		m_Channels[i] = static_cast<FModuleChannel_DT*>(Channels[i]);

	FModuleSequencer::CollectVirtualChannels(Channels, rVirtualChannels);
}

// ----------------------------------------------------------------
// Function:	SetStartOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_DT::SetStartOrder(const int iOrder)
{
	const FModuleSong_DT* pSong = GetSong();

	m_RowVariable = 0;
	m_BreakRow = 0;
	m_Speed = uint8(pSong->GetInitialSpeed());
	m_MainVolume = pSong->GetMainVolume();
	m_VibratoWave = 0;
	m_TremoloWave = 0;
	for (int i = 0; i < FModuleSong_DT::MAX_CHANNELS; i++)
		m_aPans[i] = pSong->GetPan(i);
	m_bRowRead = false;
	m_bRowAdvance = true;
	m_bJump = false;
	m_bStopped = false;
	m_bRepeatingRow = false;

	DoSetTempo(uint8(pSong->GetInitialTempo()));

	const bool bPlaying = FModuleSequencer::SetStartOrder(iOrder);
	m_iDigitrakkerOrder = m_pState->GetOrder();

	return bPlaying;
}

// ----------------------------------------------------------------
// Function:	ResetRow
// Description:	Advance playback to the next row or order
// ----------------------------------------------------------------
bool FModuleSequencer_DT::ResetRow()
{
	m_bRepeatingRow = false;

	if (!m_bRowRead)
	{
		m_bRowRead = true;
		return false;
	}

	const bool bAdvance = m_bRowAdvance;
	m_bRowAdvance = true;

	if (!bAdvance)
	{
		m_RowVariable = 0;
		m_pState->SetRow(0);
	}
	else if (m_RowVariable < GetSong()->GetLastRow(m_pState->GetPattern()))
	{
		m_RowVariable++;
		m_pState->SetRow(m_RowVariable);
	}
	else
	{
		// End of the pattern makes the replayer call SetNextOrder
		m_pState->SetRow(GetSong()->GetPattern(m_pState->GetPattern()).GetNumRows());
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	StepPatternDelay
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_DT::StepPatternDelay()
{
	m_bRepeatingRow = FModuleSequencer::StepPatternDelay();

	return m_bRepeatingRow;
}

// ----------------------------------------------------------------
// Function:	SetNextOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_DT::SetNextOrder()
{
	const FModuleSong_DT* pSong = GetSong();

	const int iNextOrder = m_iDigitrakkerOrder + 1;
	const bool bWrap = iNextOrder >= pSong->GetNumOrders();
	const int iOrder = bWrap ? pSong->GetRestartPosition() : iNextOrder;
	const int Row = FMin(int(m_BreakRow), pSong->GetLastRow(pSong->GetOrder(iOrder)));
	m_BreakRow = 0;

	// End of the order list ends the song unless a jump went past it
	const bool bPlaying = bWrap && !m_bJump ? m_pState->SetNextOrder(Row) : m_pState->SetOrder(iOrder, Row);
	m_bJump = false;
	m_iDigitrakkerOrder = m_pState->GetOrder();
	m_RowVariable = m_pState->GetRow();

	return bPlaying;
}

// ----------------------------------------------------------------
// Function:	ProcessVirtualChannels
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_DT::ProcessVirtualChannels()
{
	for (FModuleChannel_DT* pChannel : m_Channels)
	{
		pChannel->UpdateChannel();
		pChannel->UpdateVoice();
	}
}

// ----------------------------------------------------------------
// Function:	DoSetSpeed
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_DT::DoSetSpeed(const uint8 Speed)
{
	m_Speed = Speed;
	ApplySpeed();
}

// ----------------------------------------------------------------
// Function:	DoSetTempo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_DT::DoSetTempo(const uint8 Tempo)
{
	m_bStopped = Tempo < DT_MIN_BPM;

	if (m_bStopped)
		m_pState->SetTempo(Tempo);
	else
		SetTimerTempo(Tempo);

	ApplySpeed();
}

// ----------------------------------------------------------------
// Function:	DoPositionJump
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_DT::DoPositionJump(const uint8 iOrder)
{
	const int nOrders = GetSong()->GetNumOrders();

	m_RowVariable = GetSong()->GetLastRow(m_pState->GetPattern());
	if (iOrder < nOrders)
	{
		// B00 wraps to the restart order
		m_iDigitrakkerOrder = (iOrder != 0 ? iOrder : nOrders) - 1;
		m_bJump = true;
	}
}

// ----------------------------------------------------------------
// Function:	DoPatternBreak
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_DT::DoPatternBreak(const uint8 Param)
{
	m_RowVariable = GetSong()->GetLastRow(m_pState->GetPattern());
	m_BreakRow = uint8((Param >> 4) * 10 + (Param & 0xF));
}

// ----------------------------------------------------------------
// Function:	DoPatternLoop
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_DT::DoPatternLoop(const uint16 LoopRow)
{
	// Loop row FFFFh wraps to row 0
	m_RowVariable = LoopRow & 0xFF;
	m_bRowAdvance = (LoopRow >> 8) != 0xFF;
}

// ----------------------------------------------------------------
// Function:	ApplySpeed
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_DT::ApplySpeed()
{
	// Speed 0 gives 256 ticks
	m_pState->SetSpeed(m_bStopped ? 0 : m_Speed != 0 ? m_Speed : 256);
}

// ----------------------------------------------------------------
// Function:	SetTimerTempo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_DT::SetTimerTempo(const uint8 Tempo)
{
	const uint64 Step = (uint64(Tempo) << 32) / DT_TIMER_STEP_DIVISOR;
	const uint64 Tempo256 = 640 * DT_PIT_FREQUENCY * Step / (DT_PIT_DIVISOR << 32); // Use 8 fractional bits to match the average timer rate
	m_pState->SetTempo(int(Tempo256 >> 8), int(Tempo256 & 0xFF));
}
