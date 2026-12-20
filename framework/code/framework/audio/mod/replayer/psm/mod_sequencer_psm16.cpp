// ----------------------------------------------------------------
// File: mod_sequencer_psm16.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/audio/mod/replayer/mod_replayer.h>
#include "mod_sequencer_psm16.h"
#include "mod_channel_psm16.h"

// ----------------------------------------------------------------
// Function:	FModuleSequencer_PSM16
// Description:	N/A
// ----------------------------------------------------------------
FModuleSequencer_PSM16::FModuleSequencer_PSM16(const FModuleSong* pSong, FModuleState* pState)
	: FModuleSequencer(pState)
	, m_pSong(static_cast<const FModuleSong_PSM16*>(pSong))
{
	F_ASSERT(pSong->IsTracker(FModuleTracker::MASI_OLD));
}

// ----------------------------------------------------------------
// Function:	CreateChannel
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel* FModuleSequencer_PSM16::CreateChannel()
{
	return new FModuleChannel_PSM16(this);
}

// ----------------------------------------------------------------
// Function:	CollectVirtualChannels
// Description:	Channels past the play channels have no pan
// ----------------------------------------------------------------
void FModuleSequencer_PSM16::CollectVirtualChannels(const FArray<FModuleChannel*>& Channels, FArray<FModuleVirtualChannel*>& rVirtualChannels)
{
	FModuleSequencer::CollectVirtualChannels(Channels, rVirtualChannels);

	const FModuleSong_PSM16* pSong = GetSong();

	for (int i = 0; i < FMin(Channels.GetNum(), pSong->GetNumPlayChannels()); i++)
		static_cast<FModuleChannel_PSM16*>(Channels[i])->SetStartPanning(uint8(pSong->GetChannelPanning(i)));
}

// ----------------------------------------------------------------
// Function:	SetStartOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_PSM16::SetStartOrder(int iOrder)
{
	m_iOrder = uint16(iOrder);

	if (!EnterOrder())
		return false;

	m_bFirstRow = true;

	return true;
}

// ----------------------------------------------------------------
// Function:	ResetRow
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_PSM16::ResetRow()
{
	m_bFirstRow = false;

	return false;
}

// ----------------------------------------------------------------
// Function:	StepPatternDelay
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_PSM16::StepPatternDelay()
{
	if (FExchange(m_bFirstRow, false))
		return false;

	m_CurLine++;

	// Pattern delay of n plays the row n - 1 more times with only the effects
	if (m_PatternDelaySet != 0)
	{
		m_PatternDelay = m_PatternDelaySet;
		m_PatternDelaySet = 0;
	}

	if (m_PatternDelay != 0 && --m_PatternDelay != 0)
		m_CurLine--;

	const uint8 BreakFlag = FExchange(m_BreakFlag, uint8(BREAK_NONE));

	if (BreakFlag == BREAK_LOOP)
	{
		m_CurLine = m_LoopLine;
	}
	else if (BreakFlag == BREAK_NEXT_ORDER)
	{
		m_iOrder++;
		if (!EnterOrder())
			return false;
	}
	else if (BreakFlag != BREAK_NONE)
	{
		if (!EnterOrder())
			return false;
	}
	else if (m_CurLine >= m_NumLines)
	{
		m_BreakRow = 0;
		m_iOrder++;
		if (!EnterOrder())
			return false;
	}

	if (m_PatternDelay != 0)
		return true;

	m_pState->SetRow(m_CurLine);

	return false;
}

// ----------------------------------------------------------------
// Function:	SetNextOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_PSM16::SetNextOrder()
{
	return m_bEnded == false;
}

// ----------------------------------------------------------------
// Function:	GetPatternLoopState
// Description:	N/A
// ----------------------------------------------------------------
uint32 FModuleSequencer_PSM16::GetPatternLoopState() const
{
	return m_LoopCount != 0 ? uint32(m_LoopLine) << 8 | m_LoopCount : 0;
}

// ----------------------------------------------------------------
// Function:	DoSetSpeed
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PSM16::DoSetSpeed(int Speed)
{
	if (Speed != 0)
		m_pState->SetSpeed(Speed);
}

// ----------------------------------------------------------------
// Function:	DoSetTempo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PSM16::DoSetTempo(int Tempo)
{
	m_pState->SetTempo(Tempo);
}

// ----------------------------------------------------------------
// Function:	DoPatternJump
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PSM16::DoPatternJump(int iOrder)
{
	m_iOrder = uint16(iOrder - 1); // Order 0 wraps to FFFFh and back
	m_bOrderWrapped = false;
	m_BreakRow = 0;
	m_BreakFlag = BREAK_NEXT_ORDER;
}

// ----------------------------------------------------------------
// Function:	DoPatternBreak
// Description:	Break row is kept until the end of a pattern clears it
// ----------------------------------------------------------------
void FModuleSequencer_PSM16::DoPatternBreak(int Row)
{
	m_BreakRow = uint16(Row);
	m_BreakFlag = BREAK_NEXT_ORDER;
}

// ----------------------------------------------------------------
// Function:	DoPatternLoop
// Description:	Loop row and count are global and kept from pattern to pattern
// ----------------------------------------------------------------
void FModuleSequencer_PSM16::DoPatternLoop(int Count)
{
	if (Count == 0)
	{
		m_LoopLine = m_CurLine;
		return;
	}

	if (m_LoopCount == 0)
		m_LoopCount = uint8(Count);
	else if (--m_LoopCount == 0)
		return;

	// Row is logged as the loop row until the jump reads it
	m_CurLine = m_LoopLine;
	m_BreakFlag = BREAK_LOOP;
	m_pState->SetRow(m_CurLine);
}

// ----------------------------------------------------------------
// Function:	DoPatternDelay
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PSM16::DoPatternDelay(int Delay)
{
	if (m_PatternDelay == 0)
		m_PatternDelaySet = uint8(Delay);
}

// ----------------------------------------------------------------
// Function:	EnterOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_PSM16::EnterOrder()
{
	const FModuleSong_PSM16* pSong = GetSong();
	const int iOrder = m_iOrder;

	// Order after the wrap order is the end of the order list, where LPR goes on at order 1
	const bool bWrapped = FExchange(m_bOrderWrapped, m_iOrder == pSong->GetOrderWrap());
	if (m_bOrderWrapped)
		m_iOrder = 0;

	// End the song when MASI would read past the order list
	if (iOrder >= pSong->GetNumOrders())
	{
		m_bEnded = true;
		m_pState->SetRow(pSong->GetPattern(m_pState->GetPattern()).GetNumRows());
		return false;
	}

	if (!(bWrapped ? m_pState->WrapToOrder(iOrder, 0) : m_pState->SetOrder(iOrder, 0)))
		return false;

	m_NumLines = uint16(pSong->GetPattern(m_pState->GetPattern()).GetNumRows());
	m_CurLine = m_BreakRow;
	m_pState->SetRow(m_CurLine);

	return true;
}
