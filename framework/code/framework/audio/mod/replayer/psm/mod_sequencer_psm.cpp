// ----------------------------------------------------------------
// File: mod_sequencer_psm.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/audio/mod/replayer/mod_replayer.h>
#include "mod_sequencer_psm.h"
#include "mod_channel_psm.h"

// ----------------------------------------------------------------
// Function:	FModuleSequencer_PSM
// Description:	N/A
// ----------------------------------------------------------------
FModuleSequencer_PSM::FModuleSequencer_PSM(const FModuleSong* pSong, FModuleState* pState)
	: FModuleSequencer(pState)
	, m_pSong(static_cast<const FModuleSong_PSM*>(pSong))
{
	F_ASSERT(pSong->IsTracker(FModuleTracker::MASI));
}

// ----------------------------------------------------------------
// Function:	CreateChannel
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel* FModuleSequencer_PSM::CreateChannel()
{
	return new FModuleChannel_PSM(this);
}

// ----------------------------------------------------------------
// Function:	CollectVirtualChannels
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PSM::CollectVirtualChannels(const FArray<FModuleChannel*>& Channels, FArray<FModuleVirtualChannel*>& rVirtualChannels)
{
	FModuleSequencer::CollectVirtualChannels(Channels, rVirtualChannels);

	m_nChannels = FMin(Channels.GetNum(), MAX_CHANNELS);
	for (int i = 0; i < m_nChannels; i++)
		m_apChannels[i] = static_cast<FModuleChannel_PSM*>(Channels[i]);
}

// ----------------------------------------------------------------
// Function:	SetStartOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_PSM::SetStartOrder(int iOrder)
{
	const FModuleSong_PSM* pSong = GetSong();
	if (iOrder < 0 || iOrder >= pSong->GetNumOrders())
		return false;

	const FModuleSong_PSM::LOrderLine& OrderLine = pSong->GetOrderLine(iOrder);

	// MASI starts the music at 125 BPM and the replayer at speed 1
	m_pState->SetSpeed(1);
	m_pState->SetTempo(125);

	m_iLine = 0;
	m_iSubSong = OrderLine.m_iSubSong;
	m_iSeekLine = OrderLine.m_iLine;
	m_nSongChannels = pSong->GetSubSong(m_iSubSong).m_nChannels;

	if (!RunScript())
		return false;

	m_bFirstRow = true;

	return true;
}

// ----------------------------------------------------------------
// Function:	ResetRow
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_PSM::ResetRow()
{
	m_bFirstRow = false;

	return false;
}

