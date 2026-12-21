// ----------------------------------------------------------------
// File: mod_sequencer_st2.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/audio/mod/replayer/mod_replayer.h>
#include "mod_sequencer_st2.h"
#include "mod_channel_st2.h"

// Tick rate decrease per tempo step of each speed
constexpr uint8 ST2_TEMPO_TABLE[16] = { 140, 50, 25, 15, 10, 7, 6, 4, 3, 3, 2, 2, 2, 2, 1, 1 };

// ----------------------------------------------------------------
// Function:	FModuleSequencer_ST2
// Description:	N/A
// ----------------------------------------------------------------
FModuleSequencer_ST2::FModuleSequencer_ST2(const FModuleSong* pSong, FModuleState* pState)
	: FModuleSequencer(pState)
	, m_pSong(static_cast<const FModuleSong_ST2*>(pSong))
{
	F_ASSERT(pSong->IsTracker(FModuleTracker::SCREAM_TRACKER_2));
}

// ----------------------------------------------------------------
// Function:	CreateChannel
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel* FModuleSequencer_ST2::CreateChannel()
{
	return new FModuleChannel_ST2(this);
}

// ----------------------------------------------------------------
// Function:	SetStartOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_ST2::SetStartOrder(int iOrder)
{
	// Use the header tempo for the first tick
	DoSetTempo(GetSong()->GetTempoByte());

	m_TickRate = m_NextTickRate;
	m_PlayedTickRate = m_NextTickRate;
	m_pState->SetTempo(m_TickRate * 5 / 2, m_TickRate & 1 ? 128 : 0);

	m_iFirstOrder = uint16(iOrder);
	m_iNextOrder = uint16(iOrder);

	return EnterNextOrder();
}

// ----------------------------------------------------------------
// Function:	ResetRow
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_ST2::ResetRow()
{
	// Use the default C2 rate until the first sample on the row
	m_RowC2Frequency = FModuleSong_ST2::C2_FREQUENCY;

	if (FExchange(m_bChangePattern, false))
		EnterNextOrder();

	return false;
}

// ----------------------------------------------------------------
// Function:	SetNextOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_ST2::SetNextOrder()
{
	if (m_bEnded)
		return false;

	return EnterNextOrder();
}

// ----------------------------------------------------------------
// Function:	ProcessVirtualChannels
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_ST2::ProcessVirtualChannels()
{
	m_pState->SetTempo(m_TickRate * 5 / 2, m_TickRate & 1 ? 128 : 0);
	m_PlayedTickRate = m_TickRate;
	m_TickRate = m_NextTickRate;
}

// ----------------------------------------------------------------
// Function:	DoSetTempo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_ST2::DoSetTempo(const uint8 Tempo)
{
	m_pState->SetSpeed(FMax(Tempo >> 4, 1));
	m_NextTickRate = uint8(GetTickRate(Tempo));
}

// ----------------------------------------------------------------
// Function:	DoPatternJump
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_ST2::DoPatternJump(const int iOrder)
{
	m_iNextOrder = uint16(iOrder);
}

// ----------------------------------------------------------------
// Function:	DoPatternBreak
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_ST2::DoPatternBreak()
{
	m_bChangePattern = true;
}

// ----------------------------------------------------------------
// Function:	GetTickRate
// Description:	N/A
// ----------------------------------------------------------------
int FModuleSequencer_ST2::GetTickRate(const uint8 Tempo)
{
	return FMax(49 - (ST2_TEMPO_TABLE[Tempo >> 4] * (Tempo & 0xF) >> 4), 1);
}

// ----------------------------------------------------------------
// Function:	EnterNextOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_ST2::EnterNextOrder()
{
	const FModuleSong_ST2* pSong = GetSong();
	int iOrder = m_iNextOrder;

	// Treat out-of-range orders like the end of the list
	if (iOrder >= pSong->GetNumOrders())
	{
		if (pSong->IsEndStop())
		{
			m_bEnded = true;
			m_pState->SetRow(FModuleSong_ST2::NUM_ROWS);
			return false;
		}

		iOrder = m_iFirstOrder;
	}

	m_iNextOrder = uint16(iOrder + 1);

	return m_pState->SetOrder(iOrder, 0);
}
