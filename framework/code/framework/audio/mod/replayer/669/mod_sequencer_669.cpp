// ----------------------------------------------------------------
// File: mod_sequencer_669.cpp
//
// Emulates Composer 669 v1.3
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/audio/mod/replayer/mod_replayer.h>
#include "mod_sequencer_669.h"
#include "mod_channel_669.h"

constexpr int C669_TICK_US			= 700 * 46;												// Tick is 700 samples at 1000000 / 46 Hz
constexpr int C669_TEMPO			= (2500000 * 256 + C669_TICK_US / 2) / C669_TICK_US;	// BPM of the tick in 1/256 steps
constexpr int C669_TEMPO_0_TICKS	= 256;													// Tempo 0 lasts 256 ticks with an 8-bit counter

// ----------------------------------------------------------------
// Function:	FModuleSequencer_669
// Description:	N/A
// ----------------------------------------------------------------
FModuleSequencer_669::FModuleSequencer_669(const FModuleSong* pSong, FModuleState* pState)
	: FModuleSequencer(pState)
	, m_pSong(static_cast<const FModuleSong_669*>(pSong))
{
	F_ASSERT(pSong->IsTracker(FModuleTracker::COMPOSER_669));
}

// ----------------------------------------------------------------
// Function:	CreateChannel
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel* FModuleSequencer_669::CreateChannel()
{
	return new FModuleChannel_669(this);
}

// ----------------------------------------------------------------
// Function:	SetStartOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_669::SetStartOrder(int iOrder)
{
	m_pState->SetTempo(C669_TEMPO >> 8, C669_TEMPO & 0xFF);

	return FModuleSequencer::SetStartOrder(iOrder);
}

// ----------------------------------------------------------------
// Function:	ResetPattern
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_669::ResetPattern()
{
	DoSetTempo(GetSong()->GetPatternTempo(m_pState->GetPattern()));
}

// ----------------------------------------------------------------
// Function:	DoSetTempo
// Description:	Set speed for this row
// ----------------------------------------------------------------
void FModuleSequencer_669::DoSetTempo(const uint8 Param)
{
	m_pState->SetSpeed(Param > 0 ? Param : C669_TEMPO_0_TICKS);
}
