// ----------------------------------------------------------------
// File: mod_sequencer_pt.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/audio/mod/replayer/mod_replayer.h>
#include "mod_sequencer_pt.h"
#include "mod_channel_pt.h"

// ----------------------------------------------------------------
// Function:	FModuleSequencer_PT
// Description:	N/A
// ----------------------------------------------------------------
FModuleSequencer_PT::FModuleSequencer_PT(const FModuleSong* pSong, FModuleState* pState)
	: FModuleSequencer(pState)
	, m_pSong(static_cast<const FModuleSong_PT*>(pSong))
{
	F_ASSERT(pSong->IsTracker(FModuleTracker::PROTRACKER));
}

// ----------------------------------------------------------------
// Function:	CreateChannel
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel* FModuleSequencer_PT::CreateChannel()
{
	return new FModuleChannel_PT(this);
}

// ----------------------------------------------------------------
// Function:	ResetRow
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_PT::ResetRow()
{
	bool bMoved = false;

	// Break or jump also returns to the loop start
	if (m_SharedLoopCount > 0 && (m_bSharedLoopJump || m_bPatternBreak))
	{
		if (m_SharedLoopOrder == m_pState->GetOrder())
		{
			m_pState->SetRow(m_SharedLoopRow);
			bMoved = true;
		}
		else
		{
			bMoved = m_pState->SetOrder(m_SharedLoopOrder, m_SharedLoopRow);
		}
	}
	else if (m_bPatternBreak)
	{
		const bool bSkipRow = m_bPatternDelayRow && m_pSong->HasFlag(FModuleChannel_PT::FLAG_PT_PATTERN_DELAY_BREAK);
		const int iOrder = m_PatternBreakOrder >= 0 ? m_PatternBreakOrder : m_pState->GetOrder() + 1;
		bMoved = m_pState->SetOrder(iOrder, bSkipRow ? m_PatternBreakRow + 1 : m_PatternBreakRow);
	}

	if (m_PatternRepeatPos >= 0)
	{
		m_pState->SetRow(m_PatternRepeatPos);
		bMoved = true;
	}

	m_bSharedLoopJump = false;
	m_bPatternBreak = false;
	m_bPatternDelayRow = false;
	m_PatternBreakRow = 0;
	m_PatternRepeatPos = -1;
	m_PatternBreakOrder = -1;

	return bMoved;
}

// ----------------------------------------------------------------
// Function:	GetPatternLoopState
// Description:	N/A
// ----------------------------------------------------------------
uint32 FModuleSequencer_PT::GetPatternLoopState() const
{
	return m_SharedLoopCount > 0 ? uint32(m_SharedLoopOrder) << 16 | uint32(m_SharedLoopRow) << 8 | uint32(m_SharedLoopCount) : 0;
}

// ----------------------------------------------------------------
// Function:	SetPatternJump
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PT::SetPatternJump(int iOrder)
{
	if (iOrder >= GetSong()->GetNumOrders())
		iOrder = 0;

	m_bPatternBreak = true;
	m_PatternBreakOrder = iOrder;
	m_PatternBreakRow = 0;
}

// ----------------------------------------------------------------
// Function:	SetPatternBreak
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PT::SetPatternBreak(int Row)
{
	m_bPatternBreak = true;
	m_PatternBreakRow = Row;
}

// ----------------------------------------------------------------
// Function:	DoSharedPatternLoop
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PT::DoSharedPatternLoop(int Count)
{
	if (Count > 0)
	{
		m_SharedLoopCount = m_SharedLoopCount > 0 ? m_SharedLoopCount - 1 : Count;

		// Loop that starts and ends on one row goes to the same row of the next order
		if (m_SharedLoopCount > 0)
			m_bSharedLoopJump = true;
		else if (m_bSharedLoopJump)
			SetPatternBreak(m_pState->GetRow());
	}
	else if (m_SharedLoopCount == 0)
	{
		m_SharedLoopRow = m_pState->GetRow();
		m_SharedLoopOrder = m_pState->GetOrder();
	}
}
