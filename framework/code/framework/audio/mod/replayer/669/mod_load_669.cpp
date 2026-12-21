// ----------------------------------------------------------------
// File: mod_load_669.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/memory/memory.h>
#include <framework/base/container/array.h>
#include <framework/base/io/stream.h>
#include <framework/audio/mod/replayer/mod_load.h>
#include <framework/audio/mod/replayer/mod_util.h>
#include "mod_song_669.h"

// 669 constants
constexpr int C669_MESSAGE_LINES		= 3;
constexpr int C669_MESSAGE_LINE_LENGTH	= 36;
constexpr int C669_NUM_NOTES			= 60;
constexpr uint8 C669_NO_ORDER			= 0xFF;
constexpr uint8 C669_NO_NOTE			= 0xFE;
constexpr uint8 C669_NO_NOTE_OR_VOLUME	= 0xFF;
constexpr uint8 C669_NO_COMMAND			= 0xFF;
constexpr uint8 C669_PAN_LEFT			= 0x38;
constexpr uint8 C669_PAN_RIGHT			= 0xC8;

// ----------------------------------------------------------------
// Struct:		C669_Header
// Description:	N/A
// ----------------------------------------------------------------
struct C669_Header
{
	uint8 m_aId[2];						// "if" for Composer 669, "JN" for Unis669 extended
	char m_aMessage[108];				// Song message, 3 lines of 36 characters
	uint8 m_nSamples;					// Number of samples saved (0 - 64)
	uint8 m_nPatterns;					// Number of patterns saved (0 - 128)
	uint8 m_LoopOrder;					// Order to loop to
	uint8 m_aOrders[128];				// Order list, FFh ends it
	uint8 m_aTempos[128];				// Tempo of each pattern
	uint8 m_aBreaks[128];				// Last row of each pattern
};

// ----------------------------------------------------------------
// Struct:		C669_Sample
// Description:	N/A
// ----------------------------------------------------------------
struct C669_Sample
{
	char m_aName[13];
	uint32 m_Length;
	uint32 m_LoopStart;
	uint32 m_LoopEnd;					// Sample loops if this is within the length, FFFFFh without a loop
};

// ----------------------------------------------------------------
// Function:	C669_LoadSample
// Description:	N/A
// ----------------------------------------------------------------
static bool C669_LoadSample(FReader& rStream, FModuleInstrument& rInstrument, FArray<FUniquePtr<FModuleSample>>& rSamples, FModuleInfo* pInfo)
{
	C669_Sample Sample;
	F_MOD_HANDLE_IO(
		rStream.ReadNE(Sample.m_aName) &&
		rStream.ReadLE(Sample.m_Length) &&
		rStream.ReadLE(Sample.m_LoopStart) &&
		rStream.ReadLE(Sample.m_LoopEnd)
	);

	if (pInfo)
	{
		FString Name(Sample.m_aName, sizeof(Sample.m_aName));
		Name.TrimTrailing();
		pInfo->m_InstrumentNames.PushBack(Name);
	}

	rInstrument.AllocateSamples(rSamples, 1);

	// Sample loops when the loop end is within it
	FModuleSample& rSample = rInstrument.GetSample(0);
	rSample.m_bValid = true;
	rSample.m_Volume = 64;
	rSample.m_Panning = 128;
	rSample.m_nSamples = Sample.m_Length;
	rSample.m_LoopStart = Sample.m_LoopStart;
	rSample.m_LoopEnd = Sample.m_LoopEnd;
	rSample.m_RelativeNote = 0;
	rSample.m_LoopMode = Sample.m_LoopEnd <= Sample.m_Length ? FModuleWaveform::LLoopMode::FORWARD : FModuleWaveform::LLoopMode::NONE;

	return true;
}

// ----------------------------------------------------------------
// Function:	C669_LoadSampleData
// Description:	Load sample data and flag truncated samples
// ----------------------------------------------------------------
static bool C669_LoadSampleData(FReader& rStream, FModuleSample& rSample, bool& bTruncated)
{
	if (rSample.m_nSamples == 0)
		return true;

	// Data missing at the end of the file is silent
	const int nRead = int(FClamp(rStream.GetSize() - rStream.GetPosition(), fint(0), fint(rSample.m_nSamples)));
	if (nRead < rSample.m_nSamples)
		bTruncated = true;

	FArray<int8> SampleData;
	SampleData.SetNum(rSample.m_nSamples);
	SampleData.SetMemoryZero();
	F_MOD_HANDLE_IO(rStream.ReadArrayNE(SampleData.GetPtr(), nRead));

	// Convert from unsigned
	for (int i = 0; i < nRead; i++)
		SampleData[i] = (uint8)SampleData[i] - 0x80;

	rSample.m_Waveform.Allocate(SampleData.GetPtr(), rSample.m_nSamples);

	return true;
}

