// ----------------------------------------------------------------
// File: mod_load_ptm.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/memory/memory.h>
#include <framework/base/container/array.h>
#include <framework/base/io/stream.h>
#include <framework/audio/mod/replayer/mod_load.h>
#include <framework/audio/mod/replayer/mod_util.h>
#include "mod_song_poly.h"
#include "mod_channel_poly.h"

// PTM constants
constexpr int PTM_HEADER_SIZE				= 0x260;
constexpr int PTM_INSTRUMENT_SIZE			= 0x50;
constexpr int PTM_SONG_NAME_LENGTH			= 28;
constexpr int PTM_SAMPLE_NAME_LENGTH		= 28;
constexpr int PTM_MAX_ORDERS				= 256;
constexpr uint8 PTM_MAX_NOTE				= 120;
constexpr uint8 PTM_NO_VOLUME				= 0x80;
constexpr uint16 PTM_VERSION_RAW_SAMPLES	= 0x0202;

// PTM pattern cell flags
enum
{
	PTM_CELL_CHANNEL						= 0x1F,
	PTM_CELL_NOTE							= F_BIT(5),
	PTM_CELL_EFFECT							= F_BIT(6),
	PTM_CELL_VOLUME							= F_BIT(7),
};

// ----------------------------------------------------------------
// Function:	PTM_Read16
// Description:	N/A
// ----------------------------------------------------------------
static uint16 PTM_Read16(const uint8* p)
{
	return uint16(p[0] | p[1] << 8);
}

// ----------------------------------------------------------------
// Function:	PTM_Read32
// Description:	N/A
// ----------------------------------------------------------------
static uint32 PTM_Read32(const uint8* p)
{
	return uint32(p[0]) | uint32(p[1]) << 8 | uint32(p[2]) << 16 | uint32(p[3]) << 24;
}

// ----------------------------------------------------------------
// Function:	PTM_ReadName
// Description:	N/A
// ----------------------------------------------------------------
static FString PTM_ReadName(const uint8* p, const int MaxLength)
{
	int Length = 0;
	while (Length < MaxLength && p[Length] != 0)
		Length++;

	FString Name(reinterpret_cast<const char*>(p), Length);
	Name.Trim();

	return Name;
}

