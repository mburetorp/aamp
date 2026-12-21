// ----------------------------------------------------------------
// File: mod_load_dmf.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/memory/memory.h>
#include <framework/base/container/array.h>
#include <framework/base/io/stream.h>
#include <framework/audio/mod/replayer/mod_load.h>
#include <framework/audio/mod/replayer/mod_util.h>
#include "mod_song_xt.h"

// DMF constants
constexpr int DMF_ID_LENGTH					= 4;
constexpr int DMF_VERSION_OFFSET			= 4;
constexpr int DMF_TRACKER_NAME_OFFSET		= 5;
constexpr int DMF_TRACKER_NAME_LENGTH		= 8;
constexpr int DMF_SONG_NAME_OFFSET			= 13;
constexpr int DMF_SONG_NAME_LENGTH			= 30;
constexpr int DMF_HEADER_SIZE				= 66;
constexpr int DMF_CHUNK_HEADER_SIZE			= 8;
constexpr int DMF_MESSAGE_LINE_LENGTH		= 40;
constexpr int DMF_OLD_SAMPLE_NAME_LENGTH	= 30;			// Before version 2 the sample names have no length
constexpr int DMF_LIBRARY_NAME_LENGTH		= 8;			// Version 8 adds the library name of a sample
constexpr int DMF_MAX_NODES					= 256;			// Unpacker has room for this many nodes
constexpr int DMF_C3_PITCH					= 37 << 4;		// Pitch of C-3, where the factor is 1024
constexpr int DMF_PITCHES_PER_OCTAVE		= 12 << 4;
constexpr int DMF_LOW_PITCHES				= 16;			// Pitches below C-0 have the factor of 127
constexpr uint8 DMF_NOTE_OFF				= 0xFF;
constexpr uint8 DMF_SAMPLE_LOOP				= F_BIT(0);
constexpr uint8 DMF_SAMPLE_16BIT			= F_BIT(1);
constexpr uint8 DMF_SAMPLE_PACKED			= F_BIT(2);
constexpr uint8 DMF_SAMPLE_LIBRARY			= F_BIT(7);
constexpr uint16 DMF_NO_NODE				= 0xFFFF;
constexpr uint16 DMF_LOW_PITCH_FACTOR		= 127;
constexpr float64 DMF_PITCH_FACTOR_C3		= 1024.0;

// ----------------------------------------------------------------
// Struct:		DMF_File
// Description:	DMF reader with zero padding
// ----------------------------------------------------------------
struct DMF_File
{
	// Returns a byte of the file
	uint8 Read8(uint32 Pos) const { return Pos < m_Size ? m_pData[Pos] : 0; }
	// Returns a word of the file
	uint16 Read16(uint32 Pos) const { return uint16(Read8(Pos) | Read8(Pos + 1) << 8); }
	// Returns a dword of the file
	uint32 Read32(uint32 Pos) const { return uint32(Read16(Pos)) | uint32(Read16(Pos + 2)) << 16; }
	// Returns true if the bytes at a position are an ID
	bool IsID(uint32 Pos, const char* pID) const { return Pos + DMF_ID_LENGTH <= m_Size && FMemory::Compare(m_pData + Pos, pID, DMF_ID_LENGTH) == 0; }

	const uint8* m_pData;
	uint32 m_Size;
};

// ----------------------------------------------------------------
// Struct:		DMF_BitReader
// Description:	Reads the bits of a packed sample from the lowest bit up, as zeros past the end of the file
// ----------------------------------------------------------------
struct DMF_BitReader
{
	// Returns the next bit
	uint32 ReadBit();
	// Returns the next bits, the first bit lowest
	uint32 ReadBits(int nBits);

	const DMF_File* m_pFile;
	uint32 m_Pos;
	uint32 m_Bits = 0;
	int m_nBits = 0;
};

// ----------------------------------------------------------------
// Struct:		DMF_Node
// Description:	Node of the Huffman tree of a packed sample
// ----------------------------------------------------------------
struct DMF_Node
{
	uint16 m_Left = DMF_NO_NODE;
	uint16 m_Right = DMF_NO_NODE;
	uint8 m_Value = 0;
};

