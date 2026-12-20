// ----------------------------------------------------------------
// File: mod_load_psm.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/memory/memory.h>
#include <framework/base/container/array.h>
#include <framework/base/io/stream.h>
#include <framework/audio/mod/replayer/mod_load.h>
#include <framework/audio/mod/replayer/mod_util.h>
#include "mod_song_psm16.h"
#include "mod_channel_psm.h"
#include "mod_channel_psm16.h"

// PSM constants
constexpr int PSM_MAX_ORDERS				= 256;
constexpr uint32 PSM_SAMPLE_HEADER_SIZE		= 0x60;
constexpr uint8 PSM_OP_LENGTHS[]			= { 1, 5, 7, 4, 3, 3, 2, 2, 2, 2, 0, 4, 7, 4, 3 };

// PSM16 constants
constexpr int PSM16_MAX_ORDERS				= 256;
constexpr uint32 PSM16_HEADER_SIZE			= 146;
constexpr uint32 PSM16_SAMPLE_HEADER_SIZE	= 64;

// PSM sample type bits
enum
{
	PSM_SAMPLE_TYPE_RAW						= F_BIT(4),		// Data is not delta coded
	PSM_SAMPLE_TYPE_LOOP					= F_BIT(7),
};

// PSM event flag bits
enum
{
	PSM_EVENT_EFFECT						= F_BIT(4),
	PSM_EVENT_VOLUME						= F_BIT(5),
	PSM_EVENT_INSTRUMENT					= F_BIT(6),
	PSM_EVENT_NOTE							= F_BIT(7),
};

// PSM16 event flag bits
enum
{
	PSM16_EVENT_CHANNEL						= 0x1F,
	PSM16_EVENT_EFFECT						= F_BIT(5),
	PSM16_EVENT_VOLUME						= F_BIT(6),
	PSM16_EVENT_NOTE						= F_BIT(7),		// Note and instrument
};

// ----------------------------------------------------------------
// Struct:		PSM_Chunk
// Description:	N/A
// ----------------------------------------------------------------
struct PSM_Chunk
{
	uint32 m_Id;
	const uint8* m_pData;
	uint32 m_Size;
};

// ----------------------------------------------------------------
// Function:	PSM_Id
// Description:	Returns a chunk ID as it reads as a little-endian dword
// ----------------------------------------------------------------
static constexpr uint32 PSM_Id(const char (&aId)[5])
{
	return uint32(uint8(aId[0])) | uint32(uint8(aId[1])) << 8 | uint32(uint8(aId[2])) << 16 | uint32(uint8(aId[3])) << 24;
}

// ----------------------------------------------------------------
// Function:	PSM_Read16
// Description:	N/A
// ----------------------------------------------------------------
static uint16 PSM_Read16(const uint8* p)
{
	return uint16(p[0] | p[1] << 8);
}

// ----------------------------------------------------------------
// Function:	PSM_Read32
// Description:	N/A
// ----------------------------------------------------------------
static uint32 PSM_Read32(const uint8* p)
{
	return uint32(p[0]) | uint32(p[1]) << 8 | uint32(p[2]) << 16 | uint32(p[3]) << 24;
}

