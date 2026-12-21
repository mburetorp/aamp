// ----------------------------------------------------------------
// File: mod_load_stm.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/memory/memory.h>
#include <framework/base/container/array.h>
#include <framework/base/io/stream.h>
#include <framework/audio/mod/replayer/mod_load.h>
#include <framework/audio/mod/replayer/mod_util.h>
#include "mod_song_st2.h"
#include "mod_channel_st2.h"

// STM constants
constexpr uint32 STM_HEADER_SIZE			= 48;
constexpr uint32 STM_SAMPLE_HEADER_SIZE		= 32;
constexpr uint8 STM_ORDER_STOP				= 98;
constexpr uint8 STM_ORDER_LOOP				= 99;

// Packed cells
constexpr uint8 STM_CELL_ZERO				= 0xFB;		// All bytes 0
constexpr uint8 STM_CELL_EMPTY				= 0xFC;
constexpr uint8 STM_CELL_NOTE_OFF			= 0xFD;

// ----------------------------------------------------------------
// Struct:		STM_PatternWarnings
// Description:	N/A
// ----------------------------------------------------------------
struct STM_PatternWarnings
{
	int m_nInvalidNotes = 0;				// Notes without a period
	int m_nHighNotes = 0;					// Notes above octave 4
	bool m_bTruncated = false;
};

// ----------------------------------------------------------------
// Function:	STM_Read16
// Description:	N/A
// ----------------------------------------------------------------
static uint16 STM_Read16(const uint8* pData)
{
	return uint16(pData[0] | pData[1] << 8);
}

// ----------------------------------------------------------------
// Function:	STM_ReadName
// Description:	N/A
// ----------------------------------------------------------------
static FString STM_ReadName(const uint8* pName, const int MaxLength)
{
	int Length = 0;
	while (Length < MaxLength && pName[Length] != 0)
		Length++;

	FString Name(reinterpret_cast<const char*>(pName), Length);
	Name.Trim();

	return Name;
}

// ----------------------------------------------------------------
// Function:	STM_ConvertTempo
// Description:	N/A
// ----------------------------------------------------------------
static uint8 STM_ConvertTempo(const uint8 Tempo, const int Version)
{
	// Versions before 2.21 use decimal tempo
	return Version < 221 ? uint8((Tempo / 10 << 4) + Tempo % 10) : Tempo;
}