// ----------------------------------------------------------------
// Struct:		DMF_Pattern
// Description:	Pattern as the file has it
// ----------------------------------------------------------------
struct DMF_Pattern
{
	uint32 m_Pos = 0;
	uint32 m_Size = 0;
	uint16 m_nRows = 0;
	uint8 m_nTracks = 0;
	uint8 m_Beat = 0;
};

// ----------------------------------------------------------------
// Struct:		DMF_Sample
// Description:	Sample header as the file has it
// ----------------------------------------------------------------
struct DMF_Sample
{
	FString m_Name;
	uint32 m_Length = 0;			// In bytes
	uint32 m_LoopStart = 0;
	uint32 m_LoopEnd = 0;
	uint16 m_C3Frequency = 0;
	uint8 m_Volume = 0;
	uint8 m_Flags = 0;
};

// ----------------------------------------------------------------
// Function:	ReadBit
// Description:	N/A
// ----------------------------------------------------------------
uint32 DMF_BitReader::ReadBit()
{
	if (m_nBits == 0)
	{
		m_Bits = m_pFile->Read32(m_Pos);
		m_Pos += 4;
		m_nBits = 32;
	}

	const uint32 Bit = m_Bits & 1;
	m_Bits >>= 1;
	m_nBits--;

	return Bit;
}

// ----------------------------------------------------------------
// Function:	ReadBits
// Description:	N/A
// ----------------------------------------------------------------
uint32 DMF_BitReader::ReadBits(const int nBits)
{
	uint32 Value = 0;
	for (int i = 0; i < nBits; i++)
		Value |= ReadBit() << i;

	return Value;
}

// ----------------------------------------------------------------
// Function:	DMF_ReadName
// Description:	N/A
// ----------------------------------------------------------------
static FString DMF_ReadName(const DMF_File& File, const uint32 Pos, const int MaxLength)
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
// Function:	DMF_ReadNode
// Description:	Read a node and both subtrees in left-to-right order
// ----------------------------------------------------------------
static void DMF_ReadNode(DMF_BitReader& rReader, FArray<DMF_Node>& rNodes)
{
	const int iNode = rNodes.GetNum();
	if (iNode >= DMF_MAX_NODES)
		return;

	rNodes.PushBack(DMF_Node());
	rNodes[iNode].m_Value = uint8(rReader.ReadBits(7));
	const bool bLeft = rReader.ReadBit() != 0;
	const bool bRight = rReader.ReadBit() != 0;

	if (bLeft)
	{
		rNodes[iNode].m_Left = uint16(rNodes.GetNum());
		DMF_ReadNode(rReader, rNodes);
	}
	if (bRight)
	{
		rNodes[iNode].m_Right = uint16(rNodes.GetNum());
		DMF_ReadNode(rReader, rNodes);
	}
}

// ----------------------------------------------------------------
// Function:	DMF_Unpack
// Description:	N/A
// ----------------------------------------------------------------
static void DMF_Unpack(const DMF_File& File, const uint32 Pos, FArray<uint8>& rBytes)
{
	DMF_BitReader Reader = { &File, Pos };
	FArray<DMF_Node> Nodes;
	DMF_ReadNode(Reader, Nodes);

	uint8 Value = 0;
	for (uint8& rByte : rBytes)
	{
		const bool bNegative = Reader.ReadBit() != 0;
		int iNode = 0;
		while (Nodes[iNode].m_Left != DMF_NO_NODE || Nodes[iNode].m_Right != DMF_NO_NODE)
		{
			const uint16 iNext = Reader.ReadBit() ? Nodes[iNode].m_Right : Nodes[iNode].m_Left;
			if (iNext >= Nodes.GetNum())
				break;
			iNode = iNext;
		}

		const uint8 Delta = Nodes[iNode].m_Value;
		Value = uint8(Value + (bNegative ? ~Delta : Delta));
		rByte = Value;
	}
}

