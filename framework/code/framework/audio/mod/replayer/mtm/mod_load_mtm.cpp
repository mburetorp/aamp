// ----------------------------------------------------------------
// File: mod_load_mtm.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/memory/memory.h>
#include <framework/base/container/array.h>
#include <framework/base/container/flatmap.h>
#include <framework/base/io/stream.h>
#include <framework/audio/mod/replayer/mod_load.h>
#include <framework/audio/mod/replayer/mod_util.h>
#include "mod_song_mt.h"

constexpr int MTM_MAX_ORDERS = 256;

// MTM sample attribute
enum
{
	MTM_SAMPLE_ATTRIBUTE_16BIT		= F_BIT(0),
};

// ----------------------------------------------------------------
// Struct:		MTM_Header
// Description:	N/A
// ----------------------------------------------------------------
struct MTM_Header
{
	uint8 m_aId[3];					// MTM file marker
	uint8 m_Version;				// upper major, lower nibble minor version number
	char m_aSongName[20];			// ASCIIZ songname (20 bytes, 1 extra byte for termination)
	uint16 m_nTracks;				// number of tracks saved
	uint8 m_LastPattern;			// last pattern number saved
	uint8 m_LastOrder;				// last order number to play (songlength-1)
	uint16 m_CommentSize;			// length of comment field
	uint8 m_nSamples;				// number of samples saved
	uint8 m_Attribute;				// attribute byte (unused)
	uint8 m_BeatsPerTrack;
	uint8 m_nChannels;				// number of channels used
	uint8 m_aPanPositions[32];		// voice pan positions
};

// ----------------------------------------------------------------
// Struct:		MTM_Sample
// Description:	N/A
// ----------------------------------------------------------------
struct MTM_Sample
{
	char m_aName[22];
	uint32 m_Length;
	uint32 m_LoopStart;
	uint32 m_LoopEnd;
	uint8 m_FineTune;
	uint8 m_Volume;
	uint8 m_Attribute;
};

// ----------------------------------------------------------------
// Struct:		MTM_Track
// Description:	N/A
// ----------------------------------------------------------------
struct MTM_Track
{
	uint8 m_aaData[64][3];
};

// ----------------------------------------------------------------
// Function:	MTM_LoadSample
// Description:	N/A
// ----------------------------------------------------------------
static bool MTM_LoadSample(FReader& rStream, FModuleInstrument& rInstrument, FArray<FUniquePtr<FModuleSample>>& rSamples, FModuleSong_MT::LSampleHeader& rHeader, bool& rb16Bit, FModuleInfo* pInfo)
{
	// Read sample
	MTM_Sample MTMSample;
	F_MOD_HANDLE_IO(
		rStream.ReadNE(MTMSample.m_aName) &&
		rStream.ReadLE(MTMSample.m_Length) &&
		rStream.ReadLE(MTMSample.m_LoopStart) &&
		rStream.ReadLE(MTMSample.m_LoopEnd) &&
		rStream.ReadLE(MTMSample.m_FineTune) &&
		rStream.ReadLE(MTMSample.m_Volume) &&
		rStream.ReadLE(MTMSample.m_Attribute)
	);

	// Add instrument info
	if (pInfo)
	{
		FString Name(MTMSample.m_aName, sizeof(MTMSample.m_aName));
		Name.TrimTrailing();
		pInfo->m_InstrumentNames.PushBack(Name);
	}

	// MultiTracker drops a loop start past the length or the loop end and cuts the loop end at the length
	if (MTMSample.m_LoopStart > MTMSample.m_Length || MTMSample.m_LoopStart > MTMSample.m_LoopEnd)
		MTMSample.m_LoopStart = 0;
	if (MTMSample.m_LoopEnd > MTMSample.m_Length)
		MTMSample.m_LoopEnd = MTMSample.m_Length;

	// MultiTracker plays the finetune as a signed byte and the sample offsets in bytes
	rHeader.m_Length = MTMSample.m_Length;
	rHeader.m_LoopStart = MTMSample.m_LoopStart;
	rHeader.m_LoopEnd = MTMSample.m_LoopEnd;
	rHeader.m_FineTune = sint8(MTMSample.m_FineTune);
	rHeader.m_Volume = uint8(FMin(MTMSample.m_Volume, uint8(64)));

	if (MTMSample.m_Attribute & MTM_SAMPLE_ATTRIBUTE_16BIT)
	{
		// Convert byte to samples
		MTMSample.m_Length >>= 1;
		MTMSample.m_LoopStart >>= 1;
		MTMSample.m_LoopEnd >>= 1;
		rb16Bit = true;
	}
	else
	{
		rb16Bit = false;
	}

	// Allocate sample
	rInstrument.AllocateSamples(rSamples, 1);

	// Initialize sample
	FModuleSample& rSample = rInstrument.GetSample(0);
	rSample.m_bValid = true;
	rSample.m_Volume = rHeader.m_Volume;
	rSample.m_Panning = 128;
	rSample.m_nSamples = MTMSample.m_Length;
	rSample.m_LoopStart = MTMSample.m_LoopStart;
	rSample.m_LoopEnd = MTMSample.m_LoopEnd;
	rSample.m_RelativeNote	= 0;

	if (rHeader.IsLooped())
		rSample.m_LoopMode = FModuleWaveform::LLoopMode::FORWARD;
	else
		rSample.m_LoopMode = FModuleWaveform::LLoopMode::NONE;

	return true;
}

