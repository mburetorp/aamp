// ----------------------------------------------------------------
// File: mod_replayer.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/audio/base/audiodrv.h>
#include <framework/audio/base/mixer/mixer.h>
#include "mod_replayer.h"
#include "mod_channel.h"
#include "mod_sequencer.h"

F_ASSERT_STATIC(std::is_trivially_destructible_v<FModuleState>);

// ----------------------------------------------------------------
// Function:	ResetSong
// Description:	N/A
// ----------------------------------------------------------------
void FModuleState::ResetSong(const FModuleSong* pSong)
{
	m_pSong = pSong;
	m_NextTempo = 0;
	m_Speed = pSong->GetInitialSpeed();
	m_ExtraTicks = 0;

	m_Tick = 0;
	m_Row = 0;
	m_LastRow = m_Row;
	m_iOrder = 0;
	m_iPattern = 0;

	m_GlobalVolume = FMin(pSong->GetInitialGlobalVolume(), 64);
	m_GlobalMixerChanges = 0;

	m_bResetPattern = true;
	m_bSectionEnded = false;
	m_SectionLength = FDuration();
	m_OrderLength = FDuration();

	SetTempo(pSong->GetInitialTempo());
}

// ----------------------------------------------------------------
// Function:	ResetTick
// Description:	N/A
// ----------------------------------------------------------------
void FModuleState::ResetTick()
{
	m_GlobalMixerChanges = 0;
	m_ProcessedRow = -1;

	if (m_NextTempo > 0)
		SetTempo(FExchange(m_NextTempo, 0));
}

// ----------------------------------------------------------------
// Function:	StepTick
// Description:	N/A
// ----------------------------------------------------------------
void FModuleState::StepTick()
{
	m_LastTick = m_Tick;

	if (++m_Tick >= m_Speed + m_ExtraTicks)
	{
		m_Tick = 0;
		m_ExtraTicks = 0;
	}
}

// ----------------------------------------------------------------
// Function:	SetOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleState::SetOrder(int iOrder, int Row)
{
	return iOrder < m_pSong->GetNumOrders() ? EnterOrder(iOrder, Row) : WrapToOrder(m_pSong->GetRestartPosition(), Row);
}

// ----------------------------------------------------------------
// Function:	WrapToOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleState::WrapToOrder(int iOrder, int Row)
{
	if (IsLoopingDisabled())
	{
		// End the section when looping is disabled
		m_bSectionEnded = true;
		return false;
	}

	return EnterOrder(iOrder, Row);
}

// ----------------------------------------------------------------
// Function:	SetNextOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleState::SetNextOrder(int Row)
{
	const bool bLastOrder = m_iOrder == m_pSong->GetNumOrders() - 1;
	if (bLastOrder)
	{
		if (m_LoopMode == FModuleLoopMode::ALWAYS && !m_bSingleSection)
		{
			// Restart
			ResetSong(m_pSong);
			ResetSections();
			return SetOrder(m_pSong->GetRestartPosition(), 0);
		}
		else
		{
			return false;
		}
	}

	return SetOrder(m_iOrder + 1, Row);
}

// ----------------------------------------------------------------
// Function:	SetGlobalVolume
// Description:	Returns true if the global volume changed
// ----------------------------------------------------------------
bool FModuleState::SetGlobalVolume(int GlobalVolume)
{
	GlobalVolume = FClamp(GlobalVolume, 0, 64);
	if (GlobalVolume != m_GlobalVolume)
	{
		m_GlobalVolume = GlobalVolume;
		return true;
	}

	return false;
}

// ----------------------------------------------------------------
// Function:	EnterOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleState::EnterOrder(int iOrder, int Row)
{
	const int iPattern = iOrder < F_MOD_MAX_ORDERS ? m_pSong->GetOrder(iOrder) : -1;
	if (m_pSong->IsValidPattern(iPattern))
	{
		m_Row = Row;
		m_iOrder = iOrder;
		m_iPattern = iPattern;
		m_bResetPattern = true;

		return true;
	}

	return false;
}

