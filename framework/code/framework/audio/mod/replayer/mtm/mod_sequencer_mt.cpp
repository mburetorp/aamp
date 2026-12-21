// ----------------------------------------------------------------
// File: mod_sequencer_mt.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/audio/mod/replayer/mod_replayer.h>
#include "mod_sequencer_mt.h"
#include "mod_channel_mt.h"

constexpr int MT_TICK_UNITS			= 251;			// GUS timer 1 tick in 80 us units
constexpr int MT_ROW_UNITS_PER_STEP	= 64;			// Row is 16 timer 2 calls of 4 units per step
constexpr int MT_TIMER2_SCALE		= 2929;			// Row has 1 + 2929 / BPM timer 2 steps
constexpr int MT_TEMPO_SCALE		= 31250 * 256;	// BPM with 8 fraction bits of a tick of 1 unit

// ----------------------------------------------------------------
// Function:	FModuleSequencer_MT
// Description:	N/A
// ----------------------------------------------------------------
FModuleSequencer_MT::FModuleSequencer_MT(const FModuleSong* pSong, FModuleState* pState)
	: FModuleSequencer(pState)
	, m_pSong(static_cast<const FModuleSong_MT*>(pSong))
{
	F_ASSERT(pSong->IsTracker(FModuleTracker::MULTI_TRACKER));
}

// ----------------------------------------------------------------
// Function:	CreateChannel
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel* FModuleSequencer_MT::CreateChannel()
{
	return new FModuleChannel_MT(this);
}

// ----------------------------------------------------------------
// Function:	SetStartOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_MT::SetStartOrder(int iOrder)
{
	const FModuleSong_MT* pSong = GetSong();

	m_aFineTune[0] = 0;
	for (int i = 0; i < FModuleSong_MT::MAX_SAMPLES; i++)
		m_aFineTune[i + 1] = pSong->GetSampleHeader(i).m_FineTune;

	m_Speed = 6;
	m_Tempo = 125;
	m_bSpeedTiming = true;
	SetRowTiming();

	return FModuleSequencer::SetStartOrder(iOrder);
}

// ----------------------------------------------------------------
// Function:	ResetRow
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_MT::ResetRow()
{
	// MultiTracker runs the final tick before reading the next row
	m_RowTickCounter = uint8(m_bTickDue ? m_pState->GetSpeed() : 0);

	if (!m_bPatternBreak)
		return false;

	const int iOrder = m_PatternBreakOrder >= 0 ? m_PatternBreakOrder : m_pState->GetOrder() + 1;
	const bool bMoved = m_pState->SetOrder(iOrder, m_PatternBreakRow);

	m_bPatternBreak = false;
	m_PatternBreakRow = 0;
	m_PatternBreakOrder = -1;

	return bMoved;
}

// ----------------------------------------------------------------
// Function:	DoSetTempo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_MT::DoSetTempo(const uint8 Param)
{
	// F00 does nothing
	if (Param == 0)
		return;

	if (Param < 0x20)
	{
		m_Speed = Param;
		m_Tempo = uint16(750 / Param);
		m_bSpeedTiming = true;
	}
	else
	{
		m_Tempo = Param;
		m_bSpeedTiming = false;
	}

	SetRowTiming();
}

// ----------------------------------------------------------------
// Function:	DoPatternJump
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_MT::DoPatternJump(const int iOrder)
{
	m_bPatternBreak = true;
	// Invalid orders jump to order 0
	m_PatternBreakOrder = iOrder < GetSong()->GetNumOrders() ? iOrder : 0;
	m_PatternBreakRow = 0;
}

// ----------------------------------------------------------------
// Function:	DoPatternBreak
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_MT::DoPatternBreak(const int Row)
{
	// Invalid rows break to row 0 and a break overrides any earlier jump
	m_bPatternBreak = true;
	m_PatternBreakRow = Row < FModuleSong_MT::NUM_ROWS ? Row : 0;
	m_PatternBreakOrder = -1;
}

// ----------------------------------------------------------------
// Function:	DoPatternDelay
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_MT::DoPatternDelay(const int nRows)
{
	// EEx adds x - 1 rows if x exceeds 1
	m_PatternDelay = FMax(nRows - 1, 0);
}

// ----------------------------------------------------------------
// Function:	ResetPatternDelayRow
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_MT::ResetPatternDelayRow()
{
	m_RowTickCounter = uint8(m_pState->GetSpeed());
}

// ----------------------------------------------------------------
// Function:	SetRowTiming
// Description:	Match the row duration to GUS timer
// ----------------------------------------------------------------
void FModuleSequencer_MT::SetRowTiming()
{
	const int RowUnits = MT_ROW_UNITS_PER_STEP * (1 + MT_TIMER2_SCALE / m_Tempo);
	const int nTicks = m_bSpeedTiming ? m_Speed : FMax((2 * RowUnits + MT_TICK_UNITS) / (2 * MT_TICK_UNITS), 1);
	const int Tempo = (MT_TEMPO_SCALE * nTicks + RowUnits / 2) / RowUnits;

	m_pState->SetSpeed(nTicks);
	m_pState->SetTempo(Tempo >> 8, Tempo & 0xFF);
}
