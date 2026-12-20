// ----------------------------------------------------------------
// File: mod_load_ult.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/memory/memory.h>
#include <framework/base/container/array.h>
#include <framework/base/io/stream.h>
#include <framework/audio/mod/replayer/mod_load.h>
#include <framework/audio/mod/replayer/mod_util.h>
#include "mod_song_ut.h"
#include "mod_channel_ut.h"

// ULT constants
constexpr int ULT_ID_LENGTH					= 15;
constexpr int ULT_VERSION_OFFSET			= 14;
constexpr int ULT_SONG_NAME_OFFSET			= 15;
constexpr int ULT_SONG_NAME_LENGTH			= 32;
constexpr int ULT_TEXT_LINES_OFFSET			= 47;
constexpr int ULT_HEADER_SIZE				= 48;
constexpr int ULT_TEXT_LINE_LENGTH			= 32;
constexpr int ULT_SAMPLE_NAME_LENGTH		= 32;
constexpr int ULT_SAMPLE_SIZE				= 64;
constexpr int ULT_SAMPLE_C2_SIZE			= 2;			// V004 adds the C2 frequency
constexpr int ULT_ORDERS					= 256;
constexpr int ULT_PATTERN_READ_SIZE			= 0x140;		// Loader reads this much of a pattern of a channel at once
constexpr int ULT_REVERSE_SHORTENING		= 10;			// Backwards voice without loop stops 10 samples after the start
constexpr uint16 ULT_DEFAULT_C2_FREQUENCY	= 8363;
constexpr uint8 ULT_REPEAT					= 0xFC;
constexpr uint8 ULT_END_OF_ORDERS			= 0xFF;
constexpr uint8 ULT_DEFAULT_PAN				= 7;
constexpr float64 ULT_PERIOD_SCALE			= 57272720.0;	// Period is this / the frequency, which starts at the C2 frequency / 4
constexpr float64 ULT_SEMITONE_FACTOR		= 10595.0;		// Frequency grows by this / 10000 a note
constexpr float64 ULT_SEMITONE_ADD			= 5000.0;		// Frequency also grows by this / 10000 a note, which is 0.5
constexpr float64 ULT_SEMITONE_DIVISOR		= 10000.0;		// Divides the frequency after the factor and the add

// Offsets in a sample header after the names
enum
{
	ULT_SAMPLE_LOOP_START					= 44,
	ULT_SAMPLE_LOOP_END						= 48,
	ULT_SAMPLE_START						= 52,
	ULT_SAMPLE_END							= 56,
	ULT_SAMPLE_VOLUME						= 60,
	ULT_SAMPLE_BIDI							= 61,
	ULT_SAMPLE_FINETUNE						= 62,
};

// Linear volumes of the logarithmic volumes of V001
constexpr uint8 ULT_LOG_VOLUMES[256] = {
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
	0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1,
	2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3,
	3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 6, 6,
	6, 6, 6, 7, 7, 7, 8, 8, 8, 8, 9, 9, 9, 10, 10, 10,
	11, 11, 12, 9, 9, 10, 10, 10, 12, 12, 13, 13, 14, 14, 15, 15,
	16, 16, 17, 18, 19, 20, 21, 22, 22, 23, 24, 25, 26, 27, 29, 30,
	30, 31, 32, 33, 34, 35, 37, 39, 40, 41, 43, 44, 46, 47, 48, 50,
	54, 58, 62, 68, 73, 78, 83, 89, 94, 97, 101, 105, 109, 117, 121, 125,
	131, 138, 147, 154, 164, 172, 180, 188, 197, 205, 212, 220, 229, 235, 245, 255,
};

// Trackers that saved the versions V001 - V004
constexpr const char* ULT_TRACKER_NAMES[4] = {
	"Ultra Tracker 1.0 - 1.3",
	"Ultra Tracker 1.4",
	"Ultra Tracker 1.5",
	"Ultra Tracker 1.6"
};

// ----------------------------------------------------------------
// Struct:		ULT_File
// Description:	Reads the file the way the loader does, as zeros past the end
// ----------------------------------------------------------------
struct ULT_File
{
	// Returns a byte of the file
	uint8 Read8(uint32 Pos) const { return Pos < m_Size ? m_pData[Pos] : 0; }
	// Returns a word of the file
	uint16 Read16(uint32 Pos) const { return uint16(Read8(Pos) | Read8(Pos + 1) << 8); }
	// Returns a dword of the file
	uint32 Read32(uint32 Pos) const { return uint32(Read16(Pos)) | uint32(Read16(Pos + 2)) << 16; }