// ----------------------------------------------------------------
// Function:	STM_LoadPattern
// Description:	N/A
// ----------------------------------------------------------------
static void STM_LoadPattern(const uint8* pFile, const uint32 FileSize, uint32& rPos, const int Version, FModulePattern& rPattern, STM_PatternWarnings& rWarnings)
{
	FArray<FModuleNote> Notes;

	for (int i = 0; i < FModuleSong_ST2::NUM_ROWS * FModuleSong_ST2::NUM_CHANNELS; i++)
	{
		if (rPos >= FileSize)
		{
			rWarnings.m_bTruncated = true;
			break;
		}

		uint8 aCell[4] = { FModuleChannel_ST2::NOTE_NONE, 0x01, 0x80, 0x00 };
		const uint8 Code = pFile[rPos++];

		if (Code == STM_CELL_ZERO)
		{
			FMemory::Zero(aCell, sizeof(aCell));
		}
		else if (Code == STM_CELL_NOTE_OFF)
		{
			aCell[0] = FModuleChannel_ST2::NOTE_OFF;
		}
		else if (Code != STM_CELL_EMPTY)
		{
			if (FileSize - rPos < 3)
			{
				rWarnings.m_bTruncated = true;
				rPos = FileSize;
				break;
			}

			aCell[0] = Code;
			FMemory::Copy(aCell + 1, pFile + rPos, 3);
			rPos += 3;
		}

		const uint8 Note = aCell[0];
		const uint8 iSample = aCell[1] >> 3;
		const uint8 Volume = uint8((aCell[1] & 7) | (aCell[2] >> 1 & 0x78));
		const uint8 Effect = aCell[2] & 0xF;
		uint8 Param = aCell[3];

		if (Effect == FModuleChannel_ST2::EFFECT_SET_TEMPO)
			Param = STM_ConvertTempo(Param, Version);

		FModuleNote Event;
		Event.m_Index = uint16(i);

		if (Note == FModuleChannel_ST2::NOTE_OFF)
		{
			Event.m_NoteNumber = F_MOD_NOTE_CUT;
			Event.m_Mask |= FModuleNote::MASK_NOTE;
		}
		else if (Note != FModuleChannel_ST2::NOTE_NONE)
		{
			// Missing periods select the highest note even if it lacks a period
			const int Octave = Note >> 4;
			if ((Note & 0xF) >= 12 || Octave * 12 >= F_MOD_MAX_NOTES)
			{
				Event.m_NoteNumber = sint8(F_MOD_MAX_NOTES - 1);
				rWarnings.m_nInvalidNotes++;
			}
			else
			{
				Event.m_NoteNumber = sint8(Octave * 12 + (Note & 0xF));
				if (Octave > 4)
					rWarnings.m_nHighNotes++;
			}

			Event.m_Mask |= FModuleNote::MASK_NOTE;
		}

		if (iSample != 0)
		{
			Event.m_iInstrument = iSample;
			Event.m_Mask |= FModuleNote::MASK_INSTRUMENT;
		}

		if (Volume != FModuleChannel_ST2::NO_VOLUME)
		{
			Event.m_VolumeColumn = Volume;
			Event.m_Mask |= FModuleNote::MASK_VOLUME_COLUMN;
		}

		if (Effect != 0)
		{
			Event.m_Effect = Effect;
			Event.m_EffectParam = Param;
			Event.m_Mask |= FModuleNote::MASK_EFFECT;
		}

		if (Event.m_Mask != 0)
		{
			Event.m_Mask |= FModuleNote::MASK_PRESENT;
			Notes.PushBack(Event);
		}
	}

	rPattern.Construct(Notes, FModuleSong_ST2::NUM_ROWS);
}

