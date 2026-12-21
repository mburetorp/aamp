// ----------------------------------------------------------------
// File: mod_sequencer_ft2.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include "mod_sequencer_ft2.h"
#include "mod_channel_ft2.h"

// ----------------------------------------------------------------
// Function:	FModuleSequencer_FT2
// Description:	N/A
// ----------------------------------------------------------------
FModuleSequencer_FT2::FModuleSequencer_FT2(const FModuleSong* pSong, FModuleState* pState)
	: FModuleSequencer(pState)
	, m_pSong(static_cast<const FModuleSong_FT2*>(pSong))
{
	F_ASSERT(pSong->IsTracker(FModuleTracker::FASTTRACKER_2));
}

// ----------------------------------------------------------------
// Function:	CreateChannel
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel* FModuleSequencer_FT2::CreateChannel()
{
	return new FModuleChannel_FT2(this);
}

// ----------------------------------------------------------------
// Function:	CollectVirtualChannels
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_FT2::CollectVirtualChannels(const FArray<FModuleChannel*>& Channels, FArray<FModuleVirtualChannel*>& rVirtualChannels)
{
	m_Channels.SetNum(Channels.GetNum());
	for (int i = 0; i < Channels.GetNum(); i++)
		m_Channels[i] = static_cast<FModuleChannel_FT2*>(Channels[i]);

	FModuleSequencer::CollectVirtualChannels(Channels, rVirtualChannels);
}

// ----------------------------------------------------------------
// Function:	ResetRow
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_FT2::ResetRow()
{
	bool bMoved = false;

	// New order starts at the row of the last E6x, Bxx or Dxx on the row
	if (m_bPatternBreak)
	{
		const int iOrder = m_PatternBreakOrder >= 0 ? m_PatternBreakOrder : m_pState->GetOrder() + 1;
		bMoved = m_pState->SetOrder(iOrder, m_BreakPos);

		if (bMoved)
			m_BreakPos = 0;
	}

	// Break on the same row wins over a repeat unless the order could not be entered
	if (m_PatternRepeatPos >= 0 && !bMoved)
	{
		m_pState->SetRow(m_PatternRepeatPos);
		m_BreakPos = m_PatternRepeatPos;
		bMoved = true;
	}

	m_bPatternBreak = false;
	m_PatternRepeatPos = -1;
	m_PatternBreakOrder = -1;

	return bMoved;
}

// ----------------------------------------------------------------
// Function:	SetNextOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_FT2::SetNextOrder()
{
	// Starting row is affected by the last pattern repeat
	const int Row = m_BreakPos;
	m_BreakPos = 0;

	return m_pState->SetNextOrder(Row);
}

// ----------------------------------------------------------------
// Function:	ProcessVirtualChannels
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_FT2::ProcessVirtualChannels()
{
	for (FModuleChannel_FT2* pChannel : m_Channels)
		pChannel->LatchMixerGlobalVolume(m_bGlobalVolumeChanged);

	m_bGlobalVolumeChanged = false;
}

// ----------------------------------------------------------------
// Function:	SetGlobalVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_FT2::SetGlobalVolume(int GlobalVolume)
{
	m_pState->SetGlobalVolume(GlobalVolume);
	m_pState->FlagGlobalMixerChange(F_MOD_MIXERCHANGE_VOLUME);
	m_bGlobalVolumeChanged = true;
}

// ----------------------------------------------------------------
// Function:	SetPatternJump
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_FT2::SetPatternJump(int iOrder)
{
	m_bPatternBreak = true;
	m_PatternBreakOrder = iOrder;
	m_BreakPos = 0;
}

// ----------------------------------------------------------------
// Function:	SetPatternBreak
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_FT2::SetPatternBreak(int Row)
{
	m_bPatternBreak = true;
	m_BreakPos = Row;
}

// ----------------------------------------------------------------
// Function:	SetPatternRepeatPos
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_FT2::SetPatternRepeatPos(int Row)
{
	m_PatternRepeatPos = Row;
	m_BreakPos = Row;
}

// ----------------------------------------------------------------
// Function:	ResetPatternDelayRow
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_FT2::ResetPatternDelayRow()
{
	if (ResetRow())
		m_pState->StepRow();
}