	const uint8* m_pData;
	uint32 m_Size;
};

// ----------------------------------------------------------------
// Function:	ULT_ReadName
// Description:	N/A
// ----------------------------------------------------------------
static FString ULT_ReadName(const ULT_File& File, const uint32 Pos, const int MaxLength)
{
	FString Name;
	for (int i = 0; i < MaxLength; i++)
	{
		const char c = char(File.Read8(Pos + uint32(i)));
		if (c == 0)
			break;
		Name += c;
	}
	Name.TrimTrailing();

	return Name;
}

// ----------------------------------------------------------------
// Function:	ULT_ComputePeriods
// Description:	Ultra Tracker computes the table in floats and truncates each period to 16 bits
// ----------------------------------------------------------------
static void ULT_ComputePeriods(const uint16 C2Frequency, uint16 aPeriods[FModuleSong_UT::NOTES])
{
	float64 Frequency = float64(C2Frequency >> 2);
	for (int i = 0; i < FModuleSong_UT::NOTES; i++)
	{
		aPeriods[i] = Frequency != 0.0 ? uint16(sint64(ULT_PERIOD_SCALE / Frequency)) : 0;
		Frequency = (Frequency * ULT_SEMITONE_FACTOR + ULT_SEMITONE_ADD) / ULT_SEMITONE_DIVISOR;
	}
}

// ----------------------------------------------------------------
// Function:	ULT_ConvertEvent
// Description:	V001 has logarithmic volumes and V001 and V002 an effect 0 without a param
// ----------------------------------------------------------------
static void ULT_ConvertEvent(const int Version, uint8 aEvent[FModuleSong_UT::CELL_SIZE])
{
	const uint8 Effects = aEvent[FModuleSong_UT::CELL_EFFECTS];

	if (Version == 1)
	{
		if (Effects >> 4 == FModuleChannel_UT::EFFECT_VOLUME)
			aEvent[FModuleSong_UT::CELL_PARAM1] = ULT_LOG_VOLUMES[aEvent[FModuleSong_UT::CELL_PARAM1]];
		if ((Effects & 0xF) == FModuleChannel_UT::EFFECT_VOLUME)
			aEvent[FModuleSong_UT::CELL_PARAM2] = ULT_LOG_VOLUMES[aEvent[FModuleSong_UT::CELL_PARAM2]];
	}

	if (Version < 3)
	{
		if (Effects >> 4 == 0)
			aEvent[FModuleSong_UT::CELL_PARAM1] = 0;
		if ((Effects & 0xF) == 0)
			aEvent[FModuleSong_UT::CELL_PARAM2] = 0;
	}
}

// ----------------------------------------------------------------
// Function:	ULT_IsOldSlide
// Description:	N/A
// ----------------------------------------------------------------
static bool ULT_IsOldSlide(const uint8 Effect)
{
	return Effect == FModuleChannel_UT::EFFECT_PORTA_UP || Effect == FModuleChannel_UT::EFFECT_PORTA_DOWN || Effect == FModuleChannel_UT::EFFECT_VOLUME_SLIDE;
}

// ----------------------------------------------------------------
// Function:	ULT_ClearOldSlides
// Description:	Before V004 1xx, 2xx and Axx with a param of 0 did nothing, where they now take the last param
// ----------------------------------------------------------------
static void ULT_ClearOldSlides(uint8* pCells)
{
	for (int Row = 0; Row < FModuleSong_UT::ROWS; Row++)
	{
		uint8* pCell = pCells + Row * FModuleSong_UT::CELL_SIZE;
		if (pCell[FModuleSong_UT::CELL_PARAM2] == 0 && ULT_IsOldSlide(pCell[FModuleSong_UT::CELL_EFFECTS] & 0xF))
			pCell[FModuleSong_UT::CELL_EFFECTS] &= 0xF0;
		if (pCell[FModuleSong_UT::CELL_PARAM1] == 0 && ULT_IsOldSlide(pCell[FModuleSong_UT::CELL_EFFECTS] >> 4))
			pCell[FModuleSong_UT::CELL_EFFECTS] &= 0x0F;
	}
}