// ----------------------------------------------------------------
// Function:	MTM_LoadSampleData
// Description:	Load sample data and flag truncated samples
// ----------------------------------------------------------------
static bool MTM_LoadSampleData(FReader& rStream, FModuleSample& rSample, const bool b16Bit, bool& bTruncated)
{
	if (rSample.m_nSamples == 0)
		return true;

	// Data missing at the end of the file is silent
	const int nRead = int(FClamp((rStream.GetSize() - rStream.GetPosition()) / (b16Bit ? 2 : 1), fint(0), fint(rSample.m_nSamples)));
	if (nRead < rSample.m_nSamples)
		bTruncated = true;

	if (b16Bit)
	{
		FArray<int16> SampleData;
		SampleData.SetNum(rSample.m_nSamples);
		SampleData.SetMemoryZero();
		F_MOD_HANDLE_IO(rStream.ReadArrayLE(SampleData.GetPtr(), nRead));

		// Convert from unsigned
		for (int i = 0; i < nRead; i++)
			SampleData[i] = (uint16)SampleData[i] - 0x8000;

		rSample.m_Waveform.Allocate(SampleData.GetPtr(), rSample.m_nSamples);
	}
	else
	{
		FArray<int8> SampleData;
		SampleData.SetNum(rSample.m_nSamples);
		SampleData.SetMemoryZero();
		F_MOD_HANDLE_IO(rStream.ReadArrayNE(SampleData.GetPtr(), nRead));

		// Convert from unsigned
		for (int i = 0; i < nRead; i++)
			SampleData[i] = (uint8)SampleData[i] - 0x80;

		rSample.m_Waveform.Allocate(SampleData.GetPtr(), rSample.m_nSamples);
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	MTM_LoadPattern
// Description:	N/A
// ----------------------------------------------------------------
static bool MTM_LoadPattern(FReader& rStream, FModulePattern& rPattern, const FFixedArray<MTM_Track>& Tracks, int nChannels, bool bPlayed, FFlatMap<int, int>& rInvalidTracks)
{
	uint16 aTrackSeqData[32];
	F_MOD_HANDLE_IO(rStream.ReadArrayLE(aTrackSeqData, 32));

	FModuleNote Note;
	FArray<FModuleNote> Notes;

	for (int iRow = 0; iRow < 64; iRow++)
	{
		for (int iChannel = 0; iChannel < nChannels; iChannel++)
		{
			const uint16 iTrack = aTrackSeqData[iChannel];
			if (!Tracks.IsValidIndex(iTrack))
			{
				if (bPlayed)
					++rInvalidTracks[iTrack];
				continue;
			}

			const uint8* pNoteData = Tracks[iTrack].m_aaData[iRow];

			Note.m_NoteNumber	= (pNoteData[0] >> 2) - 1;
			Note.m_iInstrument	= (((pNoteData[0] & 3) << 4) | (pNoteData[1] >> 4)) - 1;
			Note.m_Effect		= pNoteData[1] & 0xF;
			Note.m_EffectParam	= pNoteData[2];
			Note.m_VolumeColumn	= 0;
			Note.m_Index		= uint16(iRow * nChannels + iChannel);

			if (Note.m_NoteNumber != -1)
				Note.m_NoteNumber++;

			// Only add non-empty nodes
			if (!Note.IsEmpty())
				Notes.PushBack(Note);
		}
	}

	rPattern.Construct(Notes, 64);

	return true;
}

// ----------------------------------------------------------------
// Function:	LoadMTM
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSongLoader::LoadMTM(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences&, FModuleInfo* pModuleInfo)
{
	// Read header
	MTM_Header Header;
	F_MOD_HANDLE_IO(
		rStream.ReadNE(Header.m_aId) &&
		rStream.ReadLE(Header.m_Version) &&
		rStream.ReadNE(Header.m_aSongName) &&
		rStream.ReadLE(Header.m_nTracks) &&
		rStream.ReadLE(Header.m_LastPattern) &&
		rStream.ReadLE(Header.m_LastOrder) &&
		rStream.ReadLE(Header.m_CommentSize) &&
		rStream.ReadLE(Header.m_nSamples) &&
		rStream.ReadLE(Header.m_Attribute) &&
		rStream.ReadLE(Header.m_BeatsPerTrack) &&
		rStream.ReadLE(Header.m_nChannels) &&
		rStream.ReadNE(Header.m_aPanPositions)
	);

	// Calculate the number of patterns and orders
	const int nOrders = Header.m_LastOrder + 1;
	const int nPatterns = Header.m_LastPattern + 1;

	// Check limits
	if (Header.m_nChannels == 0 || Header.m_nChannels > 32)
	{
		FLog::Error("MTM: %i channels, max is 32", Header.m_nChannels);
		return false;
	}
	if (nOrders > MTM_MAX_ORDERS)
	{
		FLog::Error("MTM: %i orders, max is %i", nOrders, MTM_MAX_ORDERS);
		return false;
	}
	if (Header.m_nSamples > FModuleSong_MT::MAX_SAMPLES)
	{
		FLog::Error("MTM: %i samples, max is %i", Header.m_nSamples, FModuleSong_MT::MAX_SAMPLES);
		return false;
	}

	FModuleSong_MT& rSong = Create<FModuleSong_MT>(rResult);

	// Load samples
	bool bSample16Bit[256] = { };

	rSong.AllocateInstruments<FModuleInstrument>(Header.m_nSamples);

	for (int i = 0; i < rSong.m_Instruments.GetNum(); i++)
	{
		if (!MTM_LoadSample(rStream, *rSong.m_Instruments[i], rSong.m_Samples, rSong.m_aSampleHeaders[i], bSample16Bit[i], pModuleInfo))
			return false;

		rSong.m_Instruments[i]->m_bValid = rSong.m_Instruments[i]->GetSample(0).m_bValid;
	}

	// Read pattern orders
	uint8 aOrders[128];
	F_MOD_HANDLE_IO(rStream.ReadArrayNE(aOrders, 128));
	for (int i = 0; i < 128; i++)
		rSong.m_aOrders[i] = aOrders[i];

	// Read tracks
	FFixedArray<MTM_Track> Tracks(Header.m_nTracks + 1);
	FMemory::Zero(&Tracks[0], sizeof(MTM_Track)); // Track 0 is the empty track

	for (int i = 1; i < Tracks.GetNum(); i++)
		F_MOD_HANDLE_IO(rStream.Read(Tracks[i].m_aaData, 64*3) == 64*3);

	// Load patterns
	{
		rSong.AllocatePatterns(nPatterns);

		bool bOrderPlayed[256] = { };
		for (int i = 0; i < nOrders; i++)
			bOrderPlayed[rSong.m_aOrders[i]] = true;

		FFlatMap<int, int> InvalidTracks;
		for (int i = 0; i < nPatterns; i++)
		{
			if (!MTM_LoadPattern(rStream, rSong.m_Patterns[i], Tracks, Header.m_nChannels, bOrderPlayed[i], InvalidTracks))
				return false;
		}

		for (auto It = InvalidTracks.GetIterator(); It.IsValid(); ++It)
			FLog::Warning("MTM: Track index %i out-of-range (%i times)", It.GetKey(), *It);
	}

	// Read comment
	if (pModuleInfo)
	{
		pModuleInfo->m_Comment.SetLength(Header.m_CommentSize);
		F_MOD_HANDLE_IO(rStream.ReadArrayNE(pModuleInfo->m_Comment.GetPtr(), Header.m_CommentSize));
	}
	else
		F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::CURRENT, Header.m_CommentSize));

	// Load sample data
	{
		bool bTruncated = false;

		for (int i = 0; i < rSong.m_Instruments.GetNum(); i++)
		{
			if (!MTM_LoadSampleData(rStream, rSong.m_Instruments[i]->GetSample(0), bSample16Bit[i], bTruncated))
				return false;
		}

		if (bTruncated)
			FLog::Warning("MTM: Sample data is truncated");
	}

	// Set initial panning
	for (int i = 0; i < Header.m_nChannels; i++)
		rSong.m_aInitialPanning[i] = uint8((Header.m_aPanPositions[i] & 0xF) * 17);

	// Initialize
	rSong.m_bLoaded = true;
	rSong.m_nOrders = uint16(nOrders);
	rSong.m_nChannels = Header.m_nChannels;
	rSong.m_InitialTempo = 122;
	rSong.m_InitialSpeed = 6;
	rSong.m_InitialGlobalVolume = 64;
	rSong.m_iRestartPosition = 0;

	// Module info
	if (pModuleInfo)
	{
		pModuleInfo->m_Name = FString(Header.m_aSongName, sizeof(Header.m_aSongName));
		pModuleInfo->m_Format = "MTM (MultiTracker Module)";
		pModuleInfo->m_TrackerName = "MultiTracker Module Editor";
		pModuleInfo->m_bVolumeColumn = false;
		pModuleInfo->m_Name.Replace('\0', ' ');
		pModuleInfo->m_Name.Trim();

		// Comment rows hold up to 40 characters with null padding on short rows
		for (int i = (pModuleInfo->m_Comment.GetLength() - 1) / 40 * 40; i > 0; i -= 40)
			pModuleInfo->m_Comment.InsertAt(i, '\n');

		// Replace the padding with spaces
		pModuleInfo->m_Comment.Replace('\0', ' ');
		pModuleInfo->m_Comment.TrimTrailing();
	}

	return true;
}
