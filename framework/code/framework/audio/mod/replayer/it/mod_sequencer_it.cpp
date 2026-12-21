// ----------------------------------------------------------------
// File: mod_sequencer_it.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include "mod_sequencer_it.h"
#include "mod_channel_it.h"
#include "mod_virtualchannel_it.h"

// ----------------------------------------------------------------
// Function:	FModuleSequencer_IT
// Description:	N/A
// ----------------------------------------------------------------
FModuleSequencer_IT::FModuleSequencer_IT(const FModuleSong* pSong, FModuleState* pState)
	: FModuleSequencer(pState)
	, m_pSong(static_cast<const FModuleSong_IT*>(pSong))
{
	F_ASSERT(pSong->IsTracker(FModuleTracker::IMPULSE_TRACKER));
	m_GlobalVolume = uint8(pSong->GetInitialGlobalVolume());

	// MIDI configuration of the song or the default of IT2
	const FArray<char>& MIDIConfiguration = GetSong()->GetMIDIConfiguration();
	if (MIDIConfiguration.GetNum() == MIDI_CONFIGURATION_SIZE)
		FMemory::Copy(m_aMIDIConfiguration, MIDIConfiguration.GetPtr(), sizeof(m_aMIDIConfiguration));
	else
		SetDefaultMIDIConfiguration();

	// Slave i plays the notes of host channel i in sample mode
	const int nSlaves = IsInstrumentMode() ? F_MOD_MAX_VIRTUAL_CHANNELS : pSong->GetNumChannels();
	for (int i = 0; i < nSlaves; i++)
	{
		FModuleVirtualChannel_IT* pSlave = new FModuleVirtualChannel_IT(this);
		pSlave->Initialize(pSong, i, i < pSong->GetNumChannels() ? i : 0);
		m_Slaves.PushBack(FUniquePtr<FModuleVirtualChannel_IT>(pSlave));
	}

	// IT2 resets filters at startup and sends the tick macro on every tick
	ResetFilters();

	FModuleVirtualChannel_IT* pFirstSlave = m_Slaves.IsEmpty() ? nullptr : m_Slaves[0].GetPtr();
	SendMIDIMacro(nullptr, pFirstSlave, MIDI_COMMAND_START);
	SendMIDIMacro(nullptr, pFirstSlave, MIDI_COMMAND_TICK);
}

// ----------------------------------------------------------------
// Function:	~FModuleSequencer_IT
// Description:	N/A
// ----------------------------------------------------------------
FModuleSequencer_IT::~FModuleSequencer_IT() = default;

// ----------------------------------------------------------------
// Function:	CreateChannel
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel* FModuleSequencer_IT::CreateChannel()
{
	FModuleChannel_IT* pHost = new FModuleChannel_IT(this, m_Hosts.GetNum());
	m_Hosts.PushBack(pHost);

	return pHost;
}

// ----------------------------------------------------------------
// Function:	CollectVirtualChannels
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_IT::CollectVirtualChannels(const FArray<FModuleChannel*>&, FArray<FModuleVirtualChannel*>& rVirtualChannels)
{
	rVirtualChannels.SetNum(m_Slaves.GetNum());
	for (int i = 0; i < m_Slaves.GetNum(); i++)
		rVirtualChannels[i] = m_Slaves[i].GetPtr();
}

// ----------------------------------------------------------------
// Function:	SetStartOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_IT::SetStartOrder(int iOrder)
{
	iOrder = FindOrder(iOrder);
	if (iOrder < 0 || !m_pState->SetOrder(iOrder, 0))
		return false;

	// Order search starts after the order
	m_ProcessOrder = uint16(iOrder - 1);

	return true;
}

// ----------------------------------------------------------------
// Function:	ResetRow
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_IT::ResetRow()
{
	uint16 NewRow = uint16(m_ProcessRow + 1);
	if (NewRow >= m_NumberOfRows)
	{
		// End of the order list ends the song or the section when looping is disabled
		const int iOrder = FindOrder(uint16(m_ProcessOrder + 1), !m_pState->IsLoopingDisabled());
		if (iOrder < 0 || !m_pState->SetOrder(iOrder, 0))
		{
			m_bEndOfSong = true;
			m_pState->SetRow(GetSong()->GetPattern(m_pState->GetPattern()).GetNumRows());

			return true;
		}

		m_ProcessOrder = uint16(iOrder);
		NewRow = m_BreakRow;
		m_BreakRow = 0;
	}

	m_ProcessRow = NewRow;
	m_bPatternLooping = false;
	m_bRowDelayOn = false;

	if (m_pState->GetPattern() != m_DecodeExpectedPattern || ++m_DecodeExpectedRow != m_ProcessRow)
		SkipToRow();

	m_CurrentRow = m_ProcessRow;
	m_pState->SetRow(m_ProcessRow);

	return true;
}