// ----------------------------------------------------------------
// Function:	DMF_ReadPattern
// Description:	N/A
// ----------------------------------------------------------------
static void DMF_ReadPattern(const DMF_File& File, const DMF_Pattern& Pattern, const int nRows, const int nTracks, FArray<uint8>& rCells)
{
	constexpr int CELL_SIZE = FModuleSong_XT::CELL_SIZE;
	constexpr int GLOBAL_SIZE = FModuleSong_XT::GLOBAL_SIZE;
	using LSong = FModuleSong_XT;

	const int RowSize = GLOBAL_SIZE + nTracks * CELL_SIZE;
	rCells.SetNum(nRows * RowSize);
	rCells.SetMemoryZero();

	const uint32 End = Pattern.m_Pos + Pattern.m_Size;
	uint32 Pos = Pattern.m_Pos;
	auto Read = [&]() { return Pos < End ? File.Read8(Pos++) : uint8(0); };

	int GlobalCounter = 0;
	int aCounters[256] = {};
	for (int Row = 0; Row < nRows; Row++)
	{
		uint8* pRow = &rCells[Row * RowSize];

		if (GlobalCounter > 0)
		{
			GlobalCounter--;
		}
		else
		{
			uint8 Effect = Read();
			if (Effect & LSong::INFO_COUNTER)
				GlobalCounter = Read();
			Effect &= ~LSong::INFO_COUNTER;
			if (Effect != 0)
			{
				pRow[LSong::GLOBAL_EFFECT] = Effect;
				pRow[LSong::GLOBAL_DATA] = Read();
			}
		}

		// Tracks past the track count are read but not kept
		for (int iTrack = 0; iTrack < Pattern.m_nTracks; iTrack++)
		{
			if (aCounters[iTrack] > 0)
			{
				aCounters[iTrack]--;
				continue;
			}

			uint8 aCell[CELL_SIZE] = {};
			const uint8 Info = Read();
			if (Info & LSong::INFO_COUNTER)
				aCounters[iTrack] = Read();
			aCell[LSong::CELL_INFO] = Info & ~LSong::INFO_COUNTER;
			if (Info & LSong::INFO_INSTRUMENT)
				aCell[LSong::CELL_INSTRUMENT] = Read();
			if (Info & LSong::INFO_NOTE)
				aCell[LSong::CELL_NOTE] = Read();
			if (Info & LSong::INFO_VOLUME)
				aCell[LSong::CELL_VOLUME] = Read();
			if (Info & LSong::INFO_INSTRUMENT_EFFECT)
			{
				aCell[LSong::CELL_INSTRUMENT_EFFECT] = Read();
				aCell[LSong::CELL_INSTRUMENT_DATA] = Read();
			}
			if (Info & LSong::INFO_NOTE_EFFECT)
			{
				aCell[LSong::CELL_NOTE_EFFECT] = Read();
				aCell[LSong::CELL_NOTE_DATA] = Read();
			}
			if (Info & LSong::INFO_VOLUME_EFFECT)
			{
				aCell[LSong::CELL_VOLUME_EFFECT] = Read();
				aCell[LSong::CELL_VOLUME_DATA] = Read();
			}

			if (iTrack < nTracks)
				FMemory::Copy(pRow + GLOBAL_SIZE + iTrack * CELL_SIZE, aCell, CELL_SIZE);
		}
	}
}

// ----------------------------------------------------------------
// Function:	DMF_MakeNote
// Description:	Select the effect to display for this note
// ----------------------------------------------------------------
static FModuleNote DMF_MakeNote(const uint8* pCell, const int Index)
{
	using LSong = FModuleSong_XT;

	FModuleNote Note;
	Note.m_Index = uint16(Index);

	const uint8 Info = pCell[LSong::CELL_INFO];
	if (Info & LSong::INFO_NOTE)
	{
		const uint8 NoteNumber = pCell[LSong::CELL_NOTE];
		if (NoteNumber == DMF_NOTE_OFF)
			Note.m_NoteNumber = F_MOD_NOTE_KEY_OFF;
		else if (NoteNumber > 0 && NoteNumber <= F_MOD_MAX_NOTES)
			Note.m_NoteNumber = sint8(NoteNumber - 1);
	}

	if (Info & LSong::INFO_INSTRUMENT)
		Note.m_iInstrument = int16(pCell[LSong::CELL_INSTRUMENT] - 1);
	if (Info & LSong::INFO_VOLUME)
		Note.m_VolumeColumn = pCell[LSong::CELL_VOLUME];

	constexpr int EFFECT_OFFSETS[3] = { LSong::CELL_NOTE_EFFECT, LSong::CELL_VOLUME_EFFECT, LSong::CELL_INSTRUMENT_EFFECT };
	for (const int Offset : EFFECT_OFFSETS)
	{
		if (pCell[Offset] & 0xF)
		{
			Note.m_Effect = pCell[Offset] & 0xF;
			Note.m_EffectParam = pCell[Offset + 1];
			break;
		}
	}

	return Note;
}