// ----------------------------------------------------------------
// Function:	PTM_LoadPattern
// Description:	N/A
// ----------------------------------------------------------------
static void PTM_LoadPattern(const FArray<uint8>& File, uint32 Pos, const int nChannels, FModulePattern& rPattern, int& rnBadNotes, int& rnBadChannels, bool& rbReverse)
{
	const uint8* pFile = File.GetPtr();
	const uint32 FileSize = uint32(File.GetNum());

	FArray<FModuleNote> Cells;
	Cells.SetNum(FModuleSong_Poly::NUM_ROWS * nChannels);
	for (int i = 0; i < Cells.GetNum(); i++)
		Cells[i].m_Index = uint16(i);

	int Row = 0;
	while (Row < FModuleSong_Poly::NUM_ROWS && Pos < FileSize)
	{
		const uint8 Flags = pFile[Pos++];
		if (Flags == 0)
		{
			Row++;
			continue;
		}

		const int iChannel = Flags & PTM_CELL_CHANNEL;
		const uint32 Size = (Flags & PTM_CELL_NOTE ? 2 : 0) + (Flags & PTM_CELL_EFFECT ? 2 : 0) + (Flags & PTM_CELL_VOLUME ? 1 : 0);
		if (Pos + Size > FileSize)
			break;

		// Events past the channels are ignored
		FModuleNote Dummy;
		const bool bValid = iChannel < nChannels;
		if (!bValid)
			rnBadChannels++;
		FModuleNote& rNote = bValid ? Cells[Row * nChannels + iChannel] : Dummy;

		if (Flags & PTM_CELL_NOTE)
		{
			const uint8 Note = pFile[Pos];
			const uint8 iInstrument = pFile[Pos + 1];
			Pos += 2;

			if (Note == FModuleChannel_Poly::NOTE_OFF)
				rNote.m_NoteNumber = F_MOD_NOTE_KEY_OFF;
			else if (Note > 0 && Note <= PTM_MAX_NOTE)
				rNote.m_NoteNumber = sint8(Note - 1);
			else if (Note != 0)
				rnBadNotes++;

			rNote.m_iInstrument = int16(iInstrument - 1);
		}

		if (Flags & PTM_CELL_EFFECT)
		{
			uint8 Effect = pFile[Pos];
			uint8 Param = pFile[Pos + 1];
			Pos += 2;

			// Convert E1x, E2x, EAx and EBx to 1Fx, 2Fx, AxF and AFx
			if (Effect == FModuleChannel_Poly::EFFECT_EXTENDED)
			{
				switch (Param >> 4)
				{
					case FModuleChannel_Poly::EXTENDED_FINE_PORTA_UP:
						Effect = FModuleChannel_Poly::EFFECT_PORTA_UP;
						Param = uint8(0xF0 | (Param & 0xF));
						break;
					case FModuleChannel_Poly::EXTENDED_FINE_PORTA_DOWN:
						Effect = FModuleChannel_Poly::EFFECT_PORTA_DOWN;
						Param = uint8(0xF0 | (Param & 0xF));
						break;
					case FModuleChannel_Poly::EXTENDED_FINE_VOLUME_UP:
						Effect = FModuleChannel_Poly::EFFECT_VOLUME_SLIDE;
						Param = uint8(Param << 4 | 0xF);
						break;
					case FModuleChannel_Poly::EXTENDED_FINE_VOLUME_DOWN:
						Effect = FModuleChannel_Poly::EFFECT_VOLUME_SLIDE;
						Param = uint8(0xF0 | (Param & 0xF));
						break;
				}
			}

			if (Effect == FModuleChannel_Poly::EFFECT_REVERSE_OFFSET)
				rbReverse = true;

			rNote.m_Effect = Effect;
			rNote.m_EffectParam = Param;
		}

		if (Flags & PTM_CELL_VOLUME)
		{
			// Volume from 80h is none and one above 64 plays 64
			const uint8 Volume = pFile[Pos++];
			rNote.m_VolumeColumn = Volume < PTM_NO_VOLUME ? uint8(FMin(Volume, FModuleChannel_Poly::MAX_VOLUME) + 1) : 0;
		}
	}

	FArray<FModuleNote> Notes;
	for (const FModuleNote& Note : Cells)
	{
		if (!Note.IsEmpty())
			Notes.PushBack(Note);
	}

	rPattern.Construct(Notes, FModuleSong_Poly::NUM_ROWS);
}