// ----------------------------------------------------------------
// Function:	LoadSTM
// Description:	Loads a module of Scream Tracker 2
// ----------------------------------------------------------------
bool FModuleSongLoader::LoadSTM(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences&, FModuleInfo* pModuleInfo)
{
	FArray<uint8> File;
	File.SetNum(int(rStream.GetSize() - rStream.GetPosition()));
	F_MOD_HANDLE_IO(rStream.Read(File.GetPtr(), File.GetNum()) == File.GetNum());

	const uint8* pFile = File.GetPtr();
	const uint32 FileSize = uint32(File.GetNum());

	// 1Ah after the tracker name is not checked, as in ST2
	if (FileSize < STM_HEADER_SIZE + FModuleSong_ST2::MAX_SAMPLES * STM_SAMPLE_HEADER_SIZE)
	{
		FLog::Error("STM: Header is truncated");
		return false;
	}

	const uint8 Type = pFile[29];
	const int Version = pFile[30] * 100 + pFile[31];
	const int nPatterns = pFile[33];
	const int nOrderSlots = Version == 200 ? 64 : 128;
	const uint32 OrderOffset = STM_HEADER_SIZE + FModuleSong_ST2::MAX_SAMPLES * STM_SAMPLE_HEADER_SIZE;

	// Check limits
	if (Type != 2)
	{
		FLog::Error("STM: File type %i, only modules (2) have samples", Type);
		return false;
	}
	if (Version != 200 && Version != 210 && Version != 220 && Version != 221)
	{
		FLog::Error("STM: Version %i.%.2i, supported are 2.00 - 2.21", pFile[30], pFile[31]);
		return false;
	}
	if (nPatterns > FModuleSong_ST2::MAX_PATTERNS)
	{
		FLog::Error("STM: %i patterns, max is %i", nPatterns, FModuleSong_ST2::MAX_PATTERNS);
		return false;
	}
	if (FileSize - OrderOffset < uint32(nOrderSlots))
	{
		FLog::Error("STM: Order list is truncated");
		return false;
	}

	FModuleSong_ST2& rSong = Create<FModuleSong_ST2>(rResult);

	// Read orders until 98 or 99 and wrap pattern numbers at 64
	int nOrders = 0;
	int nPlayedPatterns = nPatterns;
	{
		while (nOrders < nOrderSlots && pFile[OrderOffset + nOrders] != STM_ORDER_STOP && pFile[OrderOffset + nOrders] != STM_ORDER_LOOP)
		{
			const uint8 iPattern = pFile[OrderOffset + nOrders] & (FModuleSong_ST2::MAX_PATTERNS - 1);
			rSong.m_aOrders[nOrders] = iPattern;
			nPlayedPatterns = FMax(nPlayedPatterns, iPattern + 1);
			nOrders++;
		}

		rSong.m_bEndStop = nOrders < nOrderSlots && pFile[OrderOffset + nOrders] == STM_ORDER_STOP;

		if (nOrders == 0)
		{
			FLog::Error("STM: No orders");
			return false;
		}
	}

	// Load patterns and leave missing patterns empty
	{
		rSong.AllocatePatterns(nPlayedPatterns, nPatterns);

		STM_PatternWarnings Warnings;
		uint32 Pos = OrderOffset + nOrderSlots;
		for (int i = 0; i < nPatterns; i++)
			STM_LoadPattern(pFile, FileSize, Pos, Version, rSong.m_Patterns[i], Warnings);

		for (int i = nPatterns; i < nPlayedPatterns; i++)
			rSong.m_Patterns[i].ConstructEmpty(FModuleSong_ST2::NUM_ROWS);

		if (nPlayedPatterns > nPatterns)
			FLog::Warning("STM: Orders play patterns up to %i of %i, the missing patterns are empty", nPlayedPatterns - 1, nPatterns);
		if (Warnings.m_bTruncated)
			FLog::Warning("STM: Pattern data is truncated");
		if (Warnings.m_nInvalidNotes > 0)
			FLog::Warning("STM: %i notes out of range play no pitch", Warnings.m_nInvalidNotes);
		if (Warnings.m_nHighNotes > 0)
			FLog::Warning("STM: %i notes above octave 4 read past the period table", Warnings.m_nHighNotes);
	}

	// Load samples only when length and volume are nonzero as in ST2
	{
		rSong.AllocateInstruments<FModuleInstrument>(FModuleSong_ST2::MAX_SAMPLES);

		if (pModuleInfo)
			pModuleInfo->m_InstrumentNames.SetNum(FModuleSong_ST2::MAX_SAMPLES);

		bool bTruncated = false;
		bool bInvalidLoop = false;

		for (int i = 0; i < FModuleSong_ST2::MAX_SAMPLES; i++)
		{
			const uint8* pHeader = pFile + STM_HEADER_SIZE + i * STM_SAMPLE_HEADER_SIZE;
			const uint32 DataOffset = uint32(STM_Read16(pHeader + 14)) << 4;
			const uint16 Length = STM_Read16(pHeader + 16);
			const uint16 LoopStart = STM_Read16(pHeader + 18);
			uint16 LoopEnd = STM_Read16(pHeader + 20);
			const uint8 Volume = pHeader[22];

			if (pModuleInfo)
				pModuleInfo->m_InstrumentNames[i] = STM_ReadName(pHeader, 12);

			// Loop end of 0 or FFFFh is no loop and a loop end past the data is clamped
			FModuleSong_ST2::LSampleHeader& rHeader = rSong.m_aSampleHeaders[i];
			rHeader.m_C2Frequency = STM_Read16(pHeader + 24);
			rHeader.m_Volume = Volume;
			rHeader.m_LoopEnd = Length;

			if (LoopEnd != 0 && LoopEnd != FModuleSong_ST2::NO_LOOP)
			{
				if (LoopEnd > Length)
				{
					LoopEnd = Length;
					bInvalidLoop = true;
				}

				rHeader.m_LoopStart = LoopStart;
				rHeader.m_LoopEnd = LoopEnd;
			}

			FModuleInstrument& rInstrument = *rSong.m_Instruments[i];
			rInstrument.AllocateSamples(rSong.m_Samples, 1);

			FModuleSample& rSample = rInstrument.GetSample(0);
			rSample.m_Volume = uint8(FMin(Volume, FModuleChannel_ST2::MAX_VOLUME));
			rSample.m_Panning = 128;

			if (Length == 0 || Volume == 0)
				continue;

			// ST2 plays nothing after a loop of no length
			rSample.m_nSamples = rHeader.m_LoopEnd;
			if (rHeader.m_LoopStart < rHeader.m_LoopEnd)
			{
				rSample.m_LoopMode = FModuleWaveform::LLoopMode::FORWARD;
				rSample.m_LoopStart = rHeader.m_LoopStart;
				rSample.m_LoopEnd = rHeader.m_LoopEnd;
			}
			else if (rHeader.m_LoopStart != FModuleSong_ST2::NO_LOOP)
			{
				bInvalidLoop = true;
			}

			// Data missing at the end of the file is silent
			const uint32 nRead = DataOffset < FileSize ? FMin(uint32(rSample.m_nSamples), FileSize - DataOffset) : 0;
			if (nRead < uint32(rSample.m_nSamples))
				bTruncated = true;

			FArray<int8> SampleData;
			SampleData.SetNum(rSample.m_nSamples);
			SampleData.SetMemoryZero();
			if (nRead > 0)
				FMemory::Copy(SampleData.GetPtr(), pFile + DataOffset, nRead);

			rSample.m_Waveform.Allocate(SampleData.GetPtr(), uint(rSample.m_nSamples));
			rSample.m_bValid = true;
			rInstrument.m_bValid = true;
		}

		if (bTruncated)
			FLog::Warning("STM: Sample data is truncated");
		if (bInvalidLoop)
			FLog::Warning("STM: Loops past the sample or of no length, which play to the end");
	}

	// Initialize
	const uint8 Tempo = STM_ConvertTempo(pFile[32], Version);
	const int TickRate = FModuleSequencer_ST2::GetTickRate(Tempo);
	rSong.m_TempoByte = Tempo;
	rSong.m_bLoaded = true;
	rSong.m_nOrders = uint16(nOrders);
	rSong.m_nChannels = FModuleSong_ST2::NUM_CHANNELS;
	rSong.m_InitialSpeed = uint8(FMax(Tempo >> 4, 1));
	rSong.m_InitialTempo = uint16(TickRate * 5 / 2);
	rSong.m_InitialGlobalVolume = Version > 210 ? pFile[34] : 64;
	rSong.m_iRestartPosition = 0;

	for (int i = 0; i < FModuleSong_ST2::NUM_CHANNELS; i++)
		rSong.m_aInitialPanning[i] = 128;

	// Module info
	if (pModuleInfo)
	{
		pModuleInfo->m_Name = STM_ReadName(pFile, 20);
		pModuleInfo->m_Format = "STM (Scream Tracker 2)";

		// BMOD2STM converts MOD modules and names itself in the header
		if (FMemory::Compare(pFile + 20, "BMOD2STM", 8) == 0)
			pModuleInfo->m_TrackerName = "BMOD2STM";
		else
			pModuleInfo->m_TrackerName = FStringFormat("Scream Tracker %i.%.2i", pFile[30], pFile[31]);
	}

	return true;
}
