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

	if (m_bPatternBreak)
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

	m_bPatternBreak = false;
	m_bPatternDelayRow = false;
	m_PatternBreakRow = 0;
	m_PatternRepeatPos = -1;
	m_PatternBreakOrder = -1;

	return bMoved;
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
