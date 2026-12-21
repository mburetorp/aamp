// ----------------------------------------------------------------
// File: mod_sequencer_st3.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include "mod_sequencer_st3.h"
#include "mod_channel_st3.h"

constexpr int ST3_ORDER_SEPARATOR	= 0xFE;	// +++
constexpr int ST3_ORDER_END			= 0xFF;	// ---

// ----------------------------------------------------------------
// Function:	FModuleSequencer_ST3
// Description:	N/A
// ----------------------------------------------------------------
FModuleSequencer_ST3::FModuleSequencer_ST3(const FModuleSong* pSong, FModuleState* pState)
	: FModuleSequencer(pState)
	, m_pSong(static_cast<const FModuleSong_ST3*>(pSong))
{
	F_ASSERT(pSong->IsTracker(FModuleTracker::SCREAM_TRACKER_3));
}

// ----------------------------------------------------------------
// Function:	CreateChannel
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel* FModuleSequencer_ST3::CreateChannel()
{
	return new FModuleChannel_ST3(this);
}

// ----------------------------------------------------------------
// Function:	CollectProcessOrder
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_ST3::CollectProcessOrder(int nChannels, FArray<int>& rProcessOrder)
{
	rProcessOrder.Clear();

	for (int Setting = 0; Setting < 25; Setting++)
	{
		for (int i = 0; i < nChannels; i++)
		{
			if (m_pSong->GetChannelSetting(i) == Setting)
				rProcessOrder.PushBack(i);
		}
	}
}

// ----------------------------------------------------------------
// Function:	SetStartOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_ST3::SetStartOrder(int iOrder)
{
	iOrder = FindOrder(iOrder, false);
	return iOrder >= 0 && m_pState->SetOrder(iOrder, 0);
}

// ----------------------------------------------------------------
// Function:	ResetPattern
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_ST3::ResetPattern()
{
	m_PatternLoopStart = 0;
	m_PatternLoopCount = -1;
	m_DeferredPatternBreak = -1;
}

// ----------------------------------------------------------------
// Function:	ResetRow
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_ST3::ResetRow()
{
	m_bPatternDelayRow = false;

	// Only do pattern break if repeat pos is not set
	if (m_PatternRepeatPos >= 0)
		m_bPatternBreak = false;

	// Break without a jump goes to the next order that plays
	if (m_bPatternBreak && m_PatternBreakOrder < 0)
	{
		m_PatternBreakOrder = FindOrder(m_pState->GetOrder() + 1, true);
		m_bPatternBreakWrapped = m_PatternBreakOrder <= m_pState->GetOrder();
	}

	bool bMoved = false;

	if (m_bPatternBreak)
	{
		const int iOrder = m_PatternBreakOrder >= 0 ? m_PatternBreakOrder : m_pState->GetOrder() + 1;
		bMoved = m_bPatternBreakWrapped ? m_pState->WrapToOrder(iOrder, m_PatternBreakRow) : m_pState->SetOrder(iOrder, m_PatternBreakRow);
	}

	if (m_PatternRepeatPos >= 0)
	{
		m_pState->SetRow(m_PatternRepeatPos);
		bMoved = true;
	}

	m_bPatternBreak = false;
	m_bPatternBreakWrapped = false;
	m_PatternBreakRow = 0;
	m_PatternRepeatPos = -1;
	m_PatternBreakOrder = -1;

	return bMoved;
}

// ----------------------------------------------------------------
// Function:	SetNextOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_ST3::SetNextOrder()
{
	const int iOrder = FindOrder(m_pState->GetOrder() + 1, false);
	if (iOrder >= 0)
		return m_pState->SetOrder(iOrder, 0);

	if (m_pState->GetLoopMode() != FModuleLoopMode::ALWAYS || m_pState->IsPlayingSingleSection())
		return false;

	// Restart
	m_pState->ResetSong(GetSong());
	m_pState->ResetSections();

	return SetStartOrder(0);
}