// ----------------------------------------------------------------
// Function:	ULT_ReadTrack
// Description:	Reads 64 rows of a channel, where FCh repeats an event. Returns the position after the track
// ----------------------------------------------------------------
static uint32 ULT_ReadTrack(const ULT_File& File, uint32 Pos, const int Version, uint8* pCells, int& rnLongTracks)
{
	const uint32 Start = Pos;
	bool bLong = false;
	int Row = 0;

	while (Row < FModuleSong_UT::ROWS)
	{
		uint8 aEvent[FModuleSong_UT::CELL_SIZE];
		int nRepeats = 1;
		const bool bRepeat = File.Read8(Pos) == ULT_REPEAT;
		const uint32 Size = bRepeat ? 7 : FModuleSong_UT::CELL_SIZE;

		// Use zeros where Ultra Tracker reads stack data beyond the buffer
		if (Pos + Size - Start > ULT_PATTERN_READ_SIZE)
			bLong = true;

		if (bRepeat)
		{
			nRepeats = File.Read8(Pos + 1);
			for (int i = 0; i < FModuleSong_UT::CELL_SIZE; i++)
				aEvent[i] = bLong ? 0 : File.Read8(Pos + 2 + uint32(i));
		}
		else
		{
			for (int i = 0; i < FModuleSong_UT::CELL_SIZE; i++)
				aEvent[i] = bLong ? 0 : File.Read8(Pos + uint32(i));
		}
		Pos += Size;

		ULT_ConvertEvent(Version, aEvent);

		// Repeating past the pattern ends it
		for (int i = 0; i < nRepeats && Row < FModuleSong_UT::ROWS; i++, Row++)
			FMemory::Copy(pCells + Row * FModuleSong_UT::CELL_SIZE, aEvent, FModuleSong_UT::CELL_SIZE);
	}

	if (Version < 4)
		ULT_ClearOldSlides(pCells);
	if (bLong)
		rnLongTracks++;

	return Pos;
}

// ----------------------------------------------------------------
// Function:	ULT_MakeNote
// Description:	Shows the first effect or else the second
// ----------------------------------------------------------------
static FModuleNote ULT_MakeNote(const uint8* pCell, const int Index)
{
	FModuleNote Note;
	Note.m_Index = uint16(Index);

	const uint8 NoteNumber = pCell[FModuleSong_UT::CELL_NOTE];
	if (NoteNumber > 0 && NoteNumber <= FModuleSong_UT::NOTES)
		Note.m_NoteNumber = sint8(NoteNumber - 1);

	Note.m_iInstrument = int16(pCell[FModuleSong_UT::CELL_SAMPLE] - 1);

	const uint8 Effects = pCell[FModuleSong_UT::CELL_EFFECTS];
	if (Effects >> 4 != 0 || pCell[FModuleSong_UT::CELL_PARAM1] != 0)
	{
		Note.m_Effect = Effects >> 4;
		Note.m_EffectParam = pCell[FModuleSong_UT::CELL_PARAM1];
	}
	else
	{
		Note.m_Effect = Effects & 0xF;
		Note.m_EffectParam = pCell[FModuleSong_UT::CELL_PARAM2];
	}

	return Note;
}

// ----------------------------------------------------------------
// Function:	ULT_SetSampleData
// Description:	Reversed sample has the data from the end
// ----------------------------------------------------------------
static void ULT_SetSampleData(FModuleSample& rSample, const FArray<uint8>& Bytes, const bool b16Bit, const bool bReverse)
{
	const int nSamples = rSample.m_nSamples;

	if (b16Bit)
	{
		FArray<int16> PCM;
		PCM.SetNum(nSamples);
		for (int i = 0; i < nSamples; i++)
		{
			const int j = bReverse ? Bytes.GetNum() / 2 - 1 - i : i;
			PCM[i] = int16(Bytes[j * 2] | Bytes[j * 2 + 1] << 8);
		}

		rSample.m_Waveform.Allocate(PCM.GetPtr(), uint(nSamples));
	}
	else
	{
		FArray<int8> PCM;
		PCM.SetNum(nSamples);
		for (int i = 0; i < nSamples; i++)
			PCM[i] = int8(Bytes[bReverse ? Bytes.GetNum() - 1 - i : i]);

		rSample.m_Waveform.Allocate(PCM.GetPtr(), uint(nSamples));
	}
}