// ----------------------------------------------------------------
// Function:	StepPatternDelay
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_PSM::StepPatternDelay()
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
		SetLine(m_LoopLine);
	}
	else if (BreakFlag != BREAK_PATTERN && m_CurLine < m_EndLine)
	{
		SetLine(m_CurLine);
	}
	else
	{
		// Next pattern of the script starts at the first row, MLPR drops the row of a break
		const bool bPlaying = RunScript();
		m_PatternDelay = 0;

		if (!bPlaying)
		{
			// Moves past the pattern end so that SetNextOrder ends the section
			m_bScriptEnded = true;
			m_pState->SetRow(GetSong()->GetPattern(m_pState->GetPattern()).GetNumRows());

			return false;
		}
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
bool FModuleSequencer_PSM::SetNextOrder()
{
	return m_bScriptEnded == false;
}

// ----------------------------------------------------------------
// Function:	ProcessVirtualChannels
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PSM::ProcessVirtualChannels()
{
	for (int i = 0; i < m_nChannels; i++)
		m_apChannels[i]->UpdateFromVoice();
}

// ----------------------------------------------------------------
// Function:	GetPatternLoopState
// Description:	N/A
// ----------------------------------------------------------------
uint32 FModuleSequencer_PSM::GetPatternLoopState() const
{
	return m_LoopCount != 0 ? uint32(m_LoopLine) << 8 | m_LoopCount : 0;
}

// ----------------------------------------------------------------
// Function:	AllocateVoice
// Description:	N/A
// ----------------------------------------------------------------
int FModuleSequencer_PSM::AllocateVoice(int iPreferredVoice)
{
	int iVoice = iPreferredVoice;

	for (int i = 0; i < MAX_VOICES; i++)
	{
		if (!m_aVoices[i].m_bInUse)
		{
			iVoice = i;
			break;
		}
	}

	if (iVoice != NO_VOICE)
		m_aVoices[iVoice].m_bInUse = true;

	return iVoice;
}

// ----------------------------------------------------------------
// Function:	StartVoice
// Description:	N/A
// ----------------------------------------------------------------
int FModuleSequencer_PSM::StartVoice(int iSample, uint32 Position, int iPreferredVoice, uint8 Type2, uint8 Panning)
{
	if (!GetSong()->GetSampleHeader(iSample).m_bPlayable)
		return NO_VOICE;

	const int iVoice = AllocateVoice(iPreferredVoice);
	if (iVoice == NO_VOICE)
		return NO_VOICE;

	LVoice& rVoice = m_aVoices[iVoice];
	rVoice.m_Volume = 0;
	rVoice.m_MasterVolume = MASTER_VOLUME;
	rVoice.m_Panning = Panning;
	rVoice.m_iSample = uint16(iSample);
	rVoice.m_Position = Position;
	rVoice.m_nStarts++;

	rVoice.m_Flags &= ~(VOICE_FLAG_SURROUND | VOICE_FLAG_CENTRE);
	if (Type2 & 1)
		rVoice.m_Flags |= VOICE_FLAG_SURROUND;
	if (Type2 & 2)
		rVoice.m_Flags |= VOICE_FLAG_CENTRE;
	rVoice.m_Flags |= VOICE_FLAG_PLAYING;

	return iVoice;
}

// ----------------------------------------------------------------
// Function:	RestartVoice
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PSM::RestartVoice(int iVoice, uint32 Position)
{
	if (iVoice != NO_VOICE)
	{
		// Reuse the last sample even after the voice was freed
		LVoice& rVoice = m_aVoices[iVoice];
		rVoice.m_Position = Position;
		rVoice.m_Flags |= VOICE_FLAG_PLAYING;
		rVoice.m_nStarts++;
	}
}

// ----------------------------------------------------------------
// Function:	FreeVoice
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PSM::FreeVoice(int iVoice)
{
	if (iVoice != NO_VOICE)
	{
		LVoice& rVoice = m_aVoices[iVoice];
		rVoice.m_bInUse = false;
		rVoice.m_Flags &= ~VOICE_FLAG_PLAYING;
		rVoice.m_Volume = 0;
	}
}

// ----------------------------------------------------------------
// Function:	SetVoiceVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PSM::SetVoiceVolume(int iVoice, uint8 Volume)
{
	if (iVoice != NO_VOICE && Volume != NO_VOLUME)
		m_aVoices[iVoice].m_Volume = Volume;
}

// ----------------------------------------------------------------
// Function:	SetVoiceRate
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PSM::SetVoiceRate(int iVoice, uint32 Rate)
{
	if (iVoice != NO_VOICE && Rate != 0)
		m_aVoices[iVoice].m_Rate = Rate;
}

// ----------------------------------------------------------------
// Function:	DoSetSpeed
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PSM::DoSetSpeed(int Speed)
{
	if (Speed != 0)
		m_pState->SetSpeed(Speed);
}

// ----------------------------------------------------------------
// Function:	DoSetTempo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PSM::DoSetTempo(int Tempo)
{
	m_pState->SetTempo(Tempo);
}

// ----------------------------------------------------------------
// Function:	DoPatternBreak
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PSM::DoPatternBreak()
{
	m_BreakFlag = BREAK_PATTERN;
}

// ----------------------------------------------------------------
// Function:	DoPatternLoop
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PSM::DoPatternLoop(int Count)
{
	// Loop row and count persist across patterns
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
void FModuleSequencer_PSM::DoPatternDelay(int Delay)
{
	if (m_PatternDelay == 0)
		m_PatternDelaySet = uint8(Delay);
}

// ----------------------------------------------------------------
// Function:	GetVoiceLevels
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PSM::GetVoiceLevels(const LVoice& Voice, int& rLevelL, int& rLevelR)
{
	const int Level = (Voice.m_Volume * Voice.m_MasterVolume >> 8) & 0x7F;

	// Play surround at the centre
	if (Voice.m_Flags & (VOICE_FLAG_SURROUND | VOICE_FLAG_CENTRE))
	{
		rLevelL = Level;
		rLevelR = Level;
	}
	else if (Voice.m_Panning == 0x81)
	{
		rLevelL = Level;
		rLevelR = 0;
	}
	else if (Voice.m_Panning == 0x7F)
	{
		rLevelL = 0;
		rLevelR = Level;
	}
	else
	{
		const int Panning = (Voice.m_Panning + 0x7F) & 0xFF;
		rLevelL = Panning < 0x80 ? Level : Level * (256 - Panning) >> 7;
		rLevelR = Panning < 0x80 ? Level * Panning >> 7 : Level;
	}
}

// ----------------------------------------------------------------
// Function:	SetLine
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_PSM::SetLine(int Line)
{
	// Use an empty row where MLPR reads stale data
	m_CurLine = uint16(FMin(Line, int(m_NumLines)));
}

// ----------------------------------------------------------------
// Function:	RunScript
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_PSM::RunScript()
{
	const FModuleSong_PSM::LSubSong& SubSong = GetSong()->GetSubSong(m_iSubSong);
	bool bRestarted = false;

	for (int nOps = 0; nOps < MAX_SCRIPT_OPS; nOps++)
	{
		if (m_iLine >= SubSong.m_Lines.GetNum() || SubSong.m_Lines[m_iLine].m_Op == FModuleSong_PSM::OP_END)
		{
			// MASI stops the music at the end of the script and ALWAYS loop mode plays the sub song again
			if (m_pState->GetLoopMode() != FModuleLoopMode::ALWAYS || bRestarted)
				return false;

			m_pState->ResetSections();
			m_iLine = 0;
			bRestarted = true;
			continue;
		}

		const FModuleSong_PSM::LLine& Line = SubSong.m_Lines[m_iLine];
		const uint8* aArgs = Line.m_aArgs;

		// Section that starts in the middle of a sub song goes on at the section order from the first play op
		if (m_iSeekLine >= 0 && (Line.m_Op == FModuleSong_PSM::OP_PLAY || Line.m_Op == FModuleSong_PSM::OP_PLAY_RANGE))
		{
			m_iLine = FExchange(m_iSeekLine, -1);
			continue;
		}

		m_iLine++;

		switch (Line.m_Op)
		{
			case FModuleSong_PSM::OP_PLAY:
			case FModuleSong_PSM::OP_PLAY_RANGE:
				return RunPlayOp(Line);
			case FModuleSong_PSM::OP_JUMP_COUNT:
			case FModuleSong_PSM::OP_JUMP:
				m_iLine = aArgs[0] | aArgs[1] << 8;
				break;
			case FModuleSong_PSM::OP_CHANNEL_FLAGS:
				if (aArgs[0] < MAX_CHANNELS)
				{
					LChannelSetup& rSetup = m_aChannelSetup[aArgs[0]];
					rSetup.m_Flags = uint8((rSetup.m_Flags & ~CHANNEL_FLAG_NO_VOLUME) | aArgs[1]);
				}
				break;
			case FModuleSong_PSM::OP_SPEED:
				m_pState->SetSpeed(aArgs[0]);
				break;
			case FModuleSong_PSM::OP_TEMPO:
				m_pState->SetTempo(aArgs[0]);
				break;
			case FModuleSong_PSM::OP_SAMPLE_MAP:
			{
				uint16 iSample = uint16(aArgs[2] | aArgs[3] << 8);
				const uint16 Add = uint16(aArgs[4] | aArgs[5] << 8);

				for (int i = aArgs[0]; i < aArgs[1]; i++)
				{
					m_aSampleMap[i] = iSample;
					iSample = uint16(iSample + Add);
				}
				break;
			}
			case FModuleSong_PSM::OP_CHANNEL_PANNING:
				if (aArgs[0] < MAX_CHANNELS)
				{
					LChannelSetup& rSetup = m_aChannelSetup[aArgs[0]];
					rSetup.m_Panning = aArgs[1];
					rSetup.m_Flags = uint8((rSetup.m_Flags & ~(CHANNEL_FLAG_SURROUND | CHANNEL_FLAG_CENTRE)) | aArgs[2]);
				}
				break;
			case FModuleSong_PSM::OP_CHANNEL_VOLUME:
				if (aArgs[0] < MAX_CHANNELS)
					m_aChannelSetup[aArgs[0]].m_Volume = aArgs[1];
				break;
			default:
				break;
		}
	}

	return false;
}

// ----------------------------------------------------------------
// Function:	RunPlayOp
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_PSM::RunPlayOp(const FModuleSong_PSM::LLine& Line)
{
	if (!m_pState->SetOrder(Line.m_iOrder, 0))
		return false;

	m_NumLines = uint16(GetSong()->GetPattern(m_pState->GetPattern()).GetNumRows());

	if (Line.m_Op == FModuleSong_PSM::OP_PLAY_RANGE)
	{
		SetLine(Line.m_aArgs[4]);
		m_EndLine = FMin(uint16(Line.m_aArgs[5]), m_NumLines);
	}
	else
	{
		SetLine(0);
		m_EndLine = m_NumLines;
	}

	m_pState->SetRow(m_CurLine);

	return true;
}