// ----------------------------------------------------------------
// Function:	GetPatternLoopState
// Description:	N/A
// ----------------------------------------------------------------
uint32 FModuleSequencer_ST3::GetPatternLoopState() const
{
	return m_PatternLoopCount >= 0 ? uint32(m_PatternLoopStart) << 16 | uint32(uint8(m_PatternLoopCount + 1)) << 8 | uint8(m_DeferredPatternBreak) : 0;
}

// ----------------------------------------------------------------
// Function:	SetGlobalVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_ST3::SetGlobalVolume(int GlobalVolume)
{
	// Voice picks up the global volume when the voice volume is set
	m_pState->SetGlobalVolume(GlobalVolume);
}

// ----------------------------------------------------------------
// Function:	SetPatternJump
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_ST3::SetPatternJump(int iOrder)
{
	// No row reset
	const int iFound = FindOrder(iOrder, true);
	if (iFound < 0)
		return;

	// Order search wrapped if it found an order before the jump
	m_bPatternBreak = true;
	m_bPatternBreakWrapped = iFound < iOrder;
	m_PatternBreakOrder = iFound;
}

// ----------------------------------------------------------------
// Function:	SetPatternBreak
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_ST3::SetPatternBreak(int Row)
{
	// Break inside a pattern loop waits for the loop to end
	if (m_PatternLoopCount == -1)
	{
		m_bPatternBreak = true;
		m_PatternBreakRow = Row;
		m_DeferredPatternBreak = -1;
	}
	else
		m_DeferredPatternBreak = Row;
}

// ----------------------------------------------------------------
// Function:	SetPatternDelay
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_ST3::SetPatternDelay(int Delay)
{
	// Repeat sets up SE again but the delay is still counting
	if (m_PatternDelay <= 0 && !m_bPatternDelayRow)
		m_PatternDelay = Delay;
}

// ----------------------------------------------------------------
// Function:	DoPatternRepeat
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_ST3::DoPatternRepeat(int Count)
{
	if (Count == 0)
	{
		// Set start position
		m_PatternLoopStart = m_pState->GetRow();
	}
	else
	{
		// Set repeat count
		if (m_PatternLoopCount == -1)
			m_PatternLoopCount = Count;

		// Jump back
		if (m_PatternLoopCount > 0)
			m_PatternRepeatPos = m_PatternLoopStart;

		// End of repeat
		if (--m_PatternLoopCount == -1)
		{
			m_PatternLoopStart = m_pState->GetRow() + 1;

			if (m_DeferredPatternBreak != -1)
			{
				m_bPatternBreak = true;
				m_PatternBreakRow = m_DeferredPatternBreak;
				m_DeferredPatternBreak = -1;
			}
		}
	}
}

// ----------------------------------------------------------------
// Function:	GetGlobalVolume
// Description:	N/A
// ----------------------------------------------------------------
int FModuleSequencer_ST3::GetGlobalVolume() const
{
	return m_pState->GetGlobalVolume();
}

// ----------------------------------------------------------------
// Function:	ResetPatternDelayRow
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_ST3::ResetPatternDelayRow()
{
	m_bPatternDelayRow = true;
}

// ----------------------------------------------------------------
// Function:	FindOrder
// Description:	N/A
// ----------------------------------------------------------------
int FModuleSequencer_ST3::FindOrder(int iOrder, bool bWrap) const
{
	// Wrap once if no order can play
	bool bWrapped = !bWrap;

	for (;;)
	{
		const int iPattern = iOrder < F_MOD_MAX_ORDERS ? GetSong()->GetOrder(iOrder) : ST3_ORDER_END;
		if (iPattern == ST3_ORDER_END)
		{
			if (bWrapped)
				return -1;

			bWrapped = true;
			iOrder = 0;
		}
		else if (iPattern == ST3_ORDER_SEPARATOR)
		{
			iOrder++;
		}
		else
		{
			return iOrder;
		}
	}
}