// ----------------------------------------------------------------
// Function:	SetNextOrder
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_IT::SetNextOrder()
{
	F_ASSERT(m_bEndOfSong);

	return false;
}

// ----------------------------------------------------------------
// Function:	ProcessVirtualChannels
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_IT::ProcessVirtualChannels()
{
	// Samples per tick at the mix rate
	const int nMixSamples = (MIX_FREQUENCY * 2 + MIX_FREQUENCY / 2) / m_pState->GetTempo();
	const bool bInstrumentMode = IsInstrumentMode();

	for (FModuleVirtualChannel_IT* pSlave : m_Slaves)
	{
		if (bInstrumentMode)
			pSlave->UpdateInstrument();
		else
			pSlave->UpdateSample();

		pSlave->UpdateMixer(nMixSamples);
	}

	// Start of the next tick with the host of the first slave
	if (!m_Slaves.IsEmpty())
	{
		FModuleVirtualChannel_IT* pFirstSlave = m_Slaves[0].GetPtr();
		SendMIDIMacro(pFirstSlave->GetHost(), pFirstSlave, MIDI_COMMAND_TICK);
	}

	for (FModuleVirtualChannel_IT* pSlave : m_Slaves)
		pSlave->RestoreTickValues();
}

// ----------------------------------------------------------------
// Function:	SetGlobalVolume
// Description:	RecalculateAllVolumes in IT
// ----------------------------------------------------------------
void FModuleSequencer_IT::SetGlobalVolume(int GlobalVolume)
{
	m_GlobalVolume = uint8(GlobalVolume);

	for (FModuleVirtualChannel_IT* pSlave : m_Slaves)
		pSlave->RecalculateVolume();
}

// ----------------------------------------------------------------
// Function:	SetPatternJump
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_IT::SetPatternJump(int iOrder)
{
	// Order search starts after the order
	m_ProcessOrder = uint16(iOrder - 1);
	m_ProcessRow = 0xFFFE;
}

// ----------------------------------------------------------------
// Function:	SetPatternBreak
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_IT::SetPatternBreak(int Row)
{
	if (!m_bPatternLooping)
	{
		m_BreakRow = uint16(Row);
		m_ProcessRow = 0xFFFE;
	}
}

// ----------------------------------------------------------------
// Function:	SetPatternRepeatPos
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_IT::SetPatternRepeatPos(int Row)
{
	m_ProcessRow = uint16(Row - 1);
	m_bPatternLooping = true;
}

// ----------------------------------------------------------------
// Function:	SetPatternDelay
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_IT::SetPatternDelay(int Delay)
{
	if (!m_bRowDelayOn)
	{
		m_PatternDelay = Delay;
		m_bRowDelayOn = true;
	}
}