// ----------------------------------------------------------------
// Function:	PSM_ReadChunks
// Description:	Reads the chunks of a chunk body or of the file
// ----------------------------------------------------------------
static bool PSM_ReadChunks(const uint8* pData, uint32 Size, FArray<PSM_Chunk>& rChunks)
{
	uint32 Pos = 0;

	while (Size - Pos >= 8)
	{
		PSM_Chunk Chunk;
		Chunk.m_Id = PSM_Read32(pData + Pos);
		Chunk.m_Size = PSM_Read32(pData + Pos + 4);
		Chunk.m_pData = pData + Pos + 8;

		if (Chunk.m_Size > Size - Pos - 8)
		{
			FLog::Error("PSM: Chunk %.4s runs past its end", reinterpret_cast<const char*>(pData + Pos));
			return false;
		}

		rChunks.PushBack(Chunk);
		Pos += 8 + Chunk.m_Size;
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	PSM_LoadSong
// Description:	Reads the script of a SONG chunk into a sub song, a play op becomes the next order
// ----------------------------------------------------------------
static bool PSM_LoadSong(const PSM_Chunk& Chunk, const FArray<PSM_Chunk>& Patterns, int iSong, FArray<FModuleSong_PSM::LSubSong>& rSubSongs, FArray<FModuleSong_PSM::LOrderLine>& rOrderLines, uint16* aOrders)
{
	if (Chunk.m_Size < 11)
	{
		FLog::Error("PSM: Song %i is truncated", iSong);
		return false;
	}

	rSubSongs.PushBack(FModuleSong_PSM::LSubSong());
	FModuleSong_PSM::LSubSong& rSubSong = rSubSongs.GetLast();
	rSubSong.m_nChannels = Chunk.m_pData[10];

	if (rSubSong.m_nChannels == 0 || rSubSong.m_nChannels > FModuleSong_PSM::MAX_CHANNELS)
	{
		FLog::Error("PSM: Song %i has %i channels, max is %i", iSong, rSubSong.m_nChannels, FModuleSong_PSM::MAX_CHANNELS);
		return false;
	}

	FArray<PSM_Chunk> SubChunks;
	if (!PSM_ReadChunks(Chunk.m_pData + 11, Chunk.m_Size - 11, SubChunks))
		return false;

	// MASI ignores the PPAN chunk, the script sets the panning
	const PSM_Chunk* pScript = nullptr;
	for (const PSM_Chunk& SubChunk : SubChunks)
	{
		if (SubChunk.m_Id == PSM_Id("OPLH"))
			pScript = &SubChunk;
	}

	if (pScript == nullptr || pScript->m_Size < 2)
	{
		FLog::Error("PSM: Song %i has no script", iSong);
		return false;
	}

	const uint8* pData = pScript->m_pData;
	const int nLines = PSM_Read16(pData);
	uint32 Pos = 2;

	for (int iLine = 0; iLine < nLines; iLine++)
	{
		const uint8 Op = Pos < pScript->m_Size ? pData[Pos] : 0xFF;
		const uint32 Length = Op < sizeof(PSM_OP_LENGTHS) ? PSM_OP_LENGTHS[Op] : 0;

		if (Length == 0 || Length > pScript->m_Size - Pos)
		{
			FLog::Error("PSM: Song %i has an unknown or truncated script op at line %i", iSong, iLine);
			return false;
		}

		rSubSong.m_Lines.PushBack(FModuleSong_PSM::LLine());
		FModuleSong_PSM::LLine& rLine = rSubSong.m_Lines.GetLast();
		rLine.m_Op = Op;
		FMemory::Copy(rLine.m_aArgs, pData + Pos + 1, Length - 1);
		Pos += Length;

		if (Op == FModuleSong_PSM::OP_PLAY || Op == FModuleSong_PSM::OP_PLAY_RANGE)
		{
			if (rOrderLines.GetNum() >= PSM_MAX_ORDERS)
			{
				FLog::Error("PSM: More than %i patterns played, max is %i", PSM_MAX_ORDERS, PSM_MAX_ORDERS);
				return false;
			}

			// MLPR plays the first pattern if no pattern has the ID
			const uint32 Id = PSM_Read32(rLine.m_aArgs);
			int iPattern = 0;
			for (int i = 0; i < Patterns.GetNum(); i++)
			{
				if (PSM_Read32(Patterns[i].m_pData + 4) == Id)
				{
					iPattern = i;
					break;
				}
			}

			rLine.m_iOrder = uint16(rOrderLines.GetNum());
			aOrders[rLine.m_iOrder] = uint8(iPattern);

			rOrderLines.PushBack(FModuleSong_PSM::LOrderLine());
			FModuleSong_PSM::LOrderLine& rOrderLine = rOrderLines.GetLast();
			rOrderLine.m_iSubSong = uint16(iSong);
			rOrderLine.m_iLine = uint16(iLine);
		}
	}

	return true;
}

// ----------------------------------------------------------------
// Struct:		PSM_PatternWarnings
// Description:	Counts what the loader drops from the patterns
// ----------------------------------------------------------------
struct PSM_PatternWarnings
{
	int m_nInvalidNotes = 0;
	int m_nInvalidChannels = 0;
	int m_nInvalidOffsets = 0;
};

// ----------------------------------------------------------------
// Function:	PSM_LoadPattern
// Description:	Reads the events into notes indexed by row * 32 + channel and returns the number of channels with events
// ----------------------------------------------------------------
static bool PSM_LoadPattern(const PSM_Chunk& Chunk, int iPattern, bool bPlayed, FArray<FModuleNote>& rNotes, int& rnRows, int& rnChannels, PSM_PatternWarnings& rWarnings)
{
	constexpr int nChannels = FModuleSong_PSM::MAX_CHANNELS;

	if (Chunk.m_Size < 10)
	{
		FLog::Error("PSM: Pattern %i is truncated", iPattern);
		return false;
	}

	const uint8* pData = Chunk.m_pData;

	// MLPR reads the low byte of the row count
	const int nRows = pData[8];
	if (nRows == 0)
	{
		FLog::Error("PSM: Pattern %i has a multiple of 256 rows", iPattern);
		return false;
	}

	FArray<FModuleNote> Grid;
	Grid.SetNum(nRows * nChannels);

	uint32 Pos = 10;

	for (int iRow = 0; iRow < nRows; iRow++)
	{
		const uint32 RowSize = Chunk.m_Size - Pos >= 2 ? PSM_Read16(pData + Pos) : 0;
		if (RowSize < 2 || RowSize > Chunk.m_Size - Pos)
		{
			FLog::Error("PSM: Pattern %i row %i is truncated", iPattern, iRow);
			return false;
		}

		const uint32 RowEnd = Pos + RowSize;
		Pos += 2;

		while (Pos < RowEnd)
		{
			if (RowEnd - Pos < 2)
			{
				FLog::Error("PSM: Pattern %i row %i has a truncated event", iPattern, iRow);
				return false;
			}

			const uint8 Flags = pData[Pos];
			const int iChannel = pData[Pos + 1];
			Pos += 2;

			const uint32 nFieldBytes = (Flags & PSM_EVENT_NOTE ? 1 : 0) + (Flags & PSM_EVENT_INSTRUMENT ? 1 : 0) + (Flags & PSM_EVENT_VOLUME ? 1 : 0) + (Flags & PSM_EVENT_EFFECT ? 1 : 0);
			if (RowEnd - Pos < nFieldBytes)
			{
				FLog::Error("PSM: Pattern %i row %i has a truncated event", iPattern, iRow);
				return false;
			}

			FModuleNote Event;

			if (Flags & PSM_EVENT_NOTE)
			{
				const uint8 Note = pData[Pos++];

				if (Note == FModuleChannel_PSM::NOTE_OFF)
				{
					Event.m_NoteNumber = F_MOD_NOTE_CUT;
					Event.m_Mask |= FModuleNote::MASK_NOTE;
				}
				else if ((Note & 0xF) < 12 && FModuleChannel_PSM::GetNoteNumber(Note) < F_MOD_MAX_NOTES)
				{
					Event.m_NoteNumber = sint8(FModuleChannel_PSM::GetNoteNumber(Note));
					Event.m_Mask |= FModuleNote::MASK_NOTE;
				}
				else
					rWarnings.m_nInvalidNotes++;
			}

			if (Flags & PSM_EVENT_INSTRUMENT)
			{
				Event.m_iInstrument = pData[Pos++];
				Event.m_Mask |= FModuleNote::MASK_INSTRUMENT;
			}

			if (Flags & PSM_EVENT_VOLUME)
			{
				Event.m_VolumeColumn = pData[Pos++];
				Event.m_Mask |= FModuleNote::MASK_VOLUME_COLUMN;
			}

			if (Flags & PSM_EVENT_EFFECT)
			{
				Event.m_Effect = pData[Pos++];
				Event.m_Mask |= FModuleNote::MASK_EFFECT;

				// MLPR skips the param bytes of the effect table, so an effect past it cannot be read
				const int nParams = FModuleChannel_PSM::GetEffectParamCount(Event.m_Effect);
				if (nParams < 0)
				{
					FLog::Error("PSM: Pattern %i row %i has the unknown effect %02Xh", iPattern, iRow, Event.m_Effect);
					return false;
				}
				if (RowEnd - Pos < uint32(nParams))
				{
					FLog::Error("PSM: Pattern %i row %i has a truncated event", iPattern, iRow);
					return false;
				}

				// Sample offset is kept in 256 byte steps
				if (Event.m_Effect == FModuleChannel_PSM::EFFECT_SAMPLE_OFFSET)
				{
					if (pData[Pos] != 0 || pData[Pos + 2] != 0)
						rWarnings.m_nInvalidOffsets++;

					Event.m_EffectParam = pData[Pos + 1];
				}
				else if (nParams > 0)
					Event.m_EffectParam = pData[Pos];

				Pos += uint32(nParams);
			}

			// MLPR has 32 channels
			if (iChannel >= nChannels)
			{
				if (bPlayed)
					rWarnings.m_nInvalidChannels++;
				continue;
			}

			// Two events of a channel on a row merge with the fields of the later one, which is how MLPR plays them
			rnChannels = FMax(rnChannels, iChannel + 1);

			FModuleNote& rCell = Grid[iRow * nChannels + iChannel];
			rCell.m_Mask |= FModuleNote::MASK_PRESENT;

			if (Event.m_Mask & FModuleNote::MASK_NOTE)
				rCell.m_NoteNumber = Event.m_NoteNumber;
			if (Event.m_Mask & FModuleNote::MASK_INSTRUMENT)
				rCell.m_iInstrument = Event.m_iInstrument;
			if (Event.m_Mask & FModuleNote::MASK_VOLUME_COLUMN)
				rCell.m_VolumeColumn = Event.m_VolumeColumn;
			if (Event.m_Mask & FModuleNote::MASK_EFFECT)
			{
				rCell.m_Effect = Event.m_Effect;
				rCell.m_EffectParam = Event.m_EffectParam;
			}

			rCell.m_Mask |= Event.m_Mask;
		}

		// MLPR reads events until it is exactly at the row end
		if (Pos != RowEnd)
		{
			FLog::Error("PSM: Pattern %i row %i has events past its end", iPattern, iRow);
			return false;
		}
	}

	for (int i = 0; i < Grid.GetNum(); i++)
	{
		if (Grid[i].m_Mask != 0)
		{
			Grid[i].m_Index = uint16(i);
			rNotes.PushBack(Grid[i]);
		}
	}

	rnRows = nRows;

	return true;
}

// ----------------------------------------------------------------
// Function:	PSM_LoadSample
// Description:	Both formats use the same type bits. The Sound Blaster drivers start a loop one sample before the loop start and never play the last sample
// ----------------------------------------------------------------
static void PSM_LoadSample(const uint8 Type, const uint32 Length, const uint32 RepeatStart, const uint32 RepeatEnd, const uint8* pData, const uint32 nData, const uint8 Volume, FModuleInstrument& rInstrument, FArray<FUniquePtr<FModuleSample>>& rSamples, bool& rbTruncated, bool& rbInvalidLoop)
{
	rInstrument.AllocateSamples(rSamples, 1);
	rInstrument.m_bValid = Length > 0;

	FModuleSample& rSample = rInstrument.GetSample(0);
	rSample.m_bValid = Length > 0;
	rSample.m_Volume = Volume;
	rSample.m_Panning = 128;
	rSample.m_LoopMode = FModuleWaveform::LLoopMode::NONE;
	rSample.m_nSamples = int32(FMin(Length, uint32(0x7FFFFFFF)));

	if (Type & PSM_SAMPLE_TYPE_LOOP && Length > 0)
	{
		// Clamp the loop to the sample length because MASI can play past the sample data
		const uint32 LoopStart = RepeatStart > 0 ? RepeatStart - 1 : 0;
		const uint32 LoopEnd = FMin(RepeatEnd > 0 ? RepeatEnd - 1 : 0, Length);

		if (LoopEnd > LoopStart)
		{
			rSample.m_LoopMode = FModuleWaveform::LLoopMode::FORWARD;
			rSample.m_LoopStart = int32(LoopStart);
			rSample.m_LoopEnd = int32(LoopEnd);
		}
		else
			rbInvalidLoop = true;
	}

	if (rSample.m_nSamples == 0)
		return;

	// Sample of one byte plays nothing but still starts, so it is kept as one silent sample
	uint32 nPlayed = uint32(rSample.m_nSamples);
	if (rSample.m_LoopMode == FModuleWaveform::LLoopMode::NONE)
	{
		nPlayed--;
		rSample.m_nSamples = FMax(int32(nPlayed), int32(1));
	}

	// Data missing at the end of the file is silent
	const uint32 nRead = FMin(nPlayed, nData);
	if (nRead < nPlayed)
		rbTruncated = true;

	FArray<int8> SampleData;
	SampleData.SetNum(rSample.m_nSamples);
	SampleData.SetMemoryZero();

	uint8 Value = 0;
	for (uint32 i = 0; i < nRead; i++)
	{
		Value = Type & PSM_SAMPLE_TYPE_RAW ? pData[i] : uint8(Value + pData[i]);
		SampleData[int(i)] = int8(Value);
	}

	rSample.m_Waveform.Allocate(SampleData.GetPtr(), uint(rSample.m_nSamples));
}

// ----------------------------------------------------------------
// Function:	LoadPSM
// Description:	Loads a module of the newer format of Epic MegaGames MASI
// ----------------------------------------------------------------
bool FModuleSongLoader::LoadPSM(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences&, FModuleInfo* pModuleInfo)
{
	FArray<uint8> File;
	File.SetNum(int(rStream.GetSize() - rStream.GetPosition()));
	F_MOD_HANDLE_IO(rStream.Read(File.GetPtr(), File.GetNum()) == File.GetNum());

	if (File.GetNum() >= 4 && PSM_Read32(File.GetPtr()) == PSM_Id("PSM\xFE"))
		return LoadPSM16(rResult, File, pModuleInfo);

	if (File.GetNum() < 12 || PSM_Read32(File.GetPtr()) != PSM_Id("PSM ") || PSM_Read32(File.GetPtr() + 8) != PSM_Id("FILE"))
	{
		FLog::Error("PSM: Not a PSM module");
		return false;
	}

	FArray<PSM_Chunk> Chunks;
	if (!PSM_ReadChunks(File.GetPtr() + 12, uint32(File.GetNum() - 12), Chunks))
		return false;

	FArray<PSM_Chunk> Patterns;
	FArray<PSM_Chunk> Songs;
	const PSM_Chunk* apSamples[FModuleSong_PSM::MAX_SAMPLES] = { };
	const PSM_Chunk* pTitle = nullptr;
	int nInvalidSamples = 0;

	for (const PSM_Chunk& Chunk : Chunks)
	{
		if (Chunk.m_Id == PSM_Id("PBOD"))
			Patterns.PushBack(Chunk);
		else if (Chunk.m_Id == PSM_Id("SONG"))
			Songs.PushBack(Chunk);
		else if (Chunk.m_Id == PSM_Id("TITL"))
			pTitle = &Chunk;
		else if (Chunk.m_Id == PSM_Id("DSMP"))
		{
			if (Chunk.m_Size < PSM_SAMPLE_HEADER_SIZE)
			{
				FLog::Error("PSM: Sample header is truncated");
				return false;
			}

			// MASI indexes the samples by number and a later sample replaces an earlier one with the number
			const uint16 iSample = PSM_Read16(Chunk.m_pData + 0x34);
			if (iSample < FModuleSong_PSM::MAX_SAMPLES)
				apSamples[iSample] = &Chunk;
			else if (iSample != 0xFFFF)
				nInvalidSamples++;
		}
	}

	if (Patterns.GetNum() == 0 || Songs.GetNum() == 0)
	{
		FLog::Error("PSM: No patterns or songs");
		return false;
	}
	if (Patterns.GetNum() > 256)
	{
		FLog::Error("PSM: %i patterns, max is 256", Patterns.GetNum());
		return false;
	}

	// Later MASI of Sinaria names patterns with 8 characters and has other script ops, which MLPR v3.50 does not read
	for (const PSM_Chunk& Pattern : Patterns)
	{
		if (Pattern.m_Size >= 8 && PSM_Read32(Pattern.m_pData + 4) == PSM_Id("PATT"))
		{
			FLog::Error("PSM: Sinaria format with 8 character pattern names is not supported");
			return false;
		}
	}
	if (nInvalidSamples > 0)
		FLog::Warning("PSM: %i samples have a number past 255", nInvalidSamples);

	FModuleSong_PSM& rSong = Create<FModuleSong_PSM>(rResult);

	// Load songs
	for (int i = 0; i < Songs.GetNum(); i++)
	{
		if (!PSM_LoadSong(Songs[i], Patterns, i, rSong.m_SubSongs, rSong.m_OrderLines, rSong.m_aOrders))
			return false;

		rSong.m_nChannels = FMax(rSong.m_nChannels, rSong.m_SubSongs[i].m_nChannels);
	}

	// Load patterns
	{
		bool abPlayed[256] = { };
		for (int i = 0; i < rSong.m_OrderLines.GetNum(); i++)
			abPlayed[rSong.m_aOrders[i]] = true;

		FArray<FArray<FModuleNote>> PatternNotes;
		FArray<int> PatternRows;
		PatternNotes.SetNum(Patterns.GetNum());
		PatternRows.SetNum(Patterns.GetNum());

		// MLPR reads the events of every channel on a row and runs the effects of the song channels only, so an event past them plays on a separate channel
		PSM_PatternWarnings Warnings;
		for (int i = 0; i < Patterns.GetNum(); i++)
		{
			int nChannels = 0;
			if (!PSM_LoadPattern(Patterns[i], i, abPlayed[i], PatternNotes[i], PatternRows[i], nChannels, Warnings))
				return false;

			if (abPlayed[i])
				rSong.m_nChannels = uint8(FMax(int(rSong.m_nChannels), nChannels));
		}

		rSong.AllocatePatterns(Patterns.GetNum());

		for (int i = 0; i < Patterns.GetNum(); i++)
		{
			FArray<FModuleNote> Notes;
			for (FModuleNote Note : PatternNotes[i])
			{
				const int iRow = Note.m_Index / FModuleSong_PSM::MAX_CHANNELS;
				const int iChannel = Note.m_Index % FModuleSong_PSM::MAX_CHANNELS;
				if (iChannel >= rSong.m_nChannels)
					continue;

				Note.m_Index = uint16(iRow * rSong.m_nChannels + iChannel);
				Notes.PushBack(Note);
			}

			rSong.m_Patterns[i].Construct(Notes, PatternRows[i]);
		}

		if (Warnings.m_nInvalidNotes > 0)
			FLog::Warning("PSM: %i notes out of range", Warnings.m_nInvalidNotes);
		if (Warnings.m_nInvalidChannels > 0)
			FLog::Warning("PSM: %i events on channels past 32", Warnings.m_nInvalidChannels);
		if (Warnings.m_nInvalidOffsets > 0)
			FLog::Warning("PSM: %i sample offsets not in 256 byte steps", Warnings.m_nInvalidOffsets);
	}

	// Load samples
	{
		int nInstruments = 0;
		for (int i = 0; i < FModuleSong_PSM::MAX_SAMPLES; i++)
		{
			if (apSamples[i] != nullptr)
				nInstruments = i + 1;
		}

		rSong.AllocateInstruments<FModuleInstrument>(nInstruments);

		if (pModuleInfo)
			pModuleInfo->m_InstrumentNames.SetNum(nInstruments);

		bool bTruncated = false;
		bool bInvalidLoop = false;

		for (int i = 0; i < nInstruments; i++)
		{
			if (apSamples[i] == nullptr)
				continue;

			const uint8* pHeader = apSamples[i]->m_pData;
			const uint32 Length = PSM_Read32(pHeader + 0x36);

			FModuleSong_PSM::LSampleHeader& rHeader = rSong.m_aSampleHeaders[i];
			rHeader.m_Type2 = pHeader[0x42];
			rHeader.m_Volume = pHeader[0x44];
			rHeader.m_C4Frequency = PSM_Read32(pHeader + 0x49);
			rHeader.m_bPlayable = Length > 0;

			const uint8 Volume = uint8(FMin(rHeader.m_Volume, uint8(0x7F)) >> 1);
			PSM_LoadSample(pHeader[0x00], Length, PSM_Read32(pHeader + 0x3A), PSM_Read32(pHeader + 0x3E), pHeader + PSM_SAMPLE_HEADER_SIZE, apSamples[i]->m_Size - PSM_SAMPLE_HEADER_SIZE, Volume, *rSong.m_Instruments[i], rSong.m_Samples, bTruncated, bInvalidLoop);

			if (pModuleInfo)
			{
				FString Name(reinterpret_cast<const char*>(apSamples[i]->m_pData + 0x0D), 32);
				Name.Replace('\0', ' ');
				Name.TrimTrailing();
				pModuleInfo->m_InstrumentNames[i] = Name;
			}
		}

		if (bTruncated)
			FLog::Warning("PSM: Sample data is truncated");
		if (bInvalidLoop)
			FLog::Warning("PSM: Invalid loop points, disable looping");
	}

	// Script of the first song sets the speed and tempo before the first pattern
	int InitialSpeed = 1;
	int InitialTempo = 125;
	for (const FModuleSong_PSM::LLine& Line : rSong.m_SubSongs[0].m_Lines)
	{
		if (Line.m_Op == FModuleSong_PSM::OP_PLAY || Line.m_Op == FModuleSong_PSM::OP_PLAY_RANGE)
			break;
		if (Line.m_Op == FModuleSong_PSM::OP_SPEED && Line.m_aArgs[0] != 0)
			InitialSpeed = Line.m_aArgs[0];
		if (Line.m_Op == FModuleSong_PSM::OP_TEMPO)
			InitialTempo = Line.m_aArgs[0];
	}

	for (int i = 0; i < rSong.m_nChannels; i++)
		rSong.m_aInitialPanning[i] = 128;

	// Initialize
	rSong.m_bLoaded = true;
	rSong.m_nOrders = uint16(rSong.m_OrderLines.GetNum());
	rSong.m_InitialTempo = uint16(InitialTempo);
	rSong.m_InitialSpeed = uint8(InitialSpeed);
	rSong.m_InitialGlobalVolume = 64;
	rSong.m_iRestartPosition = 0;

	// Module info
	if (pModuleInfo)
	{
		if (pTitle != nullptr)
		{
			pModuleInfo->m_Name = FString(reinterpret_cast<const char*>(pTitle->m_pData), int(pTitle->m_Size));
			pModuleInfo->m_Name.Replace('\0', ' ');
			pModuleInfo->m_Name.Trim();
		}

		pModuleInfo->m_Format = "PSM (Epic MegaGames MASI)";
		pModuleInfo->m_TrackerName = "MASI";
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	PSM16_ReadName
// Description:	Name ends at the first null, the rest of the field can be left from an older name
// ----------------------------------------------------------------
static FString PSM16_ReadName(const uint8* pName, int MaxLength)
{
	int Length = 0;
	while (Length < MaxLength && pName[Length] != 0)
		Length++;

	FString Name(reinterpret_cast<const char*>(pName), Length);
	Name.Trim();

	return Name;
}

// ----------------------------------------------------------------
// Function:	PSM16_LoadPattern
// Description:	LPR reads the events of a row by channel and stops at one out of channel order or past the channels
// ----------------------------------------------------------------
static bool PSM16_LoadPattern(const uint8* pData, uint32 Size, int iPattern, int nChannels, FModulePattern& rPattern, PSM_PatternWarnings& rWarnings)
{
	const int nRows = Size >= 4 ? pData[2] : 0;
	if (nRows == 0)
	{
		FLog::Error("PSM: Pattern %i has no rows", iPattern);
		return false;
	}

	FArray<FModuleNote> Grid;
	Grid.SetNum(nRows * nChannels);

	uint32 Pos = 4;

	for (int iRow = 0; iRow < nRows; iRow++)
	{
		int iNextChannel = 0;
		bool bSkip = false;

		for (;;)
		{
			if (Pos >= Size)
			{
				FLog::Error("PSM: Pattern %i is truncated", iPattern);
				return false;
			}

			const uint8 Flags = pData[Pos++];
			if (Flags == 0)
				break;

			const uint32 nFieldBytes = (Flags & PSM16_EVENT_NOTE ? 2 : 0) + (Flags & PSM16_EVENT_VOLUME ? 1 : 0) + (Flags & PSM16_EVENT_EFFECT ? 2 : 0);
			if (Size - Pos < nFieldBytes)
			{
				FLog::Error("PSM: Pattern %i is truncated", iPattern);
				return false;
			}

			FModuleNote Event;

			if (Flags & PSM16_EVENT_NOTE)
			{
				const uint8 Note = pData[Pos++];
				const uint8 Instrument = pData[Pos++];

				if (Note != 0 && Note - 1 < F_MOD_MAX_NOTES)
				{
					Event.m_NoteNumber = sint8(Note - 1);
					Event.m_Mask |= FModuleNote::MASK_NOTE;
				}
				else if (Note != 0)
					rWarnings.m_nInvalidNotes++;

				if (Instrument != 0)
				{
					Event.m_iInstrument = Instrument;
					Event.m_Mask |= FModuleNote::MASK_INSTRUMENT;
				}
			}

			if (Flags & PSM16_EVENT_VOLUME)
			{
				Event.m_VolumeColumn = pData[Pos++];
				Event.m_Mask |= FModuleNote::MASK_VOLUME_COLUMN;
			}

			if (Flags & PSM16_EVENT_EFFECT)
			{
				Event.m_Effect = pData[Pos++];
				Event.m_EffectParam = pData[Pos++];
				Event.m_Mask |= FModuleNote::MASK_EFFECT;

				// Sample offset has two more bytes and is kept in 256 byte steps
				if (Event.m_Effect == FModuleChannel_PSM16::EFFECT_SAMPLE_OFFSET)
				{
					if (Size - Pos < 2)
					{
						FLog::Error("PSM: Pattern %i is truncated", iPattern);
						return false;
					}

					if (Event.m_EffectParam != 0 || pData[Pos + 1] != 0)
						rWarnings.m_nInvalidOffsets++;

					Event.m_EffectParam = pData[Pos];
					Pos += 2;
				}
			}

			const int iChannel = Flags & PSM16_EVENT_CHANNEL;
			if (bSkip || iChannel < iNextChannel || iChannel >= nChannels)
			{
				bSkip = true;
				rWarnings.m_nInvalidChannels++;
				continue;
			}

			iNextChannel = iChannel + 1;

			Event.m_Mask |= FModuleNote::MASK_PRESENT;
			Event.m_Index = uint16(iRow * nChannels + iChannel);
			Grid[Event.m_Index] = Event;
		}
	}

	FArray<FModuleNote> Notes;
	for (const FModuleNote& Note : Grid)
	{
		if (Note.m_Mask != 0)
			Notes.PushBack(Note);
	}

	rPattern.Construct(Notes, nRows);

	return true;
}

// ----------------------------------------------------------------
// Function:	LoadPSM16
// Description:	Loads a module of the older format of Epic MegaGames MASI the way PSM Loader v1.02 does
// ----------------------------------------------------------------
bool FModuleSongLoader::LoadPSM16(FUniquePtr<FModuleSong>& rResult, const FArray<uint8>& File, FModuleInfo* pModuleInfo)
{
	const uint8* pFile = File.GetPtr();
	const uint32 FileSize = uint32(File.GetNum());

	if (FileSize < PSM16_HEADER_SIZE)
	{
		FLog::Error("PSM: Header is truncated");
		return false;
	}

	const uint8 Speed = pFile[67];
	const uint8 Tempo = pFile[68];
	const uint16 SongLength = PSM_Read16(pFile + 70);
	const int nOrders = PSM_Read16(pFile + 72);
	const int nPatterns = PSM_Read16(pFile + 74);
	const int nSampleHeaders = PSM_Read16(pFile + 76);
	const int nPlayChannels = PSM_Read16(pFile + 78);
	const int nChannels = PSM_Read16(pFile + 80);
	const uint32 OrderOffset = PSM_Read32(pFile + 82);
	const uint32 PanningOffset = PSM_Read32(pFile + 86);
	const uint32 PatternOffset = PSM_Read32(pFile + 90);
	const uint32 SampleOffset = PSM_Read32(pFile + 94);
	const uint32 PatternSize = PSM_Read32(pFile + 102);

	// Check limits
	if (nPlayChannels == 0 || nChannels == 0 || nPlayChannels > FModuleSong_PSM16::MAX_CHANNELS || nChannels > FModuleSong_PSM16::MAX_CHANNELS)
	{
		FLog::Error("PSM: %i play and %i channels, max is %i", nPlayChannels, nChannels, FModuleSong_PSM16::MAX_CHANNELS);
		return false;
	}
	if (nOrders == 0 || nOrders > PSM16_MAX_ORDERS)
	{
		FLog::Error("PSM: %i orders, max is %i", nOrders, PSM16_MAX_ORDERS);
		return false;
	}
	if (nPatterns == 0 || nPatterns > 256)
	{
		FLog::Error("PSM: %i patterns, max is 256", nPatterns);
		return false;
	}
	if (OrderOffset > FileSize || FileSize - OrderOffset < uint32(nOrders) || PanningOffset > FileSize || FileSize - PanningOffset < uint32(nPlayChannels) ||
		PatternOffset > FileSize || FileSize - PatternOffset < PatternSize || SampleOffset > FileSize || (FileSize - SampleOffset) / PSM16_SAMPLE_HEADER_SIZE < uint32(nSampleHeaders))
	{
		FLog::Error("PSM: Header points past the end of the file");
		return false;
	}

	FModuleSong_PSM16& rSong = Create<FModuleSong_PSM16>(rResult);

	// Read orders
	for (int i = 0; i < nOrders; i++)
	{
		rSong.m_aOrders[i] = pFile[OrderOffset + i];
		if (rSong.m_aOrders[i] >= nPatterns)
		{
			FLog::Error("PSM: Order %i plays pattern %i of %i", i, rSong.m_aOrders[i], nPatterns);
			return false;
		}
	}

	// Load patterns, which start on the paragraph their size rounds down to
	{
		rSong.AllocatePatterns(nPatterns);

		PSM_PatternWarnings Warnings;
		uint32 Pos = 0;
		for (int i = 0; i < nPatterns; i++)
		{
			const uint32 Size = PatternSize - Pos >= 2 ? PSM_Read16(pFile + PatternOffset + Pos) : 0;
			if (Size < 16 || Size > PatternSize - Pos)
			{
				FLog::Error("PSM: Pattern %i is truncated", i);
				return false;
			}

			if (!PSM16_LoadPattern(pFile + PatternOffset + Pos, Size, i, nChannels, rSong.m_Patterns[i], Warnings))
				return false;

			Pos += Size & ~15u;
		}

		if (Warnings.m_nInvalidNotes > 0)
			FLog::Warning("PSM: %i notes out of range", Warnings.m_nInvalidNotes);
		if (Warnings.m_nInvalidChannels > 0)
			FLog::Warning("PSM: %i events out of channel order or past the channels", Warnings.m_nInvalidChannels);
		if (Warnings.m_nInvalidOffsets > 0)
			FLog::Warning("PSM: %i sample offsets not in 256 byte steps", Warnings.m_nInvalidOffsets);
	}

	// Load samples. A missing sample reads the header at 0000:0000, which is zeros here
	{
		// MASI indexes the samples by number - 1 and a later sample replaces an earlier one with the number
		const uint8* apHeaders[FModuleSong_PSM16::MAX_SAMPLES] = { };
		int nInstruments = 0;
		for (int i = 0; i < nSampleHeaders; i++)
		{
			const uint8* pHeader = pFile + SampleOffset + i * PSM16_SAMPLE_HEADER_SIZE;
			const int iSample = PSM_Read16(pHeader + 0x2D) - 1;
			if (iSample < 0 || iSample >= FModuleSong_PSM16::MAX_SAMPLES)
			{
				FLog::Error("PSM: Sample number %i out of range", iSample + 1);
				return false;
			}

			apHeaders[iSample] = pHeader;
			nInstruments = FMax(nInstruments, iSample + 1);
		}

		rSong.AllocateInstruments<FModuleInstrument>(nInstruments);

		if (pModuleInfo)
			pModuleInfo->m_InstrumentNames.SetNum(nInstruments);

		bool bTruncated = false;
		bool bInvalidLoop = false;

		for (int i = 0; i < nInstruments; i++)
		{
			const uint8* pHeader = apHeaders[i];
			if (pHeader == nullptr)
				continue;

			const uint32 Length = PSM_Read32(pHeader + 0x30);
			const uint32 DataOffset = FMin(PSM_Read32(pHeader + 0x25), FileSize);

			FModuleSong_PSM16::LSampleHeader& rHeader = rSong.m_aSampleHeaders[i];
			rHeader.m_Finetune = pHeader[0x3C];
			rHeader.m_Volume = pHeader[0x3D];
			rHeader.m_C2Frequency = PSM_Read16(pHeader + 0x3E);
			rHeader.m_bPlayable = Length > 0;

			const uint8 Volume = FMin(rHeader.m_Volume, uint8(64));
			PSM_LoadSample(pHeader[0x2F], Length, PSM_Read32(pHeader + 0x34), PSM_Read32(pHeader + 0x38), pFile + DataOffset, FileSize - DataOffset, Volume, *rSong.m_Instruments[i], rSong.m_Samples, bTruncated, bInvalidLoop);

			if (pModuleInfo)
			{
				pModuleInfo->m_InstrumentNames[i] = PSM16_ReadName(pHeader + 0x0D, 24);
			}
		}

		if (bTruncated)
			FLog::Warning("PSM: Sample data is truncated");
		if (bInvalidLoop)
			FLog::Warning("PSM: Invalid loop points, disable looping");
	}

	// Play channels run their effects and have a pan
	rSong.m_OrderWrap = uint16(SongLength - 2);
	rSong.m_nPlayChannels = uint8(nPlayChannels);
	for (int i = 0; i < nPlayChannels; i++)
	{
		rSong.m_aChannelPanning[i] = pFile[PanningOffset + i];
		rSong.m_aInitialPanning[i] = uint8(FMin(int(rSong.m_aChannelPanning[i]), 15) * 17);
	}

	// Initialize
	rSong.m_bLoaded = true;
	rSong.m_nOrders = uint16(nOrders);
	rSong.m_nChannels = uint8(nChannels);
	rSong.m_InitialTempo = Tempo;
	rSong.m_InitialSpeed = Speed;
	rSong.m_InitialGlobalVolume = 64;
	rSong.m_iRestartPosition = 0;

	// Module info
	if (pModuleInfo)
	{
		pModuleInfo->m_Name = PSM16_ReadName(pFile + 4, 59);
		pModuleInfo->m_Format = "PSM16 (Epic MegaGames MASI)";
		pModuleInfo->m_TrackerName = "MASI";
	}

	return true;
}