// ----------------------------------------------------------------
// Function:	DMF_SmoothLoop
// Description:	Blend the ends of an 8-bit sample loop as in X-Tracker
// ----------------------------------------------------------------
static void DMF_SmoothLoop(FArray<uint8>& rBytes, const uint32 LoopStart, const uint32 LoopEnd)
{
	if (LoopEnd < 2 || LoopStart + 1 >= uint32(rBytes.GetNum()))
		return;

	const int Start = rBytes[int(LoopStart + 1)] ^ 0x80;
	const int End = rBytes[int(LoopEnd - 2)] ^ 0x80;
	rBytes[int(LoopStart)] = uint8(((Start * 2 + End) / 3) ^ 0x80);
	rBytes[int(LoopEnd - 1)] = uint8(((Start + End * 2) / 3) ^ 0x80);
}

// ----------------------------------------------------------------
// Function:	DMF_SetSample
// Description:	N/A
// ----------------------------------------------------------------
static void DMF_SetSample(FModuleSample& rSample, const FModuleSong_XT::LSampleHeader& Header, const FArray<uint8>& Bytes, const bool b16Bit)
{
	const int nSamples = int(Header.m_Length);
	rSample.m_bValid = true;
	rSample.m_Volume = 64;
	rSample.m_Panning = 128;
	rSample.m_nSamples = nSamples;

	if (b16Bit)
	{
		FArray<int16> PCM;
		PCM.SetNum(nSamples);
		for (int i = 0; i < nSamples; i++)
			PCM[i] = int16(Bytes[i * 2] | Bytes[i * 2 + 1] << 8);
		rSample.m_Waveform.Allocate(PCM.GetPtr(), uint(nSamples));
	}
	else
	{
		rSample.m_Waveform.Allocate(reinterpret_cast<const int8*>(Bytes.GetPtr()), uint(nSamples));
	}

	if (Header.m_bLoop)
	{
		rSample.m_SustainLoopMode = FModuleWaveform::LLoopMode::FORWARD;
		rSample.m_SustainLoopStart = int(Header.m_LoopStart);
		rSample.m_SustainLoopEnd = int(Header.m_LoopEnd);
	}
}

// ----------------------------------------------------------------
// Function:	DMF_ComputePitchFactors
// Description:	Build the X-Tracker pitch table with C-3 at 1024
// ----------------------------------------------------------------
static void DMF_ComputePitchFactors(uint16 aFactors[FModuleSong_XT::NUM_PITCHES])
{
	aFactors[0] = 0;
	for (int i = 1; i < FModuleSong_XT::NUM_PITCHES; i++)
	{
		const float64 Factor = DMF_PITCH_FACTOR_C3 * FMath::Exp2(float64(i - DMF_C3_PITCH) / float64(DMF_PITCHES_PER_OCTAVE));
		aFactors[i] = i < DMF_LOW_PITCHES ? DMF_LOW_PITCH_FACTOR : uint16(FMin(sint64(Factor + 0.5), sint64(0xFFFF)));
	}
}