// ----------------------------------------------------------------
// Function:	SendMIDIMacro
// Description:	MIDITranslate in IT
// ----------------------------------------------------------------
void FModuleSequencer_IT::SendMIDIMacro(const FModuleChannel_IT* pHost, FModuleVirtualChannel_IT* pSlave, int Input)
{
	const uint8 CmdValue = pHost != nullptr ? pHost->m_CmdValue : 0;
	const uint8 Offset = pHost != nullptr ? pHost->m_EffectMem_O : 0;
	uint8 MIDIData = 0;
	int nChars = 0;

	for (;;)
	{
		// Macro of 32 characters runs on into the next one
		int Byte = Input < MIDI_CONFIGURATION_SIZE ? uint8(m_aMIDIConfiguration[Input++]) : 0;

		if (Byte == 0)
		{
			if (nChars > 0)
				SendMIDIByte(pHost, pSlave, MIDIData);

			break;
		}

		// IT2 starts a new byte after a space
		if (Byte == ' ')
		{
			if (nChars > 0)
			{
				SendMIDIByte(pHost, pSlave, MIDIData);
				MIDIData = 0;
				nChars = 0;
			}

			continue;
		}

		// Hex digits
		Byte -= '0';
		if (Byte < 0)
			continue;

		if (Byte > 9)
		{
			Byte -= 'A' - '0';
			if (Byte < 0)
				continue;

			if (Byte <= 'F' - 'A')
				Byte += 10;
			else
				Byte = -1;
		}

		if (Byte >= 0)
		{
			MIDIData = uint8((MIDIData << 4) | Byte);
			if (++nChars >= 2)
			{
				SendMIDIByte(pHost, pSlave, MIDIData);
				MIDIData = 0;
				nChars = 0;
			}

			continue;
		}

		// Letters
		const int Letter = int(uint8(m_aMIDIConfiguration[Input - 1])) - 'a';
		if (Letter < 0 || Letter > 'z' - 'a')
			continue;

		// Sample MIDI channel 0 maps to digit F
		if (Letter == 'c' - 'a')
		{
			if (pSlave == nullptr)
				continue;

			MIDIData = uint8((MIDIData << 4) | 0x0F);
			if (++nChars >= 2)
			{
				SendMIDIByte(pHost, pSlave, MIDIData);
				MIDIData = 0;
				nChars = 0;
			}

			continue;
		}

		if (nChars > 0)
		{
			SendMIDIByte(pHost, pSlave, MIDIData);
			nChars = 0;
		}

		int Value;
		if (Letter == 'z' - 'a')
		{
			Value = CmdValue;
		}
		else if (Letter == 'o' - 'a')
		{
			Value = Offset;
		}
		else if (pSlave == nullptr)
		{
			// IT2 keeps the value of the sample offset as the start of the next byte
			MIDIData = Offset;
			continue;
		}
		else
		{
			Value = pSlave->GetMacroValue(Letter + 'a', m_GlobalVolume);
		}

		if (Value >= 0)
			SendMIDIByte(pHost, pSlave, uint8(Value));

		MIDIData = 0;
	}
}

// ----------------------------------------------------------------
// Function:	GenerateRandom
// Description:	N/A
// ----------------------------------------------------------------
uint8 FModuleSequencer_IT::GenerateRandom()
{
	uint16 r1 = m_RandomSeed1;
	uint16 r2 = m_RandomSeed2;
	uint16 r3 = m_RandomSeed2;
	uint16 r4 = m_RandomSeed2;

	r1 = uint16(r1 + r2);
	r1 = uint16((r1 << (r3 & 15)) | (r1 >> ((16 - r3) & 15)));
	r1 ^= r4;
	r3 = uint16((r3 >> 8) | (r3 << 8));
	r2 = uint16(r2 + r3);
	r4 = uint16(r4 + r2);
	r3 = uint16(r3 + r1);
	r1 = uint16(r1 - (r4 + (r2 & 1)));

	m_RandomSeed2 = r4;
	m_RandomSeed1 = r1;

	return uint8(r1);
}

// ----------------------------------------------------------------
// Function:	SetFilter
// Description:	SetFilterCutoff and SetFilterResonance in IT
// ----------------------------------------------------------------
void FModuleSequencer_IT::SetFilter(const FModuleChannel_IT* pHost, FModuleVirtualChannel_IT* pSlave, int Type, int Value)
{
	SendMIDIByte(pHost, pSlave, 0xF0);
	SendMIDIByte(pHost, pSlave, 0xF0);
	SendMIDIByte(pHost, pSlave, uint8(Type));
	SendMIDIByte(pHost, pSlave, uint8(Value));
}

// ----------------------------------------------------------------
// Function:	IsInstrumentMode
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSequencer_IT::IsInstrumentMode() const
{
	return GetSong()->HasFlag(FModuleChannel_IT::SONG_FLAG_INSTRUMENT_MODE);
}

// ----------------------------------------------------------------
// Function:	FindOrder
// Description:	N/A
// ----------------------------------------------------------------
int FModuleSequencer_IT::FindOrder(int iOrder, bool bWrap) const
{
	// IT2 wraps once and stops
	bool bWrapped = !bWrap;

	for (;;)
	{
		const int iPattern = iOrder < F_MOD_MAX_ORDERS ? GetSong()->GetOrder(iOrder) : 0xFF;
		if (iPattern < MAX_PATTERNS)
			return iOrder;

		if (iPattern == ORDER_SEPARATOR)
		{
			iOrder++;
		}
		else
		{
			if (bWrapped)
				return -1;

			bWrapped = true;
			iOrder = 0;
		}
	}
}