// ----------------------------------------------------------------
// Function:	StartOrderEntry
// Description:	Start timing the order
// ----------------------------------------------------------------
void FModuleState::StartOrderEntry()
{
	m_iEntryOrder = m_iOrder;
	m_EntryRow = m_Row;
	m_OrderLength = FDuration();
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------
// Function:	FModuleReplayer
// Description:	Construction needs the complete FModuleSequencer type for cleanup
// ----------------------------------------------------------------
FModuleReplayer::FModuleReplayer()
{
}

// ----------------------------------------------------------------
// Function:	~FModuleReplayer
// Description:	N/A
// ----------------------------------------------------------------
FModuleReplayer::~FModuleReplayer()
{
	FreeChannels();
}

// ----------------------------------------------------------------
// Function:	AllocateChannels
// Description:	N/A
// ----------------------------------------------------------------
void FModuleReplayer::AllocateChannels()
{
	m_Channels.SetNum(m_pSong->GetNumChannels());

	for (int i = 0; i < m_Channels.GetNum(); i++)
	{
		FModuleChannel*& rChannel = m_Channels[i];
		F_ASSERT(rChannel == nullptr);

		rChannel = m_pSequencer->CreateChannel();
		rChannel->Initialize(m_pSong, i);
		rChannel->SetPanning(m_pSong->GetInitialPanning(i));
	}

	m_pSequencer->CollectVirtualChannels(m_Channels, m_VirtualChannels);
	F_ASSERT(m_VirtualChannels.GetNum() <= F_MOD_MAX_VIRTUAL_CHANNELS);

	m_pSequencer->CollectProcessOrder(m_Channels.GetNum(), m_ProcessOrder);
	F_ASSERT(m_ProcessOrder.GetNum() == m_Channels.GetNum());

	for (int i = 0; i < m_VirtualChannels.GetNum(); i++)
		F_ASSERT(m_VirtualChannels[i]->GetVirtualChannel() == i);
}

// ----------------------------------------------------------------
// Function:	FreeChannels
// Description:	N/A
// ----------------------------------------------------------------
void FModuleReplayer::FreeChannels()
{
	m_VirtualChannels.Clear();
	m_ProcessOrder.Clear();

	for (int i = 0; i < m_Channels.GetNum(); i++)
		delete m_Channels[i];

	m_Channels.Clear();
}

// ----------------------------------------------------------------
// Function:	Start
// Description:	N/A
// ----------------------------------------------------------------
void FModuleReplayer::Start(int iStartOrder)
{
	FreeChannels();

	m_State.ResetSong(m_pSong);
	m_pSequencer = FModuleSequencer::Create(m_pSong, &m_State);
	m_bEndOfSong = !m_pSequencer->SetStartOrder(iStartOrder);

	m_State.StartOrderEntry();

	AllocateChannels();
}

// ----------------------------------------------------------------
// Function:	StartNextSection
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleReplayer::StartNextSection(FModuleFrame& rFrame)
{
	m_bEndOfSong = true;

	if (m_LoopDetector == nullptr || m_State.IsPlayingSingleSection())
		return false;

	const int iStartOrder = m_LoopDetector->FindNextSectionStart();
	if (iStartOrder < 0)
		return false;

	for (const FModuleVirtualChannel* pVirtualChannel : m_VirtualChannels)
	{
		if (pVirtualChannel->IsPlaying())
			rFrame.m_Events.PushBack(FModuleEvent(FModuleEvent::STOP, uint8(pVirtualChannel->GetChannel()), uint16(pVirtualChannel->GetVirtualChannel()), 0, 0));
		if (pVirtualChannel->GetFilterCutoff() >= 0)
			rFrame.m_Events.PushBack(FModuleEvent(FModuleEvent::RESONANT_FILTER, uint8(pVirtualChannel->GetChannel()), uint16(pVirtualChannel->GetVirtualChannel()), -1, 0));
	}

	m_LoopDetector->StartSection();

	Start(iStartOrder);
	m_State.m_iSection++;

	return !m_bEndOfSong;
}

// ----------------------------------------------------------------
// Function:	Load
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleReplayer::Load(const FModuleSong* pSong)
{
	Unload();

	if (pSong->IsLoaded())
		m_pSong = pSong;

	return m_pSong != nullptr;
}

// ----------------------------------------------------------------
// Function:	Unload
// Description:	N/A
// ----------------------------------------------------------------
void FModuleReplayer::Unload()
{
	FreeChannels();

	m_pSequencer.Reset();
	m_pSong = nullptr;
	m_State.m_bSingleSection = false;
	m_bEndOfSong = true;
	m_LoopDetector.Reset();
}

// ----------------------------------------------------------------
// Function:	Restart
// Description:	N/A
// ----------------------------------------------------------------
void FModuleReplayer::Restart()
{
	F_ASSERT(m_pSong != nullptr);

	m_State.m_bSingleSection = false;
	m_State.ResetSections();

	ResetLoopDetector();
	Start(0);
}

// ----------------------------------------------------------------
// Function:	StartSection
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleReplayer::StartSection(const FModuleSections& Sections, int iSection, bool bSingleSection)
{
	if (m_pSong == nullptr || !F_VERIFY(Sections.IsValidIndex(iSection)))
		return false;

	m_State.m_iSection = iSection;
	m_State.m_bSingleSection = bSingleSection;

	ResetLoopDetector();

	if (m_LoopDetector != nullptr && iSection > 0)
		Sections.AddRowsPlayedBefore(iSection, *m_LoopDetector);

	Start(Sections.GetStartOrder(iSection));

	return !m_bEndOfSong;
}

// ----------------------------------------------------------------
// Function:	RenderFrame
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleReplayer::RenderFrame(FModuleFrame& rFrame)
{
	if (!m_bEndOfSong)
	{
		rFrame.m_Events.Clear();

		// Speed 0 ends the song after the tick that set it or when the song starts with it
		const bool bSpeedZero = m_State.GetSpeed() == 0 && !m_State.m_SectionLength.IsZero();
		const bool bSectionTooLong = !m_SectionTimeLimit.IsZero() && m_State.IsLoopingDisabled() && m_State.m_SectionLength >= m_SectionTimeLimit;
		if ((bSpeedZero || bSectionTooLong) && !StartNextSection(rFrame))
			return false;

		// Reset for every tick
		m_State.ResetTick();

		// Process
		if (m_State.GetTick() == 0)
		{
			// Jump on a repeated pattern delay row can end the section too
			const bool bPatternDelay = m_pSequencer->StepPatternDelay();
			const bool bPlaying = bPatternDelay ? !m_State.m_bSectionEnded && !IsPatternDelayJumpRepeated() : ProcessRow();

			// Next section plays the first row in this frame
			if (!bPlaying && StartNextSection(rFrame))
				ProcessRow();
			else if (bPatternDelay)
				ProcessEffects();
		}
		else
		{
			ProcessEffects();
		}

		// Process virtual channels
		m_pSequencer->ProcessVirtualChannels();

		// Update mixer
		for (FModuleVirtualChannel* pVirtualChannel : m_VirtualChannels)
		{
			pVirtualChannel->FlagMixerChange(m_State.m_GlobalMixerChanges);
			pVirtualChannel->ApplyMixerChanges(rFrame);
		}

		// Step next tick
		m_State.StepTick();

		const FDuration TickLength = m_State.GetTickLength();

		m_State.m_SectionLength += TickLength;
		m_State.m_OrderLength += TickLength;

		// Copy state
		rFrame.m_State = m_State;
	}

	return !m_bEndOfSong;
}

// ----------------------------------------------------------------
// Function:	SetLoopMode
// Description:	N/A
// ----------------------------------------------------------------
void FModuleReplayer::SetLoopMode(FModuleLoopMode LoopMode)
{
	m_State.SetLoopMode(LoopMode);

	// Disabled looping detects loops from the current position
	if (m_pSong != nullptr && m_LoopDetector.IsValid() != m_State.IsLoopingDisabled())
		ResetLoopDetector();
}

// ----------------------------------------------------------------
// Function:	ResetLoopDetector
// Description:	N/A
// ----------------------------------------------------------------
void FModuleReplayer::ResetLoopDetector()
{
	m_LoopDetector.Reset();

	if (m_State.IsLoopingDisabled())
		m_LoopDetector.Reset(new FModuleLoopDetector(m_pSong, F_MOD_DEFAULT_ROW_LIMIT));
}

// ----------------------------------------------------------------
// Function:	GetPatternLoopHash
// Description:	N/A
// ----------------------------------------------------------------
uint64 FModuleReplayer::GetPatternLoopHash() const
{
	uint32 aState[F_MOD_MAX_CHANNELS + 3];
	int nState = 0;

	aState[nState++] = uint32(m_State.m_iOrder);
	aState[nState++] = uint32(m_State.m_Row);
	aState[nState++] = m_pSequencer->GetPatternLoopState();
	uint32 AllStates = aState[nState - 1];

	for (const FModuleChannel* pChannel : m_Channels)
	{
		aState[nState++] = pChannel->GetPatternLoopState();
		AllStates |= aState[nState - 1];
	}

	return AllStates != 0 ? FHash64(aState, nState * sizeof(uint32)) : 0;
}

// ----------------------------------------------------------------
// Function:	IsPatternDelayJumpRepeated
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleReplayer::IsPatternDelayJumpRepeated() const
{
	return m_LoopDetector != nullptr && m_State.m_bResetPattern && m_LoopDetector->HasPlayed(m_State.m_iOrder, m_State.m_Row, GetPatternLoopHash());
}

// ----------------------------------------------------------------
// Function:	ProcessRow
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleReplayer::ProcessRow()
{
	m_pSequencer->ResetRow();

	if (m_State.m_bSectionEnded)
		return false;

	// End of pattern?
	if (m_State.m_Row >= m_pSong->GetPattern(m_State.m_iPattern).GetNumRows())
	{
		if (!m_pSequencer->SetNextOrder())
			return false;
	}

	// Reset on new pattern
	const bool bNewEntry = m_State.CheckResetPattern();
	if (bNewEntry)
	{
		m_pSequencer->ResetPattern();

		for (FModuleChannel* pChannel : m_Channels)
			pChannel->ResetPattern(&m_State);
	}

	// Repeated row ends the section when looping is disabled
	const uint64 LoopState = m_LoopDetector != nullptr ? GetPatternLoopHash() : 0;
	if (m_LoopDetector != nullptr && !m_LoopDetector->Visit(m_State.m_iOrder, m_State.m_Row, bNewEntry, LoopState))
		return false;

	if (bNewEntry)
		m_State.StartOrderEntry();

	m_State.m_ProcessedRow = m_State.m_Row;
	m_State.m_bProcessedRowLooping = LoopState != 0;
	m_pSequencer->ProcessRow();

	// Process each channel
	{
		const FModulePattern& Pattern = m_pSong->GetPattern(m_State.m_iPattern);
		const int RowIndex = m_State.m_Row * m_Channels.GetNum();

		for (const int iChannel : m_ProcessOrder)
		{
			const FModuleNote& Note = Pattern.GetNote(RowIndex + iChannel);
			m_Channels[iChannel]->ProcessRow(&m_State, Note);
		}
	}

	// Step row
	m_State.StepRow();

	return true;
}

// ----------------------------------------------------------------
// Function:	ProcessEffects
// Description:	N/A
// ----------------------------------------------------------------
void FModuleReplayer::ProcessEffects()
{
	for (const int iChannel : m_ProcessOrder)
		m_Channels[iChannel]->ProcessEffects(&m_State);
}