// ----------------------------------------------------------------
// Function:	ULT_SetSample
// Description:	Sets a variant of a sample, where the loop end is limited to the end of the sample
// ----------------------------------------------------------------
static void ULT_SetSample(FModuleSample& rSample, const FModuleSong_UT::LSampleHeader& Header, const FArray<uint8>& Bytes, const FModuleSong_UT::LSampleVariant Variant)
{
	using LSampleHeader = FModuleSong_UT::LSampleHeader;

	const int Length = int(Header.GetLength());
	const bool bReverse = Variant >= FModuleSong_UT::SAMPLE_VARIANT_REVERSE;
	const int nSamples = Variant == FModuleSong_UT::SAMPLE_VARIANT_REVERSE ? Length - ULT_REVERSE_SHORTENING : Length;
	if (nSamples <= 0)
		return;

	rSample.m_bValid = true;
	rSample.m_Volume = 64;
	rSample.m_Panning = 128;
	rSample.m_nSamples = nSamples;
	ULT_SetSampleData(rSample, Bytes, Header.Is16Bit(), bReverse);

	const bool bLoop = Header.m_Bidi & LSampleHeader::BIDI_LOOP && Variant != FModuleSong_UT::SAMPLE_VARIANT_NO_LOOP && Variant != FModuleSong_UT::SAMPLE_VARIANT_REVERSE;
	const bool bFlipped = Variant == FModuleSong_UT::SAMPLE_VARIANT_FLIPPED || Variant == FModuleSong_UT::SAMPLE_VARIANT_REVERSE_FLIPPED;
	const bool bBidirectional = ((Header.m_Bidi & LSampleHeader::BIDI_BIDIRECTIONAL) != 0) != bFlipped;

	// Loop of a 16-bit sample is in bytes
	const uint32 Shift = Header.Is16Bit() ? 1 : 0;
	const int LoopStart = int(FMin(Header.m_LoopStart >> Shift, uint32(Length)));
	const int LoopEnd = int(FMin(Header.m_LoopEnd >> Shift, uint32(Length)));
	if (!bLoop || LoopEnd <= LoopStart)
		return;

	rSample.m_LoopMode = bBidirectional ? FModuleWaveform::LLoopMode::BIDIRECTIONAL : FModuleWaveform::LLoopMode::FORWARD;
	rSample.m_LoopStart = bReverse ? Length - LoopEnd : LoopStart;
	rSample.m_LoopEnd = bReverse ? Length - LoopStart : LoopEnd;
}