// ----------------------------------------------------------------
// Function:	SkipToRow
// Description:	UpdateGOTONote in IT
// ----------------------------------------------------------------
void FModuleSequencer_IT::SkipToRow()
{
	const int iPattern = m_pState->GetPattern();
	const FModulePattern& Pattern = GetSong()->GetPattern(iPattern);

	m_NumberOfRows = uint16(Pattern.GetNumRows());
	if (m_ProcessRow >= m_NumberOfRows)
		m_ProcessRow = 0;

	m_DecodeExpectedPattern = uint16(iPattern);
	m_DecodeExpectedRow = m_ProcessRow;

	const int nChannels = m_Hosts.GetNum();

	for (int Row = 0; Row < m_ProcessRow; Row++)
	{
		for (int i = 0; i < nChannels; i++)
		{
			const FModuleNote& Note = Pattern.GetNote(Row * nChannels + i);
			if (Note.HasMask(FModuleNote::MASK_PRESENT))
				m_Hosts[i]->SkipNote(Note);
		}
	}
}

// ----------------------------------------------------------------
// Function:	SendMIDIByte
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_IT::SendMIDIByte(const FModuleChannel_IT* pHost, FModuleVirtualChannel_IT* pSlave, uint8 Data)
{
	// Status byte is not sent again
	if (Data >= 0x80 && Data < 0xF0)
	{
		if (Data == m_LastMIDIByte)
			return;

		m_LastMIDIByte = Data;
	}

	// IT SendUARTOut uses F0 F0 xx yy for filter commands
	if (m_MIDIInterpretState < 2)
	{
		// IT2 only resets the filters for FA, FC or FF outside of a command
		if (Data == 0xF0)
		{
			m_MIDIInterpretState++;
		}
		else
		{
			if (m_MIDIInterpretState == 0 && (Data == 0xFA || Data == 0xFC || Data == 0xFF))
				ResetFilters();

			m_MIDIInterpretState = 0;
		}
	}
	else if (m_MIDIInterpretState == 2)
	{
		// 0 for cutoff and 1 for resonance
		if (Data < 2)
		{
			m_MIDIInterpretType = Data;
			m_MIDIInterpretState++;
		}
		else
		{
			m_MIDIInterpretState = 0;
		}
	}
	else
	{
		// Macro without a host channel sets the filter of channel 0
		if (Data <= 0x7F)
		{
			const int iHost = pHost != nullptr ? pHost->GetChannel() : 0;
			m_aFilterParameters[(m_MIDIInterpretType * F_MOD_MAX_CHANNELS + iHost) & 127] = Data;

			if (pSlave != nullptr)
				pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_UPDATE_MIXER_VOLUME;
		}

		m_MIDIInterpretState = 0;
	}
}

// ----------------------------------------------------------------
// Function:	ResetFilters
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_IT::ResetFilters()
{
	FMemory::Fill(m_aFilterParameters, F_MOD_MAX_CHANNELS, 127);
	FMemory::Fill(m_aFilterParameters + F_MOD_MAX_CHANNELS, F_MOD_MAX_CHANNELS, 0);
}

// ----------------------------------------------------------------
// Function:	SetDefaultMIDIConfiguration
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSequencer_IT::SetDefaultMIDIConfiguration()
{
	// Macros are padded with zeroes
	FMemory::Zero(m_aMIDIConfiguration);

	// Start, stop, tick, note on, note off, volume, pan, bank and program
	constexpr const char* COMMANDS[9] = { "FF", "FC", "", "9c n v", "9c n 0", "", "", "Bc 0 a 20 b", "Cc p" };
	for (int i = 0; i < 9; i++)
	{
		for (int j = 0; COMMANDS[i][j] != 0; j++)
			m_aMIDIConfiguration[i * 32 + j] = COMMANDS[i][j];
	}

	// SF0 sets the cutoff to z and Z80 - Z8F the resonance to 0 - 78
	FMemory::Copy(m_aMIDIConfiguration + MIDI_MACRO_SFX, "F0F000z", 7);

	constexpr char HEX_DIGITS[] = "0123456789ABCDEF";
	for (int i = 0; i < 16; i++)
	{
		char* pMacro = m_aMIDIConfiguration + MIDI_MACRO_ZXX + i * 32;
		FMemory::Copy(pMacro, "F0F001", 6);
		pMacro[6] = HEX_DIGITS[(i * 8) >> 4];
		pMacro[7] = HEX_DIGITS[(i * 8) & 15];
	}
}