// ----------------------------------------------------------------
// Function:	C669_LoadPattern
// Description:	N/A
// ----------------------------------------------------------------
static bool C669_LoadPattern(FReader& rStream, FModulePattern& rPattern, const int nRows, int& rnHighNotes)
{
	uint8 aaaData[FModuleSong_669::NUM_ROWS][FModuleSong_669::NUM_CHANNELS][3];
	F_MOD_HANDLE_IO(rStream.Read(aaaData, sizeof(aaaData)) == sizeof(aaaData));

	FModuleNote Note;
	FArray<FModuleNote> Notes;

	for (int iRow = 0; iRow < nRows; iRow++)
	{
		for (int iChannel = 0; iChannel < FModuleSong_669::NUM_CHANNELS; iChannel++)
		{
			const uint8* pData = aaaData[iRow][iChannel];

			Note.m_NoteNumber = -1;
			Note.m_iInstrument = -1;
			Note.m_VolumeColumn = 0;
			Note.m_Effect = 0;
			Note.m_EffectParam = 0;
			Note.m_Index = uint16(iRow * FModuleSong_669::NUM_CHANNELS + iChannel);

			if (pData[0] < C669_NO_NOTE)
			{
				// Ignore notes above B-4
				if (pData[0] >> 2 < C669_NUM_NOTES)
				{
					Note.m_NoteNumber = sint8(pData[0] >> 2);
					Note.m_iInstrument = int16((pData[0] & 3) << 4 | pData[1] >> 4);
				}
				else
				{
					rnHighNotes++;
				}
			}

			// Store volume and command plus one to reserve zero for empty fields
			if (pData[0] != C669_NO_NOTE_OR_VOLUME)
				Note.m_VolumeColumn = uint8((pData[1] & 0xF) + 1);

			if (pData[2] != C669_NO_COMMAND)
			{
				Note.m_Effect = uint8((pData[2] >> 4) + 1);
				Note.m_EffectParam = pData[2] & 0xF;
			}

			if (!Note.IsEmpty())
				Notes.PushBack(Note);
		}
	}

	rPattern.Construct(Notes, nRows);

	return true;
}

