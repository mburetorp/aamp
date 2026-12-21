// ----------------------------------------------------------------
// File: mod_sequencer_poly.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/audio/mod/replayer/mod_replayer.h>
#include "mod_sequencer_poly.h"
#include "mod_channel_poly.h"

// F sets the speed up to this and the BPM above it
constexpr uint8 PTM_MAX_SPEED = 0x20;

// ----------------------------------------------------------------
// Function:	FModuleSequencer_Poly
// Description:	N/A
// ----------------------------------------------------------------
FModuleSequencer_Poly::FModuleSequencer_Poly(const FModuleSong* pSong, FModuleState* pState)
	: FModuleSequencer(pState)
	, m_pSong(static_cast<const FModuleSong_Poly*>(pSong))
{
	F_ASSERT(pSong->IsTracker(FModuleTracker::POLY_TRACKER));
}

// ----------------------------------------------------------------
// Function:	CreateChannel
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel* FModuleSequencer_Poly::CreateChannel()
{
	return new FModuleChannel_Poly(this);
}

// ----------------------------------------------------------------
// Function:	SetStartOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_Poly::SetStartOrder(int iOrder)
{
	m_JumpOrder = -1;
	m_JumpRow = 0;
	m_LoopRow = 0;
	m_LoopCount = 0;
	m_GlobalVolume = 64;
	m_SentGlobalVolume = 64;
	m_bJumpLoop = false;
	m_bLoop = false;
	m_bRepeatingRow = false;

	return FModuleSequencer::SetStartOrder(iOrder);
}

// ----------------------------------------------------------------
// Function:	ResetRow
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_Poly::ResetRow()
{
	if (m_JumpOrder < 0)
		return false;

	const int iOrder = m_JumpOrder;
	m_JumpOrder = -1;

	if (m_bJumpLoop && iOrder == m_pState->GetOrder())
		m_pState->SetRow(m_JumpRow);
	else
		m_pState->SetOrder(iOrder, m_JumpRow);

	return true;
}

// ----------------------------------------------------------------
// Function:	StepPatternDelay
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_Poly::StepPatternDelay()
{
	m_bRepeatingRow = FModuleSequencer::StepPatternDelay();

	return m_bRepeatingRow;
}

// ----------------------------------------------------------------
// Function:	GetPatternLoopState
// Description:	N/A
// ----------------------------------------------------------------
uint32 FModuleSequencer_Poly::GetPatternLoopState() const
{
	return m_bLoop ? 1u << 24 | uint32(m_LoopCount) << 16 | uint32(m_LoopRow) : 0;
}

// ----------------------------------------------------------------
// Function:	DoSetSpeed
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_Poly::DoSetSpeed(const uint8 Param)
{
	// F00 does nothing
	if (Param > PTM_MAX_SPEED)
		m_pState->SetTempo(Param);
	else if (Param > 0)
		m_pState->SetSpeed(Param);
}

// ----------------------------------------------------------------
// Function:	DoPositionJump
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_Poly::DoPositionJump(const uint8 iOrder)
{
	// Only the low byte of the order count matters
	if (iOrder < (GetSong()->GetNumOrders() & 0xFF))
		SetJump(iOrder, 0, false);
}

// ----------------------------------------------------------------
// Function:	DoPatternBreak
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_Poly::DoPatternBreak(const uint8 Row, const int PlayingRow)
{
	if (PlayingRow == FModuleSong_Poly::NUM_ROWS - 1)
		return;

	const int iOrder = m_pState->GetOrder() + 1;
	SetJump(iOrder < GetSong()->GetNumOrders() ? iOrder : 0, Row, false);
}

// ----------------------------------------------------------------
// Function:	DoPatternLoop
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_Poly::DoPatternLoop(const uint8 Count, const int PlayingRow)
{
	if (Count == 0)
	{
		m_LoopRow = PlayingRow;
		return;
	}

	if (m_bLoop)
	{
		if (--m_LoopCount == 0)
		{
			m_bLoop = false;
			return;
		}
	}
	else
	{
		m_LoopCount = Count;
		m_bLoop = true;
	}

	// Loops on the last row jump into the next order
	SetJump(GetPlayingOrder(PlayingRow), m_LoopRow, true);
}

// ----------------------------------------------------------------
// Function:	DoPatternDelay
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_Poly::DoPatternDelay(const uint8 nRows)
{
	if (!m_bRepeatingRow)
		m_PatternDelay = nRows;
}

// ----------------------------------------------------------------
// Function:	SetJump
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_Poly::SetJump(const int iOrder, const int Row, const bool bLoop)
{
	m_JumpOrder = iOrder;
	m_JumpRow = Row;
	m_bJumpLoop = bLoop;
}

// ----------------------------------------------------------------
// Function:	GetPlayingOrder
// Description:	N/A
// ----------------------------------------------------------------
int FModuleSequencer_Poly::GetPlayingOrder(const int PlayingRow) const
{
	const int iOrder = m_pState->GetOrder();
	if (PlayingRow < FModuleSong_Poly::NUM_ROWS - 1)
		return iOrder;

	return iOrder + 1 < GetSong()->GetNumOrders() ? iOrder + 1 : 0;
}