// ----------------------------------------------------------------
// Function:	LoadULT
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSongLoader::LoadULT(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences&, FModuleInfo* pModuleInfo)
{
	using LSampleHeader = FModuleSong_UT::LSampleHeader;

	FArray<uint8> Data;
	Data.SetNum(int(rStream.GetSize() - rStream.GetPosition()));
	F_MOD_HANDLE_IO(rStream.Read(Data.GetPtr(), Data.GetNum()) == Data.GetNum());

	const ULT_File File = { Data.GetPtr(), uint32(Data.GetNum()) };
	if (File.m_Size < ULT_HEADER_SIZE || FMemory::Compare(File.m_pData, "MAS_UTrack_V00", ULT_ID_LENGTH - 1) != 0)
	{
		FLog::Error("ULT: Not an ULT module");
		return false;
	}

	const int Version = File.m_pData[ULT_VERSION_OFFSET] - '0';
	if (Version < 1 || Version > 4)
	{
		FLog::Error("ULT: Format version %c is not supported", File.m_pData[ULT_VERSION_OFFSET]);
		return false;
	}

	// V001 skips the reserved byte as bytes, the later versions as lines of song text
	const int nTextLines = Version >= 2 ? File.m_pData[ULT_TEXT_LINES_OFFSET] : 0;
	uint32 Pos = ULT_HEADER_SIZE + (Version >= 2 ? nTextLines * ULT_TEXT_LINE_LENGTH : File.m_pData[ULT_TEXT_LINES_OFFSET]);

	const int nSamples = File.Read8(Pos++);
	const uint32 SampleSize = ULT_SAMPLE_SIZE + (Version >= 4 ? ULT_SAMPLE_C2_SIZE : 0);
	const uint32 SamplesPos = Pos;
	Pos += uint32(nSamples) * SampleSize;

	const uint32 OrdersPos = Pos;
	const int nChannels = File.Read8(Pos + ULT_ORDERS) + 1;
	const int nFilePatterns = File.Read8(Pos + ULT_ORDERS + 1) + 1;
	Pos += ULT_ORDERS + 2;

	if (nChannels > FModuleSong_UT::MAX_CHANNELS)
	{
		FLog::Error("ULT: %i channels are not supported", nChannels);
		return false;
	}

	int nOrders = 0;
	int nPatterns = nFilePatterns;
	while (nOrders < ULT_ORDERS && File.Read8(OrdersPos + uint32(nOrders)) != ULT_END_OF_ORDERS)
		nPatterns = FMax(nPatterns, File.Read8(OrdersPos + uint32(nOrders++)) + 1);

	if (nOrders == 0)
	{
		FLog::Error("ULT: The order list is empty");
		return false;
	}

	FModuleSong_UT& rSong = Create<FModuleSong_UT>(rResult);

	for (int i = 0; i < FModuleSong_UT::MAX_CHANNELS; i++)
		rSong.m_aPans[i] = ULT_DEFAULT_PAN;
	if (Version >= 3)
	{
		for (int i = 0; i < nChannels; i++)
			rSong.m_aPans[i] = File.Read8(Pos++) & 0xF;
	}

	// Tracks are stored by channel, each with the patterns. An order past the patterns plays an empty one
	FArray<uint8> Cells;
	Cells.SetNum(nPatterns * nChannels * FModuleSong_UT::ROWS * FModuleSong_UT::CELL_SIZE);
	Cells.SetMemoryZero();
	int nLongTracks = 0;
	for (int iChannel = 0; iChannel < nChannels; iChannel++)
	{
		for (int iPattern = 0; iPattern < nFilePatterns; iPattern++)
		{
			uint8* pTrack = &Cells[(iChannel * nPatterns + iPattern) * FModuleSong_UT::ROWS * FModuleSong_UT::CELL_SIZE];
			Pos = ULT_ReadTrack(File, Pos, Version, pTrack, nLongTracks);
		}
	}

	if (nLongTracks > 0)
		FLog::Warning("ULT: %i tracks are longer than the loader reads", nLongTracks);
	if (nPatterns > nFilePatterns)
		FLog::Warning("ULT: Orders play patterns past the %i patterns", nFilePatterns);

	bool bSampleVariants = false;
	rSong.AllocatePatterns(nPatterns);
	rSong.m_PatternCells.SetNum(nPatterns);
	for (int iPattern = 0; iPattern < nPatterns; iPattern++)
	{
		FArray<uint8>& rCells = rSong.m_PatternCells[iPattern];
		rCells.SetNum(FModuleSong_UT::ROWS * nChannels * FModuleSong_UT::CELL_SIZE);

		FArray<FModuleNote> Notes;
		for (int Row = 0; Row < FModuleSong_UT::ROWS; Row++)
		{
			for (int iChannel = 0; iChannel < nChannels; iChannel++)
			{
				const uint8* pTrackCell = &Cells[((iChannel * nPatterns + iPattern) * FModuleSong_UT::ROWS + Row) * FModuleSong_UT::CELL_SIZE];
				const int Index = Row * nChannels + iChannel;
				FMemory::Copy(&rCells[Index * FModuleSong_UT::CELL_SIZE], pTrackCell, FModuleSong_UT::CELL_SIZE);

				const uint8 Effects = pTrackCell[FModuleSong_UT::CELL_EFFECTS];
				bSampleVariants |= Effects >> 4 == FModuleChannel_UT::EFFECT_SPECIAL || (Effects & 0xF) == FModuleChannel_UT::EFFECT_SPECIAL;

				const FModuleNote Note = ULT_MakeNote(pTrackCell, Index);
				if (!Note.IsEmpty())
					Notes.PushBack(Note);
			}
		}

		rSong.m_Patterns[iPattern].Construct(Notes, FModuleSong_UT::ROWS);
	}

	for (int i = 0; i < nOrders; i++)
		rSong.m_aOrders[i] = File.Read8(OrdersPos + uint32(i));

	// Sample headers, where the period table comes from the C2 frequency
	for (int i = 1; i <= nSamples; i++)
	{
		const uint32 p = SamplesPos + uint32(i - 1) * SampleSize;
		LSampleHeader& rHeader = rSong.m_aSampleHeaders[i];
		rHeader.m_LoopStart = File.Read32(p + ULT_SAMPLE_LOOP_START);
		rHeader.m_LoopEnd = File.Read32(p + ULT_SAMPLE_LOOP_END);
		rHeader.m_Start = File.Read32(p + ULT_SAMPLE_START);
		rHeader.m_End = File.Read32(p + ULT_SAMPLE_END);
		rHeader.m_Volume = Version == 1 ? ULT_LOG_VOLUMES[File.Read8(p + ULT_SAMPLE_VOLUME)] : File.Read8(p + ULT_SAMPLE_VOLUME);
		rHeader.m_Bidi = File.Read8(p + ULT_SAMPLE_BIDI);

		// V004 has the C2 frequency before the finetune
		const uint16 C2Frequency = Version >= 4 ? File.Read16(p + ULT_SAMPLE_FINETUNE) : ULT_DEFAULT_C2_FREQUENCY;
		rHeader.m_FineTune = int16(File.Read16(p + ULT_SAMPLE_FINETUNE + (Version >= 4 ? ULT_SAMPLE_C2_SIZE : 0)));
		ULT_ComputePeriods(C2Frequency, rHeader.m_aPeriods);
	}

	// Sample data follows in sample order, with the variants of effect 5 as further samples of the instrument
	const int nVariants = bSampleVariants ? FModuleSong_UT::NUM_SAMPLE_VARIANTS : 1;
	rSong.AllocateInstruments<FModuleInstrument>(nSamples);

	FArray<uint8> Bytes;
	bool bTruncated = false;
	int nBadSamples = 0;
	for (int i = 1; i <= nSamples; i++)
	{
		LSampleHeader& rHeader = rSong.m_aSampleHeaders[i];
		FModuleInstrument& rInstrument = GetInstrument<FModuleInstrument>(rSong, i - 1);
		rInstrument.m_bValid = true;
		rInstrument.AllocateSamples(rSong.m_Samples, nVariants);

		if (rHeader.m_End < rHeader.m_Start)
		{
			// Loader reads the rest of the file for it
			nBadSamples++;
			rHeader.m_End = rHeader.m_Start;
			Pos = File.m_Size;
			continue;
		}

		const uint32 nBytes = rHeader.GetLength() << (rHeader.Is16Bit() ? 1 : 0);
		if (nBytes == 0)
			continue;

		Bytes.SetNum(int(nBytes));
		for (uint32 j = 0; j < nBytes; j++)
			Bytes[int(j)] = File.Read8(Pos + j);
		bTruncated |= Pos + nBytes > File.m_Size;
		Pos += nBytes;

		for (int Variant = 0; Variant < nVariants; Variant++)
			ULT_SetSample(rInstrument.GetSample(Variant), rHeader, Bytes, FModuleSong_UT::LSampleVariant(Variant));
	}

	if (bTruncated)
		FLog::Warning("ULT: Sample data is truncated");
	if (nBadSamples > 0)
		FLog::Warning("ULT: %i samples end before their start", nBadSamples);

	for (int i = 0; i < nChannels; i++)
		rSong.m_aInitialPanning[i] = uint8(rSong.m_aPans[i] * 17);

	rSong.m_bSampleVariants = bSampleVariants;
	// Ultra Tracker has a GUS voice for each channel and at least 14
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
		for (int i = 0; i < nSamples; i++)
			pModuleInfo->m_InstrumentNames.PushBack(ULT_ReadName(File, SamplesPos + uint32(i) * SampleSize, ULT_SAMPLE_NAME_LENGTH));

		for (int i = 0; i < nTextLines; i++)
		{
			if (i > 0)
				pModuleInfo->m_Comment += '\n';
			pModuleInfo->m_Comment += ULT_ReadName(File, ULT_HEADER_SIZE + uint32(i * ULT_TEXT_LINE_LENGTH), ULT_TEXT_LINE_LENGTH);
		}
		pModuleInfo->m_Comment.TrimTrailing();

		pModuleInfo->m_Name = ULT_ReadName(File, ULT_SONG_NAME_OFFSET, ULT_SONG_NAME_LENGTH);
		pModuleInfo->m_Format = "ULT (Ultra Tracker)";
		pModuleInfo->m_TrackerName = ULT_TRACKER_NAMES[Version - 1];
		pModuleInfo->m_bVolumeColumn = false;
	}

	return true;
}