// ----------------------------------------------------------------
// Function:	PTM_LoadSample
// Description:	N/A
// ----------------------------------------------------------------
static void PTM_LoadSample(const FArray<uint8>& File, const uint8* pInstrument, FModuleSong_Poly::LInstrumentHeader& rHeader, FModuleInstrument& rInstrument,
	FArray<FUniquePtr<FModuleSample>>& rSamples, const bool bDelta, const bool bReverse, bool& rbTruncated)
{
	rHeader.m_Type = pInstrument[0];
	rHeader.m_Volume = pInstrument[13];
	rHeader.m_C4Speed = PTM_Read16(pInstrument + 14);
	const uint32 FileOffset = PTM_Read32(pInstrument + 18);
	rHeader.m_Length = PTM_Read32(pInstrument + 22);
	const uint32 LoopStart = PTM_Read32(pInstrument + 26);
	const uint32 LoopEnd = PTM_Read32(pInstrument + 30);

	// GUS loops back from the loop end - 1 to the loop start - 1
	rHeader.m_LoopStart = LoopStart > 0 ? LoopStart - 1 : 0;
	rHeader.m_LoopEnd = LoopEnd > 0 ? LoopEnd - 1 : 0;

	const uint32 SampleSize = rHeader.GetSampleSize();
	const int nSamples = int(rHeader.m_Length / SampleSize);

	rInstrument.AllocateSamples(rSamples, bReverse ? 2 : 1);
	FModuleSample& rSample = rInstrument.GetSample(0);
	rSample.m_bValid = nSamples > 0;
	rSample.m_Volume = FMin(rHeader.m_Volume, FModuleChannel_Poly::MAX_VOLUME);
	rSample.m_Panning = 128;
	rSample.m_nSamples = nSamples;
	if (rHeader.IsLooped())
	{
		rSample.m_LoopMode = rHeader.m_Type & FModuleSong_Poly::SAMPLE_TYPE_PINGPONG ? FModuleWaveform::LLoopMode::BIDIRECTIONAL : FModuleWaveform::LLoopMode::FORWARD;
		rSample.m_LoopStart = int(rHeader.m_LoopStart / SampleSize);
		rSample.m_LoopEnd = int(rHeader.m_LoopEnd / SampleSize);
	}

	if (nSamples == 0)
		return;

	// Bytes missing at the end of the file are silent
	const uint32 nBytes = nSamples * SampleSize;
	const uint32 FileSize = uint32(File.GetNum());
	const uint32 nRead = FileOffset < FileSize ? FMin(nBytes, FileSize - FileOffset) : 0;
	if (nRead < nBytes)
		rbTruncated = true;

	FArray<uint8> Data;
	Data.SetNum(int(nBytes));
	Data.SetMemoryZero();
	uint8 Value = 0;
	for (uint32 i = 0; i < nRead; i++)
	{
		Value = uint8(bDelta ? Value + File[int(FileOffset + i)] : File[int(FileOffset + i)]);
		Data[int(i)] = Value;
	}

	if (SampleSize == 2)
	{
		FArray<int16> PCM;
		PCM.SetNum(nSamples);
		for (int i = 0; i < nSamples; i++)
			PCM[i] = int16(Data[i * 2] | Data[i * 2 + 1] << 8);

		rSample.m_Waveform.Allocate(PCM.GetPtr(), uint(nSamples));
		if (bReverse)
		{
			for (int i = 0; i < nSamples / 2; i++)
				FSwap(PCM[i], PCM[nSamples - 1 - i]);
			rInstrument.GetSample(FModuleSong_Poly::REVERSED_SAMPLE).m_Waveform.Allocate(PCM.GetPtr(), uint(nSamples));
		}
	}
	else
	{
		const int8* pPCM = reinterpret_cast<const int8*>(Data.GetPtr());
		rSample.m_Waveform.Allocate(pPCM, uint(nSamples));
		if (bReverse)
		{
			for (int i = 0; i < nSamples / 2; i++)
				FSwap(Data[i], Data[nSamples - 1 - i]);
			rInstrument.GetSample(FModuleSong_Poly::REVERSED_SAMPLE).m_Waveform.Allocate(pPCM, uint(nSamples));
		}
	}

	if (bReverse)
	{
		FModuleSample& rReversed = rInstrument.GetSample(FModuleSong_Poly::REVERSED_SAMPLE);
		rReversed.m_bValid = true;
		rReversed.m_Volume = rSample.m_Volume;
		rReversed.m_Panning = 128;
		rReversed.m_nSamples = nSamples;
	}
}