// ----------------------------------------------------------------
// Function:	Load669
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSongLoader::Load669(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences&, FModuleInfo* pModuleInfo)
{
	C669_Header Header;
	F_MOD_HANDLE_IO(
		rStream.ReadNE(Header.m_aId) &&
		rStream.ReadNE(Header.m_aMessage) &&
		rStream.ReadLE(Header.m_nSamples) &&
		rStream.ReadLE(Header.m_nPatterns) &&
		rStream.ReadLE(Header.m_LoopOrder) &&
		rStream.ReadNE(Header.m_aOrders) &&
		rStream.ReadNE(Header.m_aTempos) &&
		rStream.ReadNE(Header.m_aBreaks)
	);

	const bool bExtended = Header.m_aId[0] == 'J' && Header.m_aId[1] == 'N';
	if (!bExtended && (Header.m_aId[0] != 'i' || Header.m_aId[1] != 'f'))
	{
		FLog::Error("669: Not a 669 module");
		return false;
	}
	if (Header.m_nSamples > FModuleSong_669::MAX_SAMPLES)
	{
		FLog::Error("669: %i samples, max is %i", Header.m_nSamples, FModuleSong_669::MAX_SAMPLES);
		return false;
	}
	if (Header.m_nPatterns > FModuleSong_669::MAX_PATTERNS)
	{
		FLog::Error("669: %i patterns, max is %i", Header.m_nPatterns, FModuleSong_669::MAX_PATTERNS);
		return false;
	}

	// Composer 669 plays the order list up to the first FFh
	int nOrders = 0;
	int nPatterns = Header.m_nPatterns;
	while (nOrders < FModuleSong_669::MAX_PATTERNS && Header.m_aOrders[nOrders] != C669_NO_ORDER)
		nPatterns = FMax(nPatterns, Header.m_aOrders[nOrders++] + 1);

	if (nOrders == 0)
	{
		FLog::Error("669: No orders");
		return false;
	}
	if (nPatterns > FModuleSong_669::MAX_PATTERNS)
	{
		FLog::Error("669: Pattern %i in the order list, max is %i", nPatterns - 1, FModuleSong_669::MAX_PATTERNS - 1);
		return false;
	}

	FModuleSong_669& rSong = Create<FModuleSong_669>(rResult);

	// Load samples
	rSong.AllocateInstruments<FModuleInstrument>(Header.m_nSamples);

	for (int i = 0; i < rSong.m_Instruments.GetNum(); i++)
	{
		if (!C669_LoadSample(rStream, *rSong.m_Instruments[i], rSong.m_Samples, pModuleInfo))
			return false;

		rSong.m_Instruments[i]->m_bValid = rSong.m_Instruments[i]->GetSample(0).m_bValid;
	}

	// Load patterns up to the break row and leave unsaved patterns empty
	rSong.AllocatePatterns(nPatterns);

	int nHighNotes = 0;
	for (int i = 0; i < nPatterns; i++)
	{
		const int nRows = FMin(Header.m_aBreaks[i] + 1, FModuleSong_669::NUM_ROWS);

		if (i < Header.m_nPatterns)
		{
			if (!C669_LoadPattern(rStream, rSong.m_Patterns[i], nRows, nHighNotes))
				return false;
		}
		else
		{
			rSong.m_Patterns[i].ConstructEmpty(nRows);
		}
	}

	if (nHighNotes > 0)
		FLog::Warning("669: %i notes above B-4 are ignored", nHighNotes);

	// Load sample data
	{
		bool bTruncated = false;

		for (int i = 0; i < rSong.m_Instruments.GetNum(); i++)
		{
			if (!C669_LoadSampleData(rStream, rSong.m_Instruments[i]->GetSample(0), bTruncated))
				return false;
		}

		if (bTruncated)
			FLog::Warning("669: Sample data is truncated");
	}

	// SB Pro plays channels 1, 3, 5 and 7 left and the others right
	for (int i = 0; i < FModuleSong_669::NUM_CHANNELS; i++)
		rSong.m_aInitialPanning[i] = i & 1 ? C669_PAN_RIGHT : C669_PAN_LEFT;

	for (int i = 0; i < nOrders; i++)
		rSong.m_aOrders[i] = Header.m_aOrders[i];

	FMemory::Copy(rSong.m_aPatternTempos, Header.m_aTempos, sizeof(rSong.m_aPatternTempos));

	// Loop to order 0 when Composer 669 would read past the order list
	rSong.m_bLoaded = true;
	rSong.m_nOrders = uint16(nOrders);
	rSong.m_nChannels = FModuleSong_669::NUM_CHANNELS;
	rSong.m_InitialTempo = 77;
	rSong.m_InitialSpeed = 6;							// Tempo of the pattern sets the speed on the first row
	rSong.m_InitialGlobalVolume = 64;
	rSong.m_iRestartPosition = Header.m_LoopOrder < nOrders ? Header.m_LoopOrder : 0;

	if (pModuleInfo)
	{
		pModuleInfo->m_Format = bExtended ? "669 (Unis669 Extended)" : "669 (Composer 669)";
		pModuleInfo->m_TrackerName = bExtended ? "Unis669" : "Composer 669";

		// Message is 3 lines of 36 characters and the first is the song name
		for (int i = 0; i < C669_MESSAGE_LINES; i++)
		{
			FString Line(Header.m_aMessage + i * C669_MESSAGE_LINE_LENGTH, C669_MESSAGE_LINE_LENGTH);
			Line.Replace('\0', ' ');
			Line.TrimTrailing();

			if (i == 0)
				pModuleInfo->m_Name = Line;
			if (i > 0)
				pModuleInfo->m_Comment += '\n';
			pModuleInfo->m_Comment += Line;
		}

		pModuleInfo->m_Name.Trim();
		pModuleInfo->m_Comment.TrimTrailing();
	}

	return true;
}