// ----------------------------------------------------------------
// Function:	LoadDMF
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSongLoader::LoadDMF(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences&, FModuleInfo* pModuleInfo)
{
	using LSampleHeader = FModuleSong_XT::LSampleHeader;

	FArray<uint8> Data;
	Data.SetNum(int(rStream.GetSize() - rStream.GetPosition()));
	F_MOD_HANDLE_IO(rStream.Read(Data.GetPtr(), Data.GetNum()) == Data.GetNum());

	const DMF_File File = { Data.GetPtr(), uint32(Data.GetNum()) };
	if (File.m_Size < DMF_HEADER_SIZE || !File.IsID(0, "DDMF"))
	{
		FLog::Error("DMF: Not a DMF module");
		return false;
	}

	const int Version = File.m_pData[DMF_VERSION_OFFSET];
	FArray<uint16> Orders;
	FArray<DMF_Pattern> Patterns;
	FArray<DMF_Sample> Samples;
	int LoopStart = 0;
	int LoopEnd = 0;
	uint32 MessagePos = 0;
	uint32 MessageSize = 0;
	uint32 SampleDataPos = 0;
	bool bTruncated = false;

	uint32 Pos = DMF_HEADER_SIZE;
	while (Pos + DMF_ID_LENGTH <= File.m_Size && !File.IsID(Pos, "ENDE"))
	{
		uint32 Size = File.Read32(Pos + DMF_ID_LENGTH);
		const uint32 Body = Pos + DMF_CHUNK_HEADER_SIZE;
		if (Body + Size > File.m_Size)
			bTruncated = true;

		if (File.IsID(Pos, "CMSG"))
		{
			// Filler byte comes first
			MessagePos = Body + 1;
			MessageSize = Size > 0 ? Size - 1 : 0;
		}
		else if (File.IsID(Pos, "SEQU"))
		{
			int nOrders = int(Size / 2);
			uint32 OrdersPos = Body;
			if (Version >= 4)
			{
				LoopStart = File.Read16(Body);
				LoopEnd = File.Read16(Body + 2);
				OrdersPos += 4;
				// Version 4 excludes both loop positions from the SEQU size
				if (Version == 4)
					Size += 4;
				else
					nOrders -= 2;
			}
			else
			{
				// Ignore the version 3 loop start
				if (Version == 3)
				{
					OrdersPos += 2;
					nOrders--;
				}
				LoopStart = 0;
				LoopEnd = nOrders - 1;
			}

			Orders.SetNum(FMax(nOrders, 0));
			for (int i = 0; i < Orders.GetNum(); i++)
				Orders[i] = File.Read16(OrdersPos + uint32(i * 2));
		}
		else if (File.IsID(Pos, "PATT"))
		{
			const int nPatterns = File.Read16(Body);
			uint32 p = Body + 3;
			Patterns.SetNum(nPatterns);
			for (DMF_Pattern& rPattern : Patterns)
			{
				rPattern.m_nTracks = File.Read8(p);
				// Before version 3 the header has two more bytes and before version 6 no beat
				rPattern.m_Beat = Version > 2 ? File.Read8(p + 1) : 0;
				if (Version < 6)
					rPattern.m_Beat = 0;
				p += Version > 2 ? 2 : 3;
				rPattern.m_nRows = File.Read16(p);
				rPattern.m_Size = File.Read32(p + 2);
				rPattern.m_Pos = p + 6;
				p = rPattern.m_Pos + rPattern.m_Size;
			}
		}
		else if (File.IsID(Pos, "SMPI"))
		{
			const int nSamples = File.Read8(Body);
			uint32 p = Body + 1;
			Samples.SetNum(nSamples);
			for (DMF_Sample& rSample : Samples)
			{
				const int NameLength = Version >= 2 ? File.Read8(p++) : DMF_OLD_SAMPLE_NAME_LENGTH;
				rSample.m_Name = DMF_ReadName(File, p, NameLength);
				p += uint32(NameLength);
				rSample.m_Length = File.Read32(p);
				rSample.m_LoopStart = File.Read32(p + 4);
				rSample.m_LoopEnd = File.Read32(p + 8);
				rSample.m_C3Frequency = File.Read16(p + 12);
				rSample.m_Volume = File.Read8(p + 14);
				rSample.m_Flags = File.Read8(p + 15);
				// Library name, the filler and the checksum follow
				p += 16 + (Version > 7 ? DMF_LIBRARY_NAME_LENGTH : 0) + (Version >= 2 ? 6 : 2);
			}
		}
		else if (File.IsID(Pos, "SMPD"))
		{
			SampleDataPos = Body;
		}

		Pos = Body + Size;
	}

	if (Orders.IsEmpty() || Patterns.IsEmpty())
	{
		FLog::Error("DMF: The module has no %s", Orders.IsEmpty() ? "orders" : "patterns");
		return false;
	}

	if (bTruncated)
		FLog::Warning("DMF: The module is truncated");

	FModuleSong_XT& rSong = Create<FModuleSong_XT>(rResult);

	// X-Tracker has a voice for each track of the widest pattern
	int nChannels = 1;
	for (const DMF_Pattern& Pattern : Patterns)
		nChannels = FMax(nChannels, int(Pattern.m_nTracks));
	if (nChannels > FModuleSong_XT::MAX_TRACKS)
	{
		FLog::Warning("DMF: %i tracks, only %i play", nChannels, FModuleSong_XT::MAX_TRACKS);
		nChannels = FModuleSong_XT::MAX_TRACKS;
	}

	// Pattern of 0 rows plays the first row
	const int nPatterns = Patterns.GetNum();
	rSong.AllocatePatterns(nPatterns);
	rSong.m_PatternCells.SetNum(nPatterns);
	rSong.m_PatternTracks.SetNum(nPatterns);
	rSong.m_PatternBeats.SetNum(nPatterns);
	for (int iPattern = 0; iPattern < nPatterns; iPattern++)
	{
		const DMF_Pattern& Pattern = Patterns[iPattern];
		const int nRows = FMax(int(Pattern.m_nRows), 1);
		const int nTracks = FMin(int(Pattern.m_nTracks), nChannels);
		FArray<uint8>& rCells = rSong.m_PatternCells[iPattern];
		DMF_ReadPattern(File, Pattern, nRows, nTracks, rCells);
		rSong.m_PatternTracks[iPattern] = uint8(nTracks);
		rSong.m_PatternBeats[iPattern] = Pattern.m_Beat;

		FArray<FModuleNote> Notes;
		for (int Row = 0; Row < nRows; Row++)
		{
			for (int iTrack = 0; iTrack < nTracks; iTrack++)
			{
				const FModuleNote Note = DMF_MakeNote(rSong.GetCell(iPattern, Row, iTrack), Row * nChannels + iTrack);
				if (!Note.IsEmpty())
					Notes.PushBack(Note);
			}
		}

		rSong.m_Patterns[iPattern].Construct(Notes, nRows);
	}

	int nOrders = Orders.GetNum();
	if (nOrders > F_MOD_MAX_ORDERS)
	{
		FLog::Warning("DMF: %i orders, only %i play", nOrders, F_MOD_MAX_ORDERS);
		nOrders = F_MOD_MAX_ORDERS;
	}

	int nBadOrders = 0;
	for (int i = 0; i < nOrders; i++)
	{
		nBadOrders += Orders[i] >= nPatterns ? 1 : 0;
		rSong.m_aOrders[i] = Orders[i];
	}
	if (nBadOrders > 0)
		FLog::Warning("DMF: %i orders play patterns past the %i patterns", nBadOrders, nPatterns);

	// Samples are in GUS memory after the loop checks of X-Tracker, in samples for 16-bit samples
	const int nSamples = FMin(Samples.GetNum(), FModuleSong_XT::MAX_SAMPLES);
	rSong.AllocateInstruments<FModuleInstrument>(nSamples);

	FArray<uint8> Bytes;
	int nBadSamples = 0;
	int nMissingSamples = 0;
	Pos = SampleDataPos;
	for (int i = 0; i < nSamples && SampleDataPos != 0; i++)
	{
		DMF_Sample& rFileSample = Samples[i];
		FModuleInstrument& rInstrument = GetInstrument<FModuleInstrument>(rSong, i);
		rInstrument.m_bValid = true;
		rInstrument.AllocateSamples(rSong.m_Samples, 1);

		// Samples from one past the end of the file have no data
		const uint32 StoredSize = File.Read32(Pos);
		const uint32 SamplePos = Pos + 4;
		if (SamplePos > File.m_Size || StoredSize > File.m_Size - SamplePos)
		{
			nMissingSamples = nSamples - i;
			break;
		}
		Pos = SamplePos + StoredSize;

		const uint32 Length = rFileSample.m_Length;
		if (Length == 0 || rFileSample.m_Flags & DMF_SAMPLE_LIBRARY)
			continue;

		// X-Tracker stops loading at an unpacked sample of another length
		if ((rFileSample.m_Flags & DMF_SAMPLE_PACKED) == 0 && StoredSize != Length)
		{
			nBadSamples = nSamples - i;
			break;
		}

		uint32 SampleLoopEnd = rFileSample.m_LoopEnd;
		uint32 SampleLoopStart = rFileSample.m_LoopStart;
		bool bLoop = (rFileSample.m_Flags & DMF_SAMPLE_LOOP) != 0;
		if (SampleLoopEnd > Length)
			SampleLoopEnd = Length - 1;
		if (SampleLoopStart > Length)
			SampleLoopStart = 0;
		if (SampleLoopStart >= SampleLoopEnd)
			bLoop = false;

		Bytes.SetNum(int(Length));
		if (rFileSample.m_Flags & DMF_SAMPLE_PACKED)
		{
			DMF_Unpack(File, SamplePos, Bytes);
		}
		else
		{
			for (uint32 j = 0; j < Length; j++)
				Bytes[int(j)] = File.Read8(SamplePos + j);
		}

		const bool b16Bit = (rFileSample.m_Flags & DMF_SAMPLE_16BIT) != 0;
		const uint32 Shift = b16Bit ? 1 : 0;
		if (bLoop && !b16Bit)
			DMF_SmoothLoop(Bytes, SampleLoopStart, SampleLoopEnd);

		LSampleHeader& rHeader = rSong.m_aSampleHeaders[i + 1];
		rHeader.m_Length = Length >> Shift;
		rHeader.m_LoopStart = SampleLoopStart >> Shift;
		rHeader.m_LoopEnd = SampleLoopEnd >> Shift;
		rHeader.m_C3Frequency = rFileSample.m_C3Frequency;
		rHeader.m_Volume = rFileSample.m_Volume;
		rHeader.m_bLoop = bLoop && rHeader.m_LoopStart < rHeader.m_LoopEnd;
		rHeader.m_bData = rHeader.m_Length > 0;
		if (rHeader.m_bData)
			DMF_SetSample(rInstrument.GetSample(0), rHeader, Bytes, b16Bit);
	}

	if (nBadSamples > 0)
		FLog::Warning("DMF: %i samples are not loaded after a sample of the wrong size", nBadSamples);
	if (nMissingSamples > 0)
		FLog::Warning("DMF: %i samples are past the end of the file", nMissingSamples);

	// Tracks alternate right and left from track 0
	for (int i = 0; i < nChannels; i++)
		rSong.m_aInitialPanning[i] = uint8(i & 1 ? 0 : 255);

	DMF_ComputePitchFactors(rSong.m_aPitchFactors);
	rSong.m_GusRate = FModuleUtil::GetGusRate(nChannels);
	rSong.m_LoopEnd = uint16(FClamp(LoopEnd, 0, nOrders - 1));
	rSong.m_bLoaded = true;
	rSong.m_nOrders = uint16(nOrders);
	rSong.m_nChannels = uint8(nChannels);
	rSong.m_InitialTempo = 184;
	rSong.m_InitialSpeed = 9;
	rSong.m_InitialGlobalVolume = 64;
	rSong.m_iRestartPosition = uint16(FClamp(LoopStart, 0, nOrders - 1));

	if (pModuleInfo)
	{
		for (int i = 0; i < nSamples; i++)
			pModuleInfo->m_InstrumentNames.PushBack(Samples[i].m_Name);

		for (uint32 Line = 0; Line * DMF_MESSAGE_LINE_LENGTH < MessageSize; Line++)
		{
			if (Line > 0)
				pModuleInfo->m_Comment += '\n';
			const uint32 LinePos = MessagePos + Line * DMF_MESSAGE_LINE_LENGTH;
			pModuleInfo->m_Comment += DMF_ReadName(File, LinePos, int(FMin(uint32(DMF_MESSAGE_LINE_LENGTH), MessageSize - Line * DMF_MESSAGE_LINE_LENGTH)));
		}
		pModuleInfo->m_Comment.TrimTrailing();

		const FString TrackerName = DMF_ReadName(File, DMF_TRACKER_NAME_OFFSET, DMF_TRACKER_NAME_LENGTH);
		pModuleInfo->m_Name = DMF_ReadName(File, DMF_SONG_NAME_OFFSET, DMF_SONG_NAME_LENGTH);
		pModuleInfo->m_Format = "DMF (X-Tracker)";
		pModuleInfo->m_TrackerName = TrackerName == "XTRACKER" ? FString("X-Tracker") : TrackerName;
	}

	return true;
}