// ----------------------------------------------------------------
// Function:	LoadPTM
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSongLoader::LoadPTM(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences&, FModuleInfo* pModuleInfo)
{
	FArray<uint8> File;
	File.SetNum(int(rStream.GetSize() - rStream.GetPosition()));
	F_MOD_HANDLE_IO(rStream.Read(File.GetPtr(), File.GetNum()) == File.GetNum());

	const uint8* pFile = File.GetPtr();
	const uint32 FileSize = uint32(File.GetNum());
	if (FileSize < PTM_HEADER_SIZE || FMemory::Compare(pFile + 44, "PTMF", 4) != 0)
	{
		FLog::Error("PTM: Not a PTM module");
		return false;
	}

	const uint16 Version = PTM_Read16(pFile + 29);
	const int nOrders = PTM_Read16(pFile + 32);
	const int nInstruments = PTM_Read16(pFile + 34);
	const int nPatterns = PTM_Read16(pFile + 36);
	const int nChannels = PTM_Read16(pFile + 38);

	if (nChannels == 0 || nChannels > FModuleSong_Poly::MAX_CHANNELS)
	{
		FLog::Error("PTM: %i channels, max is %i", nChannels, FModuleSong_Poly::MAX_CHANNELS);
		return false;
	}
	if (nOrders == 0 || nOrders > PTM_MAX_ORDERS)
	{
		FLog::Error("PTM: %i orders, max is %i", nOrders, PTM_MAX_ORDERS);
		return false;
	}
	if (nInstruments > FModuleSong_Poly::MAX_INSTRUMENTS)
	{
		FLog::Error("PTM: %i instruments, max is %i", nInstruments, FModuleSong_Poly::MAX_INSTRUMENTS);
		return false;
	}
	if (nPatterns > FModuleSong_Poly::MAX_PATTERNS)
	{
		FLog::Error("PTM: %i patterns, max is %i", nPatterns, FModuleSong_Poly::MAX_PATTERNS);
		return false;
	}
	if (PTM_HEADER_SIZE + uint32(nInstruments) * PTM_INSTRUMENT_SIZE > FileSize)
	{
		FLog::Error("PTM: Instruments are truncated");
		return false;
	}

	FModuleSong_Poly& rSong = Create<FModuleSong_Poly>(rResult);

	// Load patterns
	bool bReverse = false;
	{
		rSong.AllocatePatterns(nPatterns);

		int nBadNotes = 0;
		int nBadChannels = 0;
		for (int i = 0; i < nPatterns; i++)
			PTM_LoadPattern(File, uint32(PTM_Read16(pFile + 352 + i * 2)) * 16, nChannels, rSong.m_Patterns[i], nBadNotes, nBadChannels, bReverse);

		if (nBadNotes > 0)
			FLog::Warning("PTM: %i notes past B-9 are ignored", nBadNotes);
		if (nBadChannels > 0)
			FLog::Warning("PTM: %i events past the channels are ignored", nBadChannels);
	}

	// Load instruments
	{
		const bool bDelta = Version != PTM_VERSION_RAW_SAMPLES;
		bool bTruncated = false;

		rSong.AllocateInstruments<FModuleInstrument>(nInstruments);

		for (int i = 0; i < nInstruments; i++)
		{
			const uint8* pInstrument = pFile + PTM_HEADER_SIZE + i * PTM_INSTRUMENT_SIZE;
			PTM_LoadSample(File, pInstrument, rSong.m_aInstrumentHeaders[i + 1], *rSong.m_Instruments[i], rSong.m_Samples, bDelta, bReverse, bTruncated);
			rSong.m_Instruments[i]->m_bValid = rSong.m_Instruments[i]->GetSample(0).m_bValid;

			if (pModuleInfo)
				pModuleInfo->m_InstrumentNames.PushBack(PTM_ReadName(pInstrument + 48, PTM_SAMPLE_NAME_LENGTH));
		}

		if (bTruncated)
			FLog::Warning("PTM: Sample data is truncated");
	}

	// Order list
	int nBadOrders = 0;
	for (int i = 0; i < nOrders; i++)
	{
		rSong.m_aOrders[i] = pFile[96 + i];
		if (rSong.m_aOrders[i] >= nPatterns)
			nBadOrders++;
	}

	if (nBadOrders > 0)
		FLog::Warning("PTM: %i orders play a pattern past the %i patterns", nBadOrders, nPatterns);

	// Header pans are 0 - 15
	for (int i = 0; i < nChannels; i++)
		rSong.m_aInitialPanning[i] = uint8((pFile[64 + i] & FModuleChannel_Poly::MAX_PAN) * 17);

	// PolyTracker uses one GUS voice per channel
	rSong.m_GusRate = FModuleUtil::GetGusRate(nChannels);
	rSong.m_bLoaded = true;
	rSong.m_nOrders = uint16(nOrders);
	rSong.m_nChannels = uint8(nChannels);
	rSong.m_InitialTempo = 125;
	rSong.m_InitialSpeed = 6;
	rSong.m_InitialGlobalVolume = 64;
	rSong.m_iRestartPosition = 0;

	if (pModuleInfo)
	{
		pModuleInfo->m_Name = PTM_ReadName(pFile, PTM_SONG_NAME_LENGTH);
		pModuleInfo->m_Format = "PTM (PolyTracker)";
		pModuleInfo->m_TrackerName = "PolyTracker";
	}

	return true;
}
