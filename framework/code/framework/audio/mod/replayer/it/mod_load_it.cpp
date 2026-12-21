// ----------------------------------------------------------------
// File: mod_load_it.cpp
//
// Supported extensions:
// - Up to 255 instruments and samples (IT2 has 99)
// - Patterns of 1 - 1024 rows (IT2 edits 32 - 200)
// - Stereo samples (bit 2) with left channel playback in IT2
// - ModPlug ADPCM samples (convert 0xFF) of 8-bit mono samples
//
// Non-supported extensions:
// - ModPlug ADPCM samples (convert 0xFF) that are 16-bit or stereo are skipped
// - Pattern channels above 64 are skipped
// - Sample numbers above 255 in the instrument keyboard (MPTX / XTPM) are ignored
// - ModPlug chunks (PNAM, CNAM, CHFX, FXnn) and OpenMPT instrument and song extensions are ignored
// - The extended filter range (song flag bit 12) is ignored
// - ModPlug S9x additions (S90, S9E, S9F and others), smooth MIDI macros (\xx), parameter extension (#xx) and volume column offset are not supported
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/container/array.h>
#include <framework/base/cpu/numericlimits.h>
#include <framework/base/io/stream.h>
#include <framework/audio/mod/replayer/mod_load.h>
#include <framework/audio/mod/replayer/mod_util.h>
#include "mod_song_it.h"
#include "mod_channel_it.h"
#include "mod_sequencer_it.h"

// IT constants
constexpr int IT_MAX_INSTRUMENTS			= 255;			// IT2 has 99 instruments and samples and more is a ModPlug Tracker extension
constexpr int IT_MAX_SAMPLES				= 255;
constexpr int IT_MAX_ORDERS					= 256;
constexpr int IT_MAX_ROWS					= 1024;			// Note indices are 16 bit, 1023 * 64 + 63 = 65535
constexpr int IT_MAX_MESSAGE_LENGTH			= 8000;
constexpr int IT_MAX_SAMPLE_LENGTH			= 0x10000000;
constexpr int IT_MIN_TEMPO					= 31;
constexpr int IT_SAMPLE_CHUNK_SIZE			= 32768;
constexpr int IT_PATTERN_CHANNEL_MASK		= 0x7F;
constexpr int IT_PATTERN_NEW_MASK			= F_BIT(7);
constexpr int IT_SAMPLE_PANNING_ON			= F_BIT(7);
constexpr int IT_INSTRUMENT_PANNING_OFF		= F_BIT(7);

// IT tracker IDs
enum
{
	IT_ID_IMPM								= 0x4D504D49,
	IT_ID_IMPI								= 0x49504D49,
	IT_ID_IMPS								= 0x53504D49,
	IT_ID_OMPT								= 0x54504D4F,
	IT_ID_CHBI								= 0x49424843,
	IT_ID_PNAM								= 0x4D414E50,
	IT_ID_CNAM								= 0x4D414E43,
	IT_ID_CHFX								= 0x58464843,
	IT_ID_MODU								= 0x55444F4D,
	IT_ID_XTPM								= 0x4D505458,
	IT_ID_STPM								= 0x4D505453,
};

// IT header flags
enum
{
	IT_FLAG_STEREO							= F_BIT(0),
	IT_FLAG_VOLUME_0_OPTIMIZATION			= F_BIT(1),
	IT_FLAG_INSTRUMENT_MODE					= F_BIT(2),
	IT_FLAG_LINEAR_SLIDES					= F_BIT(3),
	IT_FLAG_OLD_EFFECTS						= F_BIT(4),
	IT_FLAG_MIDI_PITCH_CONTROLLER			= F_BIT(6),
	IT_FLAG_EMBEDDED_MIDI_CONFIGURATION		= F_BIT(7),
	IT_FLAG_EXTENDED_FILTER_RANGE			= F_BIT(12),
};

// IT header special flags
enum
{
	IT_SPECIAL_MESSAGE						= F_BIT(0),
	IT_SPECIAL_EDIT_HISTORY					= F_BIT(1),
	IT_SPECIAL_PATTERN_HIGHLIGHT			= F_BIT(2),
	IT_SPECIAL_MIDI_CONFIGURATION			= F_BIT(3),
};

// IT sample flags
enum
{
	IT_SAMPLE_FLAG_ASSOCIATED				= F_BIT(0),
	IT_SAMPLE_FLAG_16BIT					= F_BIT(1),
	IT_SAMPLE_FLAG_STEREO					= F_BIT(2),
	IT_SAMPLE_FLAG_COMPRESSED				= F_BIT(3),
	IT_SAMPLE_FLAG_LOOP						= F_BIT(4),
	IT_SAMPLE_FLAG_SUSTAIN_LOOP				= F_BIT(5),
	IT_SAMPLE_FLAG_PINGPONG_LOOP			= F_BIT(6),
	IT_SAMPLE_FLAG_PINGPONG_SUSTAIN_LOOP	= F_BIT(7),
};

// IT sample convert, where all bits set is ModPlug ADPCM
enum
{
	IT_CONVERT_SIGNED						= F_BIT(0),
	IT_CONVERT_BIG_ENDIAN					= F_BIT(1),
	IT_CONVERT_DELTA						= F_BIT(2),
	IT_CONVERT_BYTE_DELTA					= F_BIT(3),
	IT_CONVERT_12BIT						= F_BIT(4),
	IT_CONVERT_STEREO						= F_BIT(5),
	IT_CONVERT_RIGHT_CHANNEL				= F_BIT(6),
	IT_CONVERT_MODPLUG_ADPCM				= 0xFF,
};

// IT envelope flags
enum
{
	IT_ENVELOPE_FLAG_ON						= F_BIT(0),
	IT_ENVELOPE_FLAG_LOOP					= F_BIT(1),
	IT_ENVELOPE_FLAG_SUSTAIN_LOOP			= F_BIT(2),
	IT_ENVELOPE_FLAG_CARRY					= F_BIT(3),
	IT_ENVELOPE_FLAG_FILTER					= F_BIT(7),
};

// IT pattern mask
enum
{
	IT_PATTERN_NOTE							= F_BIT(0),
	IT_PATTERN_INSTRUMENT					= F_BIT(1),
	IT_PATTERN_VOLUME_COLUMN				= F_BIT(2),
	IT_PATTERN_EFFECT						= F_BIT(3),
	IT_PATTERN_LAST_NOTE					= F_BIT(4),
	IT_PATTERN_LAST_INSTRUMENT				= F_BIT(5),
	IT_PATTERN_LAST_VOLUME_COLUMN			= F_BIT(6),
	IT_PATTERN_LAST_EFFECT					= F_BIT(7),
};

// ----------------------------------------------------------------
// Struct:		IT_Header
// Description:	N/A
// ----------------------------------------------------------------
struct IT_Header
{
	uint32 m_Identifier;
	char m_aSongName[26];
	uint16 m_PatternHighlight;
	uint16 m_nOrders;
	uint16 m_nInstruments;
	uint16 m_nSamples;
	uint16 m_nPatterns;
	uint16 m_CreatedWith;
	uint16 m_CompatibleWith;
	uint16 m_Flags;
	uint16 m_Special;
	uint8 m_GlobalVolume;
	uint8 m_MixVolume;
	uint8 m_InitialSpeed;
	uint8 m_InitialTempo;
	uint8 m_PanningSeparation;
	uint8 m_PitchWheelDepth;
	uint16 m_MessageLength;
	uint32 m_MessageOffset;
	uint32 m_Reserved;
	uint8 m_aChannelPanning[F_MOD_MAX_CHANNELS];
	uint8 m_aChannelVolume[F_MOD_MAX_CHANNELS];
};

// ----------------------------------------------------------------
// Struct:		IT_Sample
// Description:	N/A
// ----------------------------------------------------------------
struct IT_Sample
{
	uint32 m_Identifier;
	char m_aFilename[12];
	uint8 m_Zero;
	uint8 m_GlobalVolume;
	uint8 m_Flags;
	uint8 m_Volume;
	char m_aName[26];
	uint8 m_Convert;
	uint8 m_Panning;
	uint32 m_Length;
	uint32 m_LoopStart;
	uint32 m_LoopEnd;
	uint32 m_C5Speed;
	uint32 m_SustainLoopStart;
	uint32 m_SustainLoopEnd;
	uint32 m_SamplePointer;
	uint8 m_VibratoSpeed;
	uint8 m_VibratoDepth;
	uint8 m_VibratoRate;
	uint8 m_VibratoType;
};

// ----------------------------------------------------------------
// Struct:		IT_EnvelopePoint
// Description:	N/A
// ----------------------------------------------------------------
struct IT_EnvelopePoint
{
	uint8 m_Value = 0;
	uint16 m_Tick = 0;
};

// ----------------------------------------------------------------
// Struct:		IT_Envelope
// Description:	N/A
// ----------------------------------------------------------------
struct IT_Envelope
{
	uint8 m_Flags = 0;
	uint8 m_nPoints = 0;
	uint8 m_LoopStart = 0;
	uint8 m_LoopEnd = 0;
	uint8 m_SustainLoopStart = 0;
	uint8 m_SustainLoopEnd = 0;
	IT_EnvelopePoint m_aPoints[F_MOD_MAX_ENVELOPE_POINTS];
	uint8 m_Reserved = 0;
};

// ----------------------------------------------------------------
// Struct:		IT_Instrument
// Description:	Instrument in the format of IT 2.00 and later, old instruments are converted to it
// ----------------------------------------------------------------
struct IT_Instrument
{
	uint32 m_Identifier = 0;
	char m_aFilename[12] = { };
	uint8 m_Zero = 0;
	uint8 m_NewNoteAction = 0;
	uint8 m_DuplicateCheckType = 0;
	uint8 m_DuplicateCheckAction = 0;
	uint16 m_FadeOut = 0;
	sint8 m_PitchPanSeparation = 0;
	uint8 m_PitchPanCenter = 0;
	uint8 m_GlobalVolume = 0;
	uint8 m_Panning = 0;
	uint8 m_RandomVolume = 0;
	uint8 m_RandomPanning = 0;
	uint16 m_TrackerVersion = 0;
	uint8 m_nSamples = 0;
	uint8 m_Reserved = 0;
	char m_aName[26] = { };
	uint8 m_FilterCutoff = 0;
	uint8 m_FilterResonance = 0;
	uint8 m_MIDIChannel = 0;
	uint8 m_MIDIProgram = 0;
	uint16 m_MIDIBank = 0;
	uint8 m_aKeyboard[F_MOD_MAX_NOTES * 2] = { };
	IT_Envelope m_aEnvelopes[3];
};

// ----------------------------------------------------------------
// Struct:		IT_PatternChannel
// Description:	Last mask and values of a channel that a pattern cell can reuse
// ----------------------------------------------------------------
struct IT_PatternChannel
{
	uint8 m_Mask = 0;
	uint8 m_Note = 0;
	uint8 m_Instrument = 0;
	uint8 m_VolumeColumn = 0;
	uint8 m_Effect = 0;
	uint8 m_EffectParam = 0;
	bool m_bMask = false;
	bool m_bNote = false;
	bool m_bInstrument = false;
	bool m_bVolumeColumn = false;
	bool m_bEffect = false;
};

// ----------------------------------------------------------------
// Struct:		IT_PatternWarnings
// Description:	Number of times each pattern problem is found in a module
// ----------------------------------------------------------------
struct IT_PatternWarnings
{
	int m_nInvalidChannels = 0;
	int m_nDuplicateChannels = 0;
	int m_nUnsetValues = 0;
	int m_nTruncatedPatterns = 0;
};

// ----------------------------------------------------------------
// Struct:		IT_TrackerHints
// Description:	What the file holds outside the header that tells which tracker saved it
// ----------------------------------------------------------------
struct IT_TrackerHints
{
	bool m_bLastOrderEnd = false;			// Extra order at the end of the order list is 255
	bool m_bEditHistory = false;			// Edit history with entries that ends before the first data
	bool m_bUNMO3 = false;					// Zero instrument pointers in sample mode or an empty edit history from UNMO3
	bool m_bModPlugChunks = false;			// PNAM, CNAM, CHFX or plugin chunks before the first data
	bool m_bBeRoTracker = false;			// MODU chunk before the first data
	bool m_bPatternsFirst = false;			// First pattern is stored before the first sample
	bool m_bUnsignedSamples = false;		// Sample with data is unsigned
	bool m_bCheeseTrackerFilename = false;	// Filename of the first sample is XXXXXXXX.YYY
	uint32 m_FirstInstrumentSize = 0;		// Distance between the first two instruments
};

// ----------------------------------------------------------------
// Function:	IT_GetString
// Description:	Returns a zero terminated string of at most nMax chars without trailing spaces
// ----------------------------------------------------------------
static FString IT_GetString(const char* pString, const int nMax)
{
	int Length = 0;
	while (Length < nMax && pString[Length] != '\0')
		Length++;

	FString String(pString, Length);
	String.TrimTrailing();

	return String;
}

// ----------------------------------------------------------------
// Function:	IT_ReadWord
// Description:	Returns a little endian word
// ----------------------------------------------------------------
static uint16 IT_ReadWord(const uint8* pData)
{
	return uint16(pData[0] | pData[1] << 8);
}

// ----------------------------------------------------------------
// Function:	IT_WriteWord
// Description:	Writes a little endian word
// ----------------------------------------------------------------
static void IT_WriteWord(uint8* pData, const uint16 Value)
{
	pData[0] = uint8(Value);
	pData[1] = uint8(Value >> 8);
}

// ----------------------------------------------------------------
// Function:	IT_Fetch
// Description:	Read a little-endian value and pad missing bytes with zeros
// ----------------------------------------------------------------
static uint32 IT_Fetch(const uint8* pSrc, const uint32 nSrc, const uint32 iSrc, const uint32 nBytes)
{
	uint32 Value = 0;

	for (uint32 i = 0; i < nBytes; i++)
	{
		if (iSrc + i < nSrc)
			Value |= uint32(pSrc[iSrc + i]) << (i * 8);
	}

	return Value;
}

// ----------------------------------------------------------------
// Function:	IT_Decompress8
// Description:	Decode IT214 8-bit data, returns the number of complete samples
// ----------------------------------------------------------------
static uint32 IT_Decompress8(uint8* pDst, const uint32 nDst, const uint8* pSrc, const uint32 nSrc)
{
	uint8 LastValue = 0;
	uint8 Byte8;
	uint8 BitDepth = 9;
	uint8 BitDepthInv = 0;
	uint8 BitsRead = 0;
	uint16 Bytes16;
	uint32 iSrc = 0;
	uint32 iDst = 0;

	while (iDst < nDst)
	{
		Bytes16 = uint16(IT_Fetch(pSrc, nSrc, iSrc, 2) >> BitsRead);

		BitsRead += BitDepth;
		iSrc += BitsRead >> 3;
		BitsRead &= 7;

		// Value is truncated when it ends past the block
		if (iSrc * 8 + BitsRead > nSrc * 8)
			break;

		Byte8 = uint8(Bytes16);

		if (BitDepth <= 6)
		{
			Bytes16 <<= BitDepthInv & 0x1F;
			Byte8 = uint8(Bytes16);

			if (Byte8 != 0x80)
			{
				LastValue += int8(Byte8) >> (BitDepthInv & 0x1F);
				pDst[iDst++] = LastValue;
				continue;
			}

			Byte8 = uint8((Bytes16 >> 8) & 7);
			BitsRead += 3;
			iSrc += BitsRead >> 3;
			BitsRead &= 7;
		}
		else
		{
			if (BitDepth == 8)
			{
				if (Byte8 < 0x7C || Byte8 > 0x83)
				{
					LastValue += Byte8;
					pDst[iDst++] = LastValue;
					continue;
				}

				Byte8 -= 0x7C;
			}
			else if (BitDepth < 8)
			{
				Byte8 <<= 1;

				if (Byte8 < 0x78 || Byte8 > 0x86)
				{
					LastValue += int8(Byte8) >> (BitDepthInv & 0x1F);
					pDst[iDst++] = LastValue;
					continue;
				}

				Byte8 = uint8((Byte8 >> 1) - 0x3C);
			}
			else
			{
				Bytes16 &= 0x1FF;

				if ((Bytes16 & 0x100) == 0)
				{
					LastValue += Byte8;
					pDst[iDst++] = LastValue;
					continue;
				}
			}
		}

		Byte8++;
		if (Byte8 >= BitDepth)
			Byte8++;
		BitDepth = Byte8;

		BitDepthInv = 8;
		if (BitDepthInv < BitDepth)
			BitDepthInv++;
		BitDepthInv -= BitDepth;
	}

	return iDst;
}

// ----------------------------------------------------------------
// Function:	IT_Decompress16
// Description:	Decode IT214 16-bit data, returns the number of complete samples
// ----------------------------------------------------------------
static uint32 IT_Decompress16(uint8* pDst, const uint32 nDst, const uint8* pSrc, const uint32 nSrc)
{
	uint16 LastValue = 0;
	uint8 Byte8;
	uint8 BitDepth = 17;
	uint8 BitDepthInv = 0;
	uint8 BitsRead = 0;
	uint16 Bytes16;
	uint32 Bytes32;
	uint32 iSrc = 0;
	uint32 iDst = 0;

	while (iDst < nDst)
	{
		Bytes32 = IT_Fetch(pSrc, nSrc, iSrc, 4) >> BitsRead;

		BitsRead += BitDepth;
		iSrc += BitsRead >> 3;
		BitsRead &= 7;

		// Value is truncated when it ends past the block
		if (iSrc * 8 + BitsRead > nSrc * 8)
			break;

		if (BitDepth <= 6)
		{
			Bytes32 <<= BitDepthInv & 0x1F;
			Bytes16 = uint16(Bytes32);

			if (Bytes16 != 0x8000)
			{
				LastValue += int16(Bytes16) >> (BitDepthInv & 0x1F);
				IT_WriteWord(pDst + iDst * 2, LastValue);
				iDst++;
				continue;
			}

			Byte8 = uint8(((Bytes32 >> 16) & 0xF) + 1);
			if (Byte8 >= BitDepth)
				Byte8++;
			BitDepth = Byte8;

			BitDepthInv = 16;
			if (BitDepthInv < BitDepth)
				BitDepthInv++;
			BitDepthInv -= BitDepth;

			BitsRead += 4;
			continue;
		}

		Bytes16 = uint16(Bytes32);

		if (BitDepth <= 16)
		{
			uint16 DX = uint16(0xFFFF >> (BitDepthInv & 0x1F));
			Bytes16 &= DX;
			DX = uint16((DX >> 1) - 8);

			if (Bytes16 > DX + 16 || Bytes16 <= DX)
			{
				Bytes16 <<= BitDepthInv & 0x1F;
				Bytes16 = uint16(int16(Bytes16) >> (BitDepthInv & 0x1F));
				LastValue += Bytes16;
				IT_WriteWord(pDst + iDst * 2, LastValue);
				iDst++;
				continue;
			}

			Byte8 = uint8(Bytes16 - DX);
			if (Byte8 >= BitDepth)
				Byte8++;
			BitDepth = Byte8;

			BitDepthInv = 16;
			if (BitDepthInv < BitDepth)
				BitDepthInv++;
			BitDepthInv -= BitDepth;
			continue;
		}

		if (Bytes32 & 0x10000)
		{
			BitDepth = uint8(Bytes16 + 1);
			BitDepthInv = uint8(16 - BitDepth);
		}
		else
		{
			LastValue += Bytes16;
			IT_WriteWord(pDst + iDst * 2, LastValue);
			iDst++;
		}
	}

	return iDst;
}

// ----------------------------------------------------------------
// Function:	IT_ReadSampleData
// Description:	Read and convert one sample channel, returns false for truncated data
// ----------------------------------------------------------------
static bool IT_ReadSampleData(FReader& rStream, const IT_Sample& ITSample, const int nSamples, FArray<uint8>& rSampleData)
{
	const uint8 Convert = ITSample.m_Convert;
	const bool b16Bit = (ITSample.m_Flags & IT_SAMPLE_FLAG_16BIT) != 0;
	const bool bCompressed = (ITSample.m_Flags & IT_SAMPLE_FLAG_COMPRESSED) != 0;
	const bool b12Bit = (Convert & IT_CONVERT_12BIT) != 0;
	const bool bStereo = (Convert & IT_CONVERT_STEREO) != 0;
	const uint32 nSampleBytes = b16Bit ? 2 : 1;

	rSampleData.SetNum(nSamples * int(nSampleBytes));
	rSampleData.SetMemoryZero();

	// Chunk has room for the 16-bit samples that 12-bit data expands to past the chunk size
	FArray<uint8> Block;
	FArray<uint8> Chunk;
	Chunk.SetNum(IT_SAMPLE_CHUNK_SIZE + 8);

	// Interleaved stereo data is twice as long and IT2 keeps one channel of it
	uint32 nRemaining = uint32(rSampleData.GetNum()) << (bStereo ? 1 : 0);
	uint32 iOutput = 0;
	uint16 Delta16 = 0;
	uint8 Delta8 = 0;
	bool bTruncated = false;

	while (nRemaining > 0 && !bTruncated)
	{
		const uint32 nChunk = FMin(nRemaining, uint32(IT_SAMPLE_CHUNK_SIZE));
		nRemaining -= nChunk;

		uint8* pChunk = Chunk.GetPtr();
		FMemory::Zero(pChunk, Chunk.GetNum());

		// Number of samples in the chunk
		uint32 nCount;

		if (bCompressed)
		{
			// Each chunk is a block that restarts the decompression and the delta conversion
			uint16 nBlock = 0;
			if (!rStream.ReadLE(nBlock))
				bTruncated = true;

			Block.SetNum(nBlock);
			const uint32 nRead = uint32(rStream.Read(Block.GetPtr(), nBlock));
			if (nRead < nBlock)
				bTruncated = true;

			const uint32 nChunkSamples = nChunk / nSampleBytes;
			if (b16Bit)
				nCount = IT_Decompress16(pChunk, nChunkSamples, Block.GetPtr(), nRead);
			else
				nCount = IT_Decompress8(pChunk, nChunkSamples, Block.GetPtr(), nRead);

			if (nCount < nChunkSamples)
				bTruncated = true;

			Delta16 = 0;
			Delta8 = 0;
		}
		else if (b12Bit)
		{
			// Two 12-bit samples are packed in three bytes
			const uint32 nBytes = (nChunk * 3 + 3) >> 2;
			const uint32 nRead = uint32(rStream.Read(pChunk, nBytes));
			if (nRead < nBytes)
				bTruncated = true;

			// Expand backwards in place to two left aligned 16-bit samples per three bytes
			const uint32 nGroups = (nRead + 2) / 3;
			for (uint32 i = nGroups; i-- > 0;)
			{
				const uint8 Byte0 = pChunk[i * 3];
				const uint8 Byte1 = pChunk[i * 3 + 1];
				const uint8 Byte2 = pChunk[i * 3 + 2];

				pChunk[i * 4] = uint8(Byte1 & 0xF0);
				pChunk[i * 4 + 1] = Byte0;
				pChunk[i * 4 + 2] = uint8(Byte1 << 4);
				pChunk[i * 4 + 3] = Byte2;
			}

			nCount = nGroups * 2;
		}
		else
		{
			const uint32 nRead = uint32(rStream.Read(pChunk, nChunk));
			if (nRead < nChunk)
				bTruncated = true;

			nCount = nRead / nSampleBytes;
		}

		// Motorola byte order
		if (b16Bit && (Convert & IT_CONVERT_BIG_ENDIAN))
		{
			for (uint32 i = 0; i < nCount; i++)
				FSwap(pChunk[i * 2], pChunk[i * 2 + 1]);
		}

		// IT2 decodes deltas even in uncompressed samples
		if (Convert & (IT_CONVERT_DELTA | IT_CONVERT_BYTE_DELTA))
		{
			if (b16Bit && !(Convert & IT_CONVERT_BYTE_DELTA))
			{
				for (uint32 i = 0; i < nCount; i++)
				{
					Delta16 += IT_ReadWord(pChunk + i * 2);
					IT_WriteWord(pChunk + i * 2, Delta16);
				}
			}
			else
			{
				for (uint32 i = 0; i < nCount * nSampleBytes; i++)
				{
					Delta8 += pChunk[i];
					pChunk[i] = Delta8;
				}
			}
		}

		// Unsigned samples
		if (!(Convert & IT_CONVERT_SIGNED))
		{
			for (uint32 i = 0; i < nCount; i++)
				pChunk[i * nSampleBytes + nSampleBytes - 1] ^= 0x80;
		}

		// Keep the left channel of interleaved stereo data or the right one when the right channel bit is set
		if (bStereo)
		{
			nCount >>= 1;
			if (nCount == 0)
				break;

			const uint32 iChannel = (Convert & IT_CONVERT_RIGHT_CHANNEL) ? 1 : 0;
			for (uint32 i = 0; i < nCount; i++)
			{
				for (uint32 j = 0; j < nSampleBytes; j++)
					pChunk[i * nSampleBytes + j] = pChunk[(i * 2 + iChannel) * nSampleBytes + j];
			}
		}

		const uint32 nCopy = FMin(nCount * nSampleBytes, uint32(rSampleData.GetNum()) - iOutput);
		FMemory::Copy(rSampleData.GetPtr() + iOutput, pChunk, nCopy);
		iOutput += nCopy;
	}

	if (b16Bit)
	{
		int16* pSampleData16 = (int16*)rSampleData.GetPtr();
		for (int i = 0; i < nSamples; i++)
			FCpu::ByteSwapLEtoCPU(pSampleData16[i]);
	}

	return !bTruncated;
}

// ----------------------------------------------------------------
// Function:	IT_LoadSampleData
// Description:	Loads the data of a mono or stereo sample
// ----------------------------------------------------------------
static void IT_LoadSampleData(FReader& rStream, const IT_Sample& ITSample, const bool bStereo, FModuleSample& rSample)
{
	const uint8 Convert = ITSample.m_Convert;
	const bool b16Bit = (ITSample.m_Flags & IT_SAMPLE_FLAG_16BIT) != 0;
	const bool bCompressed = (ITSample.m_Flags & IT_SAMPLE_FLAG_COMPRESSED) != 0;
	const bool b12Bit = (Convert & IT_CONVERT_12BIT) != 0;

	// ModPlug sets every conversion flag for the ModPlug compression that IT2 does not have
	if (Convert == IT_CONVERT_MODPLUG_ADPCM)
	{
		// ModPlug writes it for 8-bit mono samples only
		if (b16Bit || bStereo)
		{
			FLog::Warning("IT: ModPlug ADPCM sample data that is 16-bit or stereo is not supported, skipping sample");
			return;
		}

		FArray<uint8> Data;
		Data.SetNum(FModuleUtil::GetAdpcmSize(rSample.m_nSamples));
		const int nRead = int(rStream.Read(Data.GetPtr(), Data.GetNum()));
		if (nRead < Data.GetNum())
			FLog::Warning("IT: Sample data is truncated");

		FArray<int8> SampleData;
		SampleData.SetNum(rSample.m_nSamples);
		SampleData.SetMemoryZero();
		FModuleUtil::DecodeAdpcm(Data.GetPtr(), nRead, SampleData.GetPtr(), rSample.m_nSamples);

		rSample.m_Waveform.Allocate(SampleData.GetPtr(), uint(rSample.m_nSamples));
		rSample.m_bValid = true;

		return;
	}

	// IT2 expands 12-bit data to 16-bit samples and has no decompressor for it
	if (b12Bit && (!b16Bit || bCompressed))
	{
		FLog::Warning("IT: 12-bit sample data that is not 16-bit or is compressed is not supported, skipping sample");
		return;
	}

	// Restart decompression and delta decoding for the right channel
	FArray<uint8> LeftData;
	FArray<uint8> RightData;
	const bool bLeftComplete = IT_ReadSampleData(rStream, ITSample, rSample.m_nSamples, LeftData);
	const bool bRightComplete = !bStereo || IT_ReadSampleData(rStream, ITSample, rSample.m_nSamples, RightData);

	// IT2 keeps the length of a truncated sample
	if (!bLeftComplete || !bRightComplete)
		FLog::Warning("IT: Sample data is truncated");

	if (b16Bit)
	{
		if (bStereo)
			rSample.m_Waveform.AllocateStereo((const int16*)LeftData.GetPtr(), (const int16*)RightData.GetPtr(), uint(rSample.m_nSamples));
		else
			rSample.m_Waveform.Allocate((const int16*)LeftData.GetPtr(), uint(rSample.m_nSamples));
	}
	else
	{
		if (bStereo)
			rSample.m_Waveform.AllocateStereo((const int8*)LeftData.GetPtr(), (const int8*)RightData.GetPtr(), uint(rSample.m_nSamples));
		else
			rSample.m_Waveform.Allocate((const int8*)LeftData.GetPtr(), uint(rSample.m_nSamples));
	}

	rSample.m_bValid = true;
}

// ----------------------------------------------------------------
// Function:	IT_LoadSample
// Description:	N/A
// ----------------------------------------------------------------
static bool IT_LoadSample(FReader& rStream, FModuleSample& rSample, FString& rName, const bool bLeftOnlyStereo, int& rnLeftOnlyStereo)
{
	// Read sample
	IT_Sample ITSample;
	F_MOD_HANDLE_IO(
		rStream.ReadLE(ITSample.m_Identifier) &&
		rStream.ReadNE(ITSample.m_aFilename) &&
		rStream.ReadLE(ITSample.m_Zero) &&
		rStream.ReadLE(ITSample.m_GlobalVolume) &&
		rStream.ReadLE(ITSample.m_Flags) &&
		rStream.ReadLE(ITSample.m_Volume) &&
		rStream.ReadNE(ITSample.m_aName) &&
		rStream.ReadLE(ITSample.m_Convert) &&
		rStream.ReadLE(ITSample.m_Panning) &&
		rStream.ReadLE(ITSample.m_Length) &&
		rStream.ReadLE(ITSample.m_LoopStart) &&
		rStream.ReadLE(ITSample.m_LoopEnd) &&
		rStream.ReadLE(ITSample.m_C5Speed) &&
		rStream.ReadLE(ITSample.m_SustainLoopStart) &&
		rStream.ReadLE(ITSample.m_SustainLoopEnd) &&
		rStream.ReadLE(ITSample.m_SamplePointer) &&
		rStream.ReadLE(ITSample.m_VibratoSpeed) &&
		rStream.ReadLE(ITSample.m_VibratoDepth) &&
		rStream.ReadLE(ITSample.m_VibratoRate) &&
		rStream.ReadLE(ITSample.m_VibratoType)
	);

	rName = IT_GetString(ITSample.m_aName, sizeof(ITSample.m_aName));

	// Initialize sample
	rSample.m_FineTune = int32(FMin(ITSample.m_C5Speed, uint32(FNumericLimits<int32>::GetMax())));
	rSample.m_Volume = ITSample.m_Volume;
	rSample.m_GlobalVolume = ITSample.m_GlobalVolume;
	rSample.m_Panning = ITSample.m_Panning & ~IT_SAMPLE_PANNING_ON;
	rSample.m_bPanning = (ITSample.m_Panning & IT_SAMPLE_PANNING_ON) != 0;
	rSample.m_RelativeNote = 0;
	rSample.m_LoopStart = int32(FMin(ITSample.m_LoopStart, uint32(IT_MAX_SAMPLE_LENGTH)));
	rSample.m_LoopEnd = int32(FMin(ITSample.m_LoopEnd, uint32(IT_MAX_SAMPLE_LENGTH)));
	rSample.m_SustainLoopStart = int32(FMin(ITSample.m_SustainLoopStart, uint32(IT_MAX_SAMPLE_LENGTH)));
	rSample.m_SustainLoopEnd = int32(FMin(ITSample.m_SustainLoopEnd, uint32(IT_MAX_SAMPLE_LENGTH)));

	if (ITSample.m_Flags & IT_SAMPLE_FLAG_LOOP)
		rSample.m_LoopMode = ITSample.m_Flags & IT_SAMPLE_FLAG_PINGPONG_LOOP ? FModuleWaveform::LLoopMode::BIDIRECTIONAL : FModuleWaveform::LLoopMode::FORWARD;
	else
		rSample.m_LoopMode = FModuleWaveform::LLoopMode::NONE;

	if (ITSample.m_Flags & IT_SAMPLE_FLAG_SUSTAIN_LOOP)
		rSample.m_SustainLoopMode = ITSample.m_Flags & IT_SAMPLE_FLAG_PINGPONG_SUSTAIN_LOOP ? FModuleWaveform::LLoopMode::BIDIRECTIONAL : FModuleWaveform::LLoopMode::FORWARD;
	else
		rSample.m_SustainLoopMode = FModuleWaveform::LLoopMode::NONE;

	// Vibrato speed of IT is the waveform rate and the vibrato rate of IT is the depth sweep
	rSample.m_Vibrato.m_Rate = ITSample.m_VibratoSpeed;
	rSample.m_Vibrato.m_Depth = ITSample.m_VibratoDepth;
	rSample.m_Vibrato.m_Sweep = ITSample.m_VibratoRate;
	rSample.m_Vibrato.m_Type = ITSample.m_VibratoType;

	// Waveform is often not set when the vibrato has no depth
	if (ITSample.m_VibratoType > 3)
	{
		if (ITSample.m_VibratoDepth != 0)
			FLog::Warning("IT: Invalid auto vibrato waveform %i, using sine", ITSample.m_VibratoType);
		rSample.m_Vibrato.m_Type = 0;
	}

	// IT2 only loads the data of a sample that is associated with the header
	if (!(ITSample.m_Flags & IT_SAMPLE_FLAG_ASSOCIATED) || ITSample.m_Length == 0)
		return true;

	// Interleaved stereo data that is converted keeps one channel and loads as mono
	bool bStereo = (ITSample.m_Flags & IT_SAMPLE_FLAG_STEREO) != 0 && (ITSample.m_Convert & IT_CONVERT_STEREO) == 0;
	if (bStereo && bLeftOnlyStereo)
	{
		bStereo = false;
		rnLeftOnlyStereo++;
	}

	if (ITSample.m_Length > uint32(IT_MAX_SAMPLE_LENGTH))
	{
		FLog::Warning("IT: Sample is too long (%u samples), skipping", ITSample.m_Length);
		return true;
	}

	// Skip null pointers where IT2 reads the file header
	if (ITSample.m_SamplePointer == 0)
		return true;

	if (fint(ITSample.m_SamplePointer) >= rStream.GetSize())
	{
		FLog::Warning("IT: Sample data is past the end of the file, skipping");
		return true;
	}

	// Read sample data
	F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::BEGIN, ITSample.m_SamplePointer));

	rSample.m_nSamples = int32(ITSample.m_Length);
	IT_LoadSampleData(rStream, ITSample, bStereo, rSample);

	return true;
}

// ----------------------------------------------------------------
// Function:	IT_ReadEnvelope
// Description:	N/A
// ----------------------------------------------------------------
static bool IT_ReadEnvelope(FReader& rStream, IT_Envelope& rEnvelope)
{
	F_MOD_HANDLE_IO(
		rStream.ReadLE(rEnvelope.m_Flags) &&
		rStream.ReadLE(rEnvelope.m_nPoints) &&
		rStream.ReadLE(rEnvelope.m_LoopStart) &&
		rStream.ReadLE(rEnvelope.m_LoopEnd) &&
		rStream.ReadLE(rEnvelope.m_SustainLoopStart) &&
		rStream.ReadLE(rEnvelope.m_SustainLoopEnd)
	);

	for (IT_EnvelopePoint& rPoint : rEnvelope.m_aPoints)
		F_MOD_HANDLE_IO(rStream.ReadLE(rPoint.m_Value) && rStream.ReadLE(rPoint.m_Tick));

	F_MOD_HANDLE_IO(rStream.ReadLE(rEnvelope.m_Reserved));

	return true;
}

// ----------------------------------------------------------------
// Function:	IT_ReadInstrument
// Description:	Reads an instrument of IT 2.00 and later
// ----------------------------------------------------------------
static bool IT_ReadInstrument(FReader& rStream, IT_Instrument& rInstrument)
{
	F_MOD_HANDLE_IO(
		rStream.ReadLE(rInstrument.m_Identifier) &&
		rStream.ReadNE(rInstrument.m_aFilename) &&
		rStream.ReadLE(rInstrument.m_Zero) &&
		rStream.ReadLE(rInstrument.m_NewNoteAction) &&
		rStream.ReadLE(rInstrument.m_DuplicateCheckType) &&
		rStream.ReadLE(rInstrument.m_DuplicateCheckAction) &&
		rStream.ReadLE(rInstrument.m_FadeOut) &&
		rStream.ReadLE(rInstrument.m_PitchPanSeparation) &&
		rStream.ReadLE(rInstrument.m_PitchPanCenter) &&
		rStream.ReadLE(rInstrument.m_GlobalVolume) &&
		rStream.ReadLE(rInstrument.m_Panning) &&
		rStream.ReadLE(rInstrument.m_RandomVolume) &&
		rStream.ReadLE(rInstrument.m_RandomPanning) &&
		rStream.ReadLE(rInstrument.m_TrackerVersion) &&
		rStream.ReadLE(rInstrument.m_nSamples) &&
		rStream.ReadLE(rInstrument.m_Reserved) &&
		rStream.ReadNE(rInstrument.m_aName) &&
		rStream.ReadLE(rInstrument.m_FilterCutoff) &&
		rStream.ReadLE(rInstrument.m_FilterResonance) &&
		rStream.ReadLE(rInstrument.m_MIDIChannel) &&
		rStream.ReadLE(rInstrument.m_MIDIProgram) &&
		rStream.ReadLE(rInstrument.m_MIDIBank) &&
		rStream.ReadNE(rInstrument.m_aKeyboard)
	);

	for (IT_Envelope& rEnvelope : rInstrument.m_aEnvelopes)
	{
		if (!IT_ReadEnvelope(rStream, rEnvelope))
			return false;
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	IT_ReadOldInstrument
// Description:	Reads an instrument of IT 1.xx and converts it the way IT2 does
// ----------------------------------------------------------------
static bool IT_ReadOldInstrument(FReader& rStream, IT_Instrument& rInstrument)
{
	IT_Envelope& rVolumeEnvelope = rInstrument.m_aEnvelopes[0];

	// Duplicate note check of an old instrument is read as the type
	F_MOD_HANDLE_IO(
		rStream.ReadLE(rInstrument.m_Identifier) &&
		rStream.ReadNE(rInstrument.m_aFilename) &&
		rStream.ReadLE(rInstrument.m_Zero) &&
		rStream.ReadLE(rVolumeEnvelope.m_Flags) &&
		rStream.ReadLE(rVolumeEnvelope.m_LoopStart) &&
		rStream.ReadLE(rVolumeEnvelope.m_LoopEnd) &&
		rStream.ReadLE(rVolumeEnvelope.m_SustainLoopStart) &&
		rStream.ReadLE(rVolumeEnvelope.m_SustainLoopEnd) &&
		rStream.Seek(FSeekOrigin::CURRENT, 2) &&
		rStream.ReadLE(rInstrument.m_FadeOut) &&
		rStream.ReadLE(rInstrument.m_NewNoteAction) &&
		rStream.ReadLE(rInstrument.m_DuplicateCheckType) &&
		rStream.ReadLE(rInstrument.m_TrackerVersion) &&
		rStream.ReadLE(rInstrument.m_nSamples) &&
		rStream.ReadLE(rInstrument.m_Reserved) &&
		rStream.ReadNE(rInstrument.m_aName) &&
		rStream.Seek(FSeekOrigin::CURRENT, 6) &&
		rStream.ReadNE(rInstrument.m_aKeyboard) &&
		rStream.Seek(FSeekOrigin::CURRENT, 200)
	);

	// Volume envelope points end at 0xFFFF and store the value in the high byte
	int nPoints = 0;
	while (nPoints < F_MOD_MAX_ENVELOPE_POINTS)
	{
		uint16 Point;
		F_MOD_HANDLE_IO(rStream.ReadLE(Point));

		if (Point == 0xFFFF)
			break;

		rVolumeEnvelope.m_aPoints[nPoints].m_Tick = Point & 0xFF;
		rVolumeEnvelope.m_aPoints[nPoints].m_Value = uint8(Point >> 8);
		nPoints++;
	}

	rVolumeEnvelope.m_nPoints = uint8(nPoints);

	// Defaults of the fields that an old instrument does not have
	rInstrument.m_FadeOut *= 2;
	rInstrument.m_PitchPanCenter = 60;
	rInstrument.m_GlobalVolume = 128;
	rInstrument.m_Panning = 32 | IT_INSTRUMENT_PANNING_OFF;

	for (int i = 1; i < 3; i++)
	{
		rInstrument.m_aEnvelopes[i].m_nPoints = 2;
		rInstrument.m_aEnvelopes[i].m_aPoints[1].m_Tick = 99;
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	IT_GetNoteNumber
// Description:	N/A
// ----------------------------------------------------------------
static sint8 IT_GetNoteNumber(const uint8 Note)
{
	if (Note < F_MOD_MAX_NOTES)
		return sint8(Note);
	if (Note == FModuleChannel_IT::NOTE_OFF)
		return F_MOD_NOTE_KEY_OFF;
	if (Note == FModuleChannel_IT::NOTE_CUT)
		return F_MOD_NOTE_CUT;

	// Every other note fades out
	return F_MOD_NOTE_FADE;
}

// ----------------------------------------------------------------
// Function:	IT_GetEnvelope
// Description:	N/A
// ----------------------------------------------------------------
static void IT_GetEnvelope(const IT_Envelope& ITEnvelope, FModuleInstrument::LEnvelope& rEnvelope, const bool bSigned, const bool bPitch)
{
	if (ITEnvelope.m_nPoints > F_MOD_MAX_ENVELOPE_POINTS)
		FLog::Warning("IT: Too many envelope points, clamping");
	if (ITEnvelope.m_LoopStart >= F_MOD_MAX_ENVELOPE_POINTS)
		FLog::Warning("IT: Invalid envelope loop start, clamping");
	if (ITEnvelope.m_SustainLoopStart >= F_MOD_MAX_ENVELOPE_POINTS)
		FLog::Warning("IT: Invalid envelope sustain loop start, clamping");

	// Only the loop starts index a point, IT2 compares the loop ends with the next point
	rEnvelope.m_nPoints = FMin(ITEnvelope.m_nPoints, uint8(F_MOD_MAX_ENVELOPE_POINTS));
	rEnvelope.m_iLoopStart = FMin(ITEnvelope.m_LoopStart, uint8(F_MOD_MAX_ENVELOPE_POINTS - 1));
	rEnvelope.m_iLoopEnd = ITEnvelope.m_LoopEnd;
	rEnvelope.m_iSustainStart = FMin(ITEnvelope.m_SustainLoopStart, uint8(F_MOD_MAX_ENVELOPE_POINTS - 1));
	rEnvelope.m_iSustainEnd = ITEnvelope.m_SustainLoopEnd;

	rEnvelope.m_Flags = 0;
	if (ITEnvelope.m_Flags & IT_ENVELOPE_FLAG_ON)
		rEnvelope.m_Flags |= FModuleInstrument::ENVELOPE_FLAG_ON;
	if (ITEnvelope.m_Flags & IT_ENVELOPE_FLAG_LOOP)
		rEnvelope.m_Flags |= FModuleInstrument::ENVELOPE_FLAG_LOOP;
	if (ITEnvelope.m_Flags & IT_ENVELOPE_FLAG_SUSTAIN_LOOP)
		rEnvelope.m_Flags |= FModuleInstrument::ENVELOPE_FLAG_SUSTAIN;
	if (ITEnvelope.m_Flags & IT_ENVELOPE_FLAG_CARRY)
		rEnvelope.m_Flags |= FModuleInstrument::ENVELOPE_FLAG_CARRY;
	if (bPitch && (ITEnvelope.m_Flags & IT_ENVELOPE_FLAG_FILTER))
		rEnvelope.m_Flags |= FModuleInstrument::ENVELOPE_FLAG_FILTER;

	for (int i = 0; i < F_MOD_MAX_ENVELOPE_POINTS; i++)
	{
		const IT_EnvelopePoint& Point = ITEnvelope.m_aPoints[i];
		rEnvelope.m_aPoints[i].x = Point.m_Tick;
		rEnvelope.m_aPoints[i].y = bSigned ? int16(int8(Point.m_Value)) : int16(Point.m_Value);
	}
}

// ----------------------------------------------------------------
// Function:	IT_GetInstrument
// Description:	N/A
// ----------------------------------------------------------------
static void IT_GetInstrument(const IT_Instrument& ITInstrument, FModuleInstrument_IT& rInstrument)
{
	if (ITInstrument.m_NewNoteAction > FModuleInstrument_IT::NNA_NOTE_FADE)
		FLog::Warning("IT: Invalid new note action %i, clamping", ITInstrument.m_NewNoteAction);
	if (ITInstrument.m_DuplicateCheckType > FModuleInstrument_IT::DCT_INSTRUMENT)
		FLog::Warning("IT: Invalid duplicate check type %i, checking the sample", ITInstrument.m_DuplicateCheckType);
	if (ITInstrument.m_DuplicateCheckAction > FModuleInstrument_IT::DCA_NOTE_FADE && ITInstrument.m_DuplicateCheckType != FModuleInstrument_IT::DCT_OFF)
		FLog::Warning("IT: Invalid duplicate check action %i, clamping", ITInstrument.m_DuplicateCheckAction);

	rInstrument.m_bValid = true;
	rInstrument.m_NewNoteAction = FModuleInstrument_IT::LNewNoteAction(FMin(ITInstrument.m_NewNoteAction, uint8(FModuleInstrument_IT::NNA_NOTE_FADE)));
	// IT2 compares the sample for a duplicate check type above 3
	rInstrument.m_DuplicateCheckType = ITInstrument.m_DuplicateCheckType > FModuleInstrument_IT::DCT_INSTRUMENT ? FModuleInstrument_IT::DCT_SAMPLE : FModuleInstrument_IT::LDuplicateCheckType(ITInstrument.m_DuplicateCheckType);
	rInstrument.m_DuplicateCheckAction = FModuleInstrument_IT::LDuplicateCheckAction(FMin(ITInstrument.m_DuplicateCheckAction, uint8(FModuleInstrument_IT::DCA_NOTE_FADE)));
	rInstrument.m_FadeOut = ITInstrument.m_FadeOut;
	rInstrument.m_PitchPanSeparation = ITInstrument.m_PitchPanSeparation;
	rInstrument.m_PitchPanCenter = ITInstrument.m_PitchPanCenter;
	rInstrument.m_GlobalVolume = ITInstrument.m_GlobalVolume;
	rInstrument.m_Panning = ITInstrument.m_Panning & ~IT_INSTRUMENT_PANNING_OFF;
	rInstrument.m_bPanning = (ITInstrument.m_Panning & IT_INSTRUMENT_PANNING_OFF) == 0;
	rInstrument.m_RandomVolume = ITInstrument.m_RandomVolume;
	rInstrument.m_RandomPanning = ITInstrument.m_RandomPanning;
	rInstrument.m_FilterCutoff = ITInstrument.m_FilterCutoff;
	rInstrument.m_FilterResonance = ITInstrument.m_FilterResonance;
	rInstrument.m_MIDIChannel = ITInstrument.m_MIDIChannel;
	rInstrument.m_MIDIProgram = ITInstrument.m_MIDIProgram;

	IT_GetEnvelope(ITInstrument.m_aEnvelopes[0], rInstrument.m_VolumeEnvelope, false, false);
	IT_GetEnvelope(ITInstrument.m_aEnvelopes[1], rInstrument.m_PanningEnvelope, true, false);
	IT_GetEnvelope(ITInstrument.m_aEnvelopes[2], rInstrument.m_PitchEnvelope, true, true);

	// Map keys to notes and samples, treating sample 0 as silent and invalid notes as off
	for (int i = 0; i < F_MOD_MAX_NOTES; i++)
	{
		const uint8 Sample = ITInstrument.m_aKeyboard[i * 2 + 1];
		rInstrument.m_aKeyboard[i].m_Note = uint8(IT_GetNoteNumber(ITInstrument.m_aKeyboard[i * 2]));
		rInstrument.m_aKeyboard[i].m_iSample = Sample == 0 ? uint8(FModuleInstrument::KEYBOARD_NO_SAMPLE) : uint8(Sample - 1);
	}
}

// ----------------------------------------------------------------
// Function:	IT_AddRow
// Description:	Adds the present cells of a row in channel order and clears them
// ----------------------------------------------------------------
static void IT_AddRow(FArray<FModuleNote>& rNotes, FModuleNote aRow[F_MOD_MAX_CHANNELS], const int Row, int& rnChannels)
{
	for (int i = 0; i < F_MOD_MAX_CHANNELS; i++)
	{
		if (aRow[i].m_Mask == 0)
			continue;

		// Index has 64 channels per row until the number of channels is known
		aRow[i].m_Index = uint16(Row * F_MOD_MAX_CHANNELS + i);
		rNotes.PushBack(aRow[i]);
		aRow[i] = FModuleNote();
		rnChannels = FMax(rnChannels, i + 1);
	}
}

// ----------------------------------------------------------------
// Function:	IT_LoadPattern
// Description:	Decode a pattern and restore reused channel values
// ----------------------------------------------------------------
static bool IT_LoadPattern(FReader& rStream, FArray<FModuleNote>& rNotes, int& rnRows, int& rnChannels, IT_PatternWarnings& rWarnings)
{
	uint16 nDataBytes;
	uint16 nRows;
	uint32 Reserved;
	F_MOD_HANDLE_IO(rStream.ReadLE(nDataBytes) && rStream.ReadLE(nRows) && rStream.ReadLE(Reserved));

	if (nRows > IT_MAX_ROWS)
	{
		FLog::Error("IT: %i rows in a pattern, max is %i", nRows, IT_MAX_ROWS);
		return false;
	}

	// IT2 plays a pattern without data as 64 empty rows
	if (nDataBytes == 0 || nRows == 0)
		return true;

	FArray<uint8> Data;
	Data.SetNum(nDataBytes);
	const int nRead = int(rStream.Read(Data.GetPtr(), nDataBytes));
	bool bTruncated = nRead < nDataBytes;

	// Last values of every channel byte, where 0 is the invalid channel -1
	IT_PatternChannel aChannels[IT_PATTERN_CHANNEL_MASK + 1];
	FModuleNote aRow[F_MOD_MAX_CHANNELS];
	int iData = 0;
	int Row = 0;

	// Leave trailing rows empty if pattern data ends early
	while (Row < nRows && iData < nRead)
	{
		const uint8 ChannelVariable = Data[iData++];

		// End of row
		if (ChannelVariable == 0)
		{
			IT_AddRow(rNotes, aRow, Row, rnChannels);
			Row++;
			continue;
		}

		IT_PatternChannel& rChannel = aChannels[ChannelVariable & IT_PATTERN_CHANNEL_MASK];
		const bool bMaskSet = rChannel.m_bMask || (ChannelVariable & IT_PATTERN_NEW_MASK) != 0;

		if (ChannelVariable & IT_PATTERN_NEW_MASK)
		{
			if (iData >= nRead)
			{
				bTruncated = true;
				break;
			}

			rChannel.m_Mask = Data[iData++];
			rChannel.m_bMask = true;
		}

		const uint8 Mask = rChannel.m_Mask;
		const int nFieldBytes = (Mask & IT_PATTERN_NOTE ? 1 : 0) + (Mask & IT_PATTERN_INSTRUMENT ? 1 : 0) + (Mask & IT_PATTERN_VOLUME_COLUMN ? 1 : 0) + (Mask & IT_PATTERN_EFFECT ? 2 : 0);

		if (iData + nFieldBytes > nRead)
		{
			bTruncated = true;
			break;
		}

		if (Mask & IT_PATTERN_NOTE)
		{
			rChannel.m_Note = Data[iData++];
			rChannel.m_bNote = true;
		}

		if (Mask & IT_PATTERN_INSTRUMENT)
		{
			rChannel.m_Instrument = Data[iData++];
			rChannel.m_bInstrument = true;
		}

		if (Mask & IT_PATTERN_VOLUME_COLUMN)
		{
			rChannel.m_VolumeColumn = Data[iData++];
			rChannel.m_bVolumeColumn = true;
		}

		if (Mask & IT_PATTERN_EFFECT)
		{
			rChannel.m_Effect = Data[iData++];
			rChannel.m_EffectParam = Data[iData++];
			rChannel.m_bEffect = true;
		}

		// IT2 writes outside of the 64 channels for these
		const int iChannel = (ChannelVariable & IT_PATTERN_CHANNEL_MASK) - 1;
		if (iChannel < 0 || iChannel >= F_MOD_MAX_CHANNELS)
		{
			rWarnings.m_nInvalidChannels++;
			continue;
		}

		// Last cell of a channel in a row is used
		FModuleNote& rNote = aRow[iChannel];
		if (rNote.m_Mask != 0)
		{
			rWarnings.m_nDuplicateChannels++;
			rNote = FModuleNote();
		}

		rNote.m_Mask = FModuleNote::MASK_PRESENT;

		if (!bMaskSet)
			rWarnings.m_nUnsetValues++;

		if (Mask & (IT_PATTERN_NOTE | IT_PATTERN_LAST_NOTE))
		{
			if (rChannel.m_bNote)
			{
				rNote.m_NoteNumber = IT_GetNoteNumber(rChannel.m_Note);
				rNote.m_Mask |= FModuleNote::MASK_NOTE;
			}
			else
			{
				rWarnings.m_nUnsetValues++;
			}
		}

		if (Mask & (IT_PATTERN_INSTRUMENT | IT_PATTERN_LAST_INSTRUMENT))
		{
			if (rChannel.m_bInstrument)
			{
				rNote.m_iInstrument = int16(rChannel.m_Instrument - 1);
				rNote.m_Mask |= FModuleNote::MASK_INSTRUMENT;
			}
			else
			{
				rWarnings.m_nUnsetValues++;
			}
		}

		if (Mask & (IT_PATTERN_VOLUME_COLUMN | IT_PATTERN_LAST_VOLUME_COLUMN))
		{
			if (rChannel.m_bVolumeColumn)
			{
				rNote.m_VolumeColumn = rChannel.m_VolumeColumn;
				rNote.m_Mask |= FModuleNote::MASK_VOLUME_COLUMN;
			}
			else
			{
				rWarnings.m_nUnsetValues++;
			}
		}

		if (Mask & (IT_PATTERN_EFFECT | IT_PATTERN_LAST_EFFECT))
		{
			if (rChannel.m_bEffect)
			{
				rNote.m_Effect = rChannel.m_Effect;
				rNote.m_EffectParam = rChannel.m_EffectParam;
				rNote.m_Mask |= FModuleNote::MASK_EFFECT;
			}
			else
			{
				rWarnings.m_nUnsetValues++;
			}
		}
	}

	// Add the cells of the row that the data ends in
	if (Row < nRows)
		IT_AddRow(rNotes, aRow, Row, rnChannels);

	if (bTruncated)
		rWarnings.m_nTruncatedPatterns++;

	rnRows = nRows;

	return true;
}

// ----------------------------------------------------------------
// Function:	IT_GetTrackerHints
// Description:	Collect tracker identification hints outside the header
// ----------------------------------------------------------------
static void IT_GetTrackerHints(FReader& rStream, const IT_Header& Header, const FArray<uint32>& InstrumentPointers, const FArray<uint32>& SamplePointers, const FArray<uint32>& PatternPointers, IT_TrackerHints& rHints)
{
	const fint FileSize = rStream.GetSize();

	// Order list ends with an extra order that is not loaded
	uint8 LastOrder;
	if (Header.m_nOrders > 0 && rStream.Seek(FSeekOrigin::BEGIN, 192 + Header.m_nOrders - 1) && rStream.ReadLE(LastOrder))
		rHints.m_bLastOrderEnd = LastOrder == 255;

	// First instrument, sample, pattern or message ends the data after the pointers
	fint FirstData = FileSize;
	const auto FindFirstData = [&FirstData](const FArray<uint32>& Pointers)
	{
		for (const uint32 Pointer : Pointers)
		{
			if (Pointer != 0)
				FirstData = FMin(FirstData, fint(Pointer));
		}
	};

	FindFirstData(InstrumentPointers);
	FindFirstData(SamplePointers);
	FindFirstData(PatternPointers);

	if ((Header.m_Special & IT_SPECIAL_MESSAGE) && Header.m_MessageOffset != 0)
		FirstData = FMin(FirstData, fint(Header.m_MessageOffset));
	if (PatternPointers.GetNum() > 0 && SamplePointers.GetNum() > 0)
		rHints.m_bPatternsFirst = PatternPointers[0] != 0 && PatternPointers[0] < SamplePointers[0];
	if (InstrumentPointers.GetNum() >= 2)
		rHints.m_FirstInstrumentSize = InstrumentPointers[1] - InstrumentPointers[0];

	fint Position = 192 + Header.m_nOrders + (Header.m_nInstruments + Header.m_nSamples + Header.m_nPatterns) * 4;

	// UNMO3 writes no row highlights, pitch wheel depth, reserved field or MIDI flags
	const bool bPossiblyUNMO3 =
		Header.m_CompatibleWith == 0x0214 && (Header.m_CreatedWith == 0x0214 || Header.m_CreatedWith == 0) &&
		Header.m_PatternHighlight == 0 && Header.m_PitchWheelDepth == 0 && Header.m_Reserved == 0 &&
		(Header.m_Flags & (IT_FLAG_MIDI_PITCH_CONTROLLER | IT_FLAG_EMBEDDED_MIDI_CONFIGURATION)) == 0;

	if (bPossiblyUNMO3 && Header.m_CreatedWith == 0)
		rHints.m_bUNMO3 = true;

	// UNMO3 before 2.4.0.1 writes zero instrument pointers in sample mode
	const fint nSamplePointerBytes = fint(Header.m_nSamples) * 4;
	if (bPossiblyUNMO3 && Header.m_nInstruments == 0 && Header.m_nSamples > 0 && Position + nSamplePointerBytes + 2 <= FirstData && rStream.Seek(FSeekOrigin::BEGIN, Position))
	{
		bool bZero = true;
		for (int i = 0; i < Header.m_nSamples && bZero; i++)
		{
			uint32 Pointer;
			bZero = rStream.ReadLE(Pointer) && Pointer == 0;
		}

		if (bZero)
		{
			rHints.m_bUNMO3 = true;
			Position += nSamplePointerBytes;
		}
	}

	// Accept flagged edit history only if it ends before the first data block
	uint16 nEntries = 0;
	const bool bEntries = rStream.Seek(FSeekOrigin::BEGIN, Position) && rStream.ReadLE(nEntries);
	if (Header.m_Special & IT_SPECIAL_EDIT_HISTORY)
	{
		if (bEntries && Position + 2 + fint(nEntries) * 8 <= FirstData)
		{
			Position += 2 + fint(nEntries) * 8;
			rHints.m_bEditHistory = nEntries > 0;
			if (bPossiblyUNMO3 && nEntries == 0)
				rHints.m_bUNMO3 = true;
		}
	}
	else if (bPossiblyUNMO3 && Header.m_Special <= 1 && bEntries && nEntries == 0)
	{
		// UNMO3 before 2.4.0.1 writes an empty edit history without the flag
		rHints.m_bUNMO3 = true;
		Position += 2;
	}

	if ((Header.m_Flags & IT_FLAG_EMBEDDED_MIDI_CONFIGURATION) || (Header.m_Special & IT_SPECIAL_MIDI_CONFIGURATION))
		Position += FModuleSequencer_IT::MIDI_CONFIGURATION_SIZE;

	// ModPlug and OpenMPT store name and plugin chunks before the data and BeRoTracker adds MODU
	const fint ChunkEnd = Position <= FirstData ? FirstData : FileSize;
	const auto IsDigit = [](const char c) { return c >= '0' && c <= '9'; };
	uint32 Id;
	uint32 Size;
	while (Position + 8 <= ChunkEnd && rStream.Seek(FSeekOrigin::BEGIN, Position) && rStream.ReadLE(Id) && rStream.ReadLE(Size))
	{
		Position += 8 + fint(Size);
		if (Id == IT_ID_IMPI || Id == IT_ID_IMPS || Id == IT_ID_XTPM || Id == IT_ID_STPM || Position > ChunkEnd)
			break;

		// Plugins are FX00 - FX99 and F100 - F255
		const char aId[4] = { char(Id), char(Id >> 8), char(Id >> 16), char(Id >> 24) };
		const bool bPlugin = aId[0] == 'F' && (aId[1] == 'X' || IsDigit(aId[1])) && IsDigit(aId[2]) && IsDigit(aId[3]);

		if (Id == IT_ID_PNAM || Id == IT_ID_CNAM || Id == IT_ID_CHFX || bPlugin)
			rHints.m_bModPlugChunks = true;
		else if (Id == IT_ID_MODU)
			rHints.m_bBeRoTracker = true;
	}

	// Converter from XM writes unsigned samples and CheeseTracker names the first sample XXXXXXXX.YYY
	for (int i = 0; i < Header.m_nSamples; i++)
	{
		if (SamplePointers[i] == 0 || !rStream.Seek(FSeekOrigin::BEGIN, SamplePointers[i]))
			continue;

		IT_Sample Sample;
		const bool bRead =
			rStream.ReadLE(Sample.m_Identifier) &&
			rStream.ReadNE(Sample.m_aFilename) &&
			rStream.ReadLE(Sample.m_Zero) &&
			rStream.ReadLE(Sample.m_GlobalVolume) &&
			rStream.ReadLE(Sample.m_Flags) &&
			rStream.ReadLE(Sample.m_Volume) &&
			rStream.ReadNE(Sample.m_aName) &&
			rStream.ReadLE(Sample.m_Convert) &&
			rStream.ReadLE(Sample.m_Panning) &&
			rStream.ReadLE(Sample.m_Length);

		if (!bRead)
			continue;

		if (i == 0)
			rHints.m_bCheeseTrackerFilename = FMemory::Compare(Sample.m_aFilename, "XXXXXXXX.YYY", sizeof(Sample.m_aFilename)) == 0;

		const bool bData = (Sample.m_Flags & IT_SAMPLE_FLAG_ASSOCIATED) && !(Sample.m_Flags & IT_SAMPLE_FLAG_COMPRESSED) && Sample.m_Length > 0;
		if (bData && Sample.m_Convert != IT_CONVERT_MODPLUG_ADPCM && !(Sample.m_Convert & IT_CONVERT_SIGNED))
			rHints.m_bUnsignedSamples = true;
	}
}

// ----------------------------------------------------------------
// Function:	IT_GetTrackerName
// Description:	Identify the tracker from the header and file layout
// ----------------------------------------------------------------
static FString IT_GetTrackerName(const IT_Header& Header, const IT_TrackerHints& Hints)
{
	const uint16 CreatedWith = Header.m_CreatedWith;
	const uint16 CompatibleWith = Header.m_CompatibleWith;
	const uint16 Version = CreatedWith & 0xFFF;

	switch (CreatedWith >> 12)
	{
		case 0:
			break;
		case 1:
			return FModuleUtil::GetSchismTrackerName(Version, Header.m_Reserved);
		case 4:
			return FStringFormat("pyIT %x.%.2x", Version >> 8, Version & 0xFF);
		case 5:
		{
			// OpenMPT normally writes OMPT in the reserved field but IT exports since 1.29 store version details
			if (Header.m_Reserved == IT_ID_OMPT)
				return FModuleUtil::GetOpenMPTName(uint32(Version) << 16);

			const uint32 Build = Version >= 0x129 ? Header.m_Reserved & 0xFFFF : 0;

			return FModuleUtil::GetOpenMPTName(uint32(Version) << 16 | Build) + " (compatibility export)";
		}
		case 6:
			return "BeRoTracker";
		case 7:
			if (CreatedWith == 0x7FFF && CompatibleWith == 0x0215)
				return "munch.py";

			return FStringFormat("ITMCK %x.%x.%x", (Version >> 8) & 0xF, (Version >> 4) & 0xF, Version & 0xF);
		case 0xD:
			if (CreatedWith == 0xDAEB)
				return "spc2it";
			if (CreatedWith == 0xD1CE)
				return "itwriter";

			return "Unknown";
		case 0xE:
			if (CreatedWith == 0xEFFF)
				return "rosetracker";

			return "Unknown";
		default:
			return "Unknown";
	}

	const bool bReserved = Header.m_Reserved != 0;
	const bool bHighlight = Header.m_PatternHighlight != 0;

	if (Hints.m_bBeRoTracker)
		return "BeRoTracker";

	// OpenMPT 1.17.02.26 - 1.18 writes 888h in either version field except for higher MPTM versions
	if (CreatedWith == 0x0888 || CompatibleWith == 0x0888)
		return "OpenMPT 1.17 - 1.18";
	if (CreatedWith > 0x0888)
		return "OpenMPT";

	if (CreatedWith == 0x0214 && CompatibleWith == 0x0202 && !bReserved)
		return "ModPlug Tracker b3.2 - 1.09";

	if (CreatedWith == 0x0300 && CompatibleWith == 0x0300 && !bReserved && Header.m_nOrders == 256 && Header.m_PanningSeparation == 128 && Header.m_PitchWheelDepth == 0)
		return "OpenMPT 1.17.02.20 - 1.17.02.25";

	// IT exports from OpenMPT 1.17 omit ModPlug chunks, a final end order and pan 255 unlike ModPlug 1.09 - 1.16
	if (CreatedWith == 0x0217 && CompatibleWith == 0x0200 && !bReserved)
	{
		bool bUnusedChannelPan = false;
		for (const uint8 Pan : Header.m_aChannelPanning)
		{
			if (Pan == 255)
				bUnusedChannelPan = true;
		}

		if (Hints.m_bModPlugChunks || Hints.m_bLastOrderEnd || bUnusedChannelPan)
			return "ModPlug Tracker 1.09 - 1.16";

		return "OpenMPT 1.17 (compatibility export)";
	}

	const bool bOpenSPC =
		CreatedWith == 0x0214 && CompatibleWith == 0x0200 && Header.m_Flags == (IT_FLAG_STEREO | IT_FLAG_LINEAR_SLIDES) && Header.m_Special == 0 && !bHighlight && !bReserved &&
		Header.m_nInstruments == 0 && Header.m_nPatterns + 1 == Header.m_nOrders && Header.m_GlobalVolume == 128 && Header.m_MixVolume == 100 && Header.m_InitialSpeed == 1 &&
		Header.m_PanningSeparation == 128 && Header.m_PitchWheelDepth == 0 && Header.m_MessageLength == 0 && Header.m_MessageOffset == 0;

	if (bOpenSPC)
		return "OpenSPC conversion";

	// ModPlug Tracker 1.0 saves without row highlights as compatible with IT 2.00
	if (CompatibleWith == 0x0200 && !bHighlight && !bReserved)
	{
		// Up to alpha 4 the patterns are stored before the samples
		if (CreatedWith == 0x0202 && Hints.m_bPatternsFirst)
			return "ModPlug Tracker 1.0 pre-alpha / alpha";

		// Alpha 5 lacks pattern highlights and edit history flags while beta 2 spaces instruments 557 bytes apart
		if (CreatedWith == 0x0214)
		{
			if ((Header.m_Special & (IT_SPECIAL_PATTERN_HIGHLIGHT | IT_SPECIAL_EDIT_HISTORY)) == 0)
				return "ModPlug Tracker 1.0a5";
			if (Hints.m_FirstInstrumentSize == 557)
				return "ModPlug Tracker 1.0b2";

			return "ModPlug Tracker 1.0 alpha / beta";
		}
	}

	if (CreatedWith == 0x0214 && CompatibleWith == 0x0214)
	{
		if (Header.m_Reserved == IT_ID_CHBI)
			return "ChibiTracker";

		const uint16 CheeseTrackerFlags = IT_FLAG_VOLUME_0_OPTIMIZATION | IT_FLAG_INSTRUMENT_MODE | IT_FLAG_MIDI_PITCH_CONTROLLER | IT_FLAG_EMBEDDED_MIDI_CONFIGURATION | IT_FLAG_EXTENDED_FILTER_RANGE;
		const bool bCheeseTracker =
			Header.m_Special <= 1 && Header.m_PitchWheelDepth == 0 && !bReserved && (Header.m_Flags & CheeseTrackerFlags) == IT_FLAG_INSTRUMENT_MODE &&
			Header.m_nSamples > 1 && Hints.m_bCheeseTrackerFilename;

		if (bCheeseTracker)
			return "CheeseTracker";
	}

	if (Hints.m_bUNMO3)
		return "UNMO3";

	// Unknown XM converter writes IT 2.04 with unsigned samples and XM default pans and volumes
	const bool bXMConversion =
		CreatedWith == 0x0204 && CompatibleWith == 0x0200 && Header.m_Special == 0 && !bReserved && Hints.m_bUnsignedSamples &&
		(Header.m_Flags & ~IT_FLAG_LINEAR_SLIDES) == (IT_FLAG_STEREO | IT_FLAG_INSTRUMENT_MODE | IT_FLAG_OLD_EFFECTS) &&
		Header.m_GlobalVolume == 128 && Header.m_MixVolume == 48 && Header.m_PanningSeparation == 128 && Header.m_PitchWheelDepth == 0 && Header.m_MessageLength == 0;

	if (bXMConversion)
	{
		bool bDefaults = true;
		for (int i = 0; i < F_MOD_MAX_CHANNELS; i++)
		{
			if ((Header.m_aChannelPanning[i] != 0x20 && Header.m_aChannelPanning[i] != 0xA0) || Header.m_aChannelVolume[i] != 64)
				bDefaults = false;
		}
		for (int i = 20; i < int(sizeof(Header.m_aSongName)); i++)
		{
			if (Header.m_aSongName[i] != '\0')
				bDefaults = false;
		}

		if (bDefaults)
			return "XM conversion";
	}

	// IT writes an edit history from 2.07
	if (CreatedWith == 0 || CompatibleWith >= 0x0300 || (CreatedWith >= 0x0208 && CreatedWith <= 0x0214 && !bReserved && !Hints.m_bEditHistory))
		return "Unknown";

	// IT 2.15 is compatible with 2.15 and the patches of 2.14 count the created with version up
	if (CompatibleWith > 0x0214)
		return "Impulse Tracker 2.15";

	return FModuleUtil::GetImpulseTrackerName(Version);
}

// ----------------------------------------------------------------
// Function:	LoadIT
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSongLoader::LoadIT(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences&, FModuleInfo* pModuleInfo)
{
	// Read header
	IT_Header Header;
	F_MOD_HANDLE_IO(
		rStream.ReadLE(Header.m_Identifier) &&
		rStream.ReadNE(Header.m_aSongName) &&
		rStream.ReadLE(Header.m_PatternHighlight) &&
		rStream.ReadLE(Header.m_nOrders) &&
		rStream.ReadLE(Header.m_nInstruments) &&
		rStream.ReadLE(Header.m_nSamples) &&
		rStream.ReadLE(Header.m_nPatterns) &&
		rStream.ReadLE(Header.m_CreatedWith) &&
		rStream.ReadLE(Header.m_CompatibleWith) &&
		rStream.ReadLE(Header.m_Flags) &&
		rStream.ReadLE(Header.m_Special) &&
		rStream.ReadLE(Header.m_GlobalVolume) &&
		rStream.ReadLE(Header.m_MixVolume) &&
		rStream.ReadLE(Header.m_InitialSpeed) &&
		rStream.ReadLE(Header.m_InitialTempo) &&
		rStream.ReadLE(Header.m_PanningSeparation) &&
		rStream.ReadLE(Header.m_PitchWheelDepth) &&
		rStream.ReadLE(Header.m_MessageLength) &&
		rStream.ReadLE(Header.m_MessageOffset) &&
		rStream.ReadLE(Header.m_Reserved) &&
		rStream.ReadNE(Header.m_aChannelPanning) &&
		rStream.ReadNE(Header.m_aChannelVolume)
	);

	// Check identifier
	if (Header.m_Identifier != IT_ID_IMPM)
	{
		FLog::Error("IT: Unknown identifier 0x%.4X", Header.m_Identifier);
		return false;
	}

	// Check limits, the order list ends with an extra order that IT2 does not load
	if (Header.m_nOrders > IT_MAX_ORDERS + 1)
	{
		FLog::Error("IT: %i orders, max is %i", Header.m_nOrders, IT_MAX_ORDERS + 1);
		return false;
	}
	if (Header.m_nInstruments > IT_MAX_INSTRUMENTS)
	{
		FLog::Error("IT: %i instruments, max is %i", Header.m_nInstruments, IT_MAX_INSTRUMENTS);
		return false;
	}
	if (Header.m_nSamples > IT_MAX_SAMPLES)
	{
		FLog::Error("IT: %i samples, max is %i", Header.m_nSamples, IT_MAX_SAMPLES);
		return false;
	}
	if (Header.m_nPatterns > FModuleSequencer_IT::MAX_PATTERNS)
		FLog::Warning("IT: %i patterns, only the first %i can play", Header.m_nPatterns, FModuleSequencer_IT::MAX_PATTERNS);

	FModuleSong_IT& rSong = Create<FModuleSong_IT>(rResult);

	// Read pattern orders, 254 is skipped and 255 ends the song
	const int nOrders = FMax(int(Header.m_nOrders) - 1, 0);
	uint8 aOrders[IT_MAX_ORDERS];
	F_MOD_HANDLE_IO(rStream.Read(aOrders, nOrders) == nOrders);
	for (int i = 0; i < F_MOD_MAX_ORDERS; i++)
		rSong.m_aOrders[i] = i < nOrders ? aOrders[i] : 0xFF;
	rSong.m_nOrders = uint16(nOrders);

	// Read pointers
	FArray<uint32> InstrumentPointers;
	FArray<uint32> SamplePointers;
	FArray<uint32> PatternPointers;
	InstrumentPointers.SetNum(Header.m_nInstruments);
	SamplePointers.SetNum(Header.m_nSamples);
	PatternPointers.SetNum(Header.m_nPatterns);

	F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::BEGIN, 192 + Header.m_nOrders));

	for (int i = 0; i < Header.m_nInstruments; i++)
		F_MOD_HANDLE_IO(rStream.ReadLE(InstrumentPointers[i]));

	for (int i = 0; i < Header.m_nSamples; i++)
		F_MOD_HANDLE_IO(rStream.ReadLE(SamplePointers[i]));

	for (int i = 0; i < Header.m_nPatterns; i++)
		F_MOD_HANDLE_IO(rStream.ReadLE(PatternPointers[i]));

	// IT2 skips up to 65534 history entries using a 16-bit byte count
	if (Header.m_Special & IT_SPECIAL_EDIT_HISTORY)
	{
		uint16 nEntries;
		F_MOD_HANDLE_IO(rStream.ReadLE(nEntries));

		if (nEntries == 0xFFFF)
			nEntries--;

		F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::CURRENT, (nEntries * 8) & 0xFFFF));
	}

	// Read the MIDI configuration that the Zxx and SFx macros use
	if (Header.m_Special & IT_SPECIAL_MIDI_CONFIGURATION)
	{
		rSong.m_MIDIConfiguration.SetNum(FModuleSequencer_IT::MIDI_CONFIGURATION_SIZE);
		FMemory::Zero(rSong.m_MIDIConfiguration.GetPtr(), size_t(FModuleSequencer_IT::MIDI_CONFIGURATION_SIZE));

		if (rStream.Read(rSong.m_MIDIConfiguration.GetPtr(), FModuleSequencer_IT::MIDI_CONFIGURATION_SIZE) != FModuleSequencer_IT::MIDI_CONFIGURATION_SIZE)
			FLog::Warning("IT: MIDI configuration is past the end of the file");
	}

	// Read message with carriage returns as line breaks
	if (pModuleInfo != nullptr && (Header.m_Special & IT_SPECIAL_MESSAGE) && Header.m_MessageLength > 0 && Header.m_MessageOffset > 0)
	{
		FArray<char> Message;
		Message.SetNum(FMin(int(Header.m_MessageLength), int(IT_MAX_MESSAGE_LENGTH)));

		if (rStream.Seek(FSeekOrigin::BEGIN, Header.m_MessageOffset))
		{
			const int nRead = int(rStream.Read(Message.GetPtr(), Message.GetNum()));
			pModuleInfo->m_Comment = IT_GetString(Message.GetPtr(), nRead);
			pModuleInfo->m_Comment.Replace('\r', '\n');
		}
	}

	const bool bInstrumentMode = (Header.m_Flags & IT_FLAG_INSTRUMENT_MODE) != 0;

	// Load instruments
	if (bInstrumentMode)
	{
		rSong.AllocateInstruments<FModuleInstrument_IT>(Header.m_nInstruments);

		for (int i = 0; i < Header.m_nInstruments; i++)
		{
			FString Name;
			const uint32 Pointer = InstrumentPointers[i];

			if (Pointer != 0 && fint(Pointer) >= rStream.GetSize())
			{
				FLog::Warning("IT: Instrument %i is past the end of the file, skipping", i + 1);
			}
			else if (Pointer != 0)
			{
				F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::BEGIN, Pointer));

				IT_Instrument ITInstrument;
				if (Header.m_CompatibleWith >= 0x200)
				{
					if (!IT_ReadInstrument(rStream, ITInstrument))
						return false;
				}
				else
				{
					if (!IT_ReadOldInstrument(rStream, ITInstrument))
						return false;
				}

				IT_GetInstrument(ITInstrument, GetInstrument<FModuleInstrument_IT>(rSong, i));
				Name = IT_GetString(ITInstrument.m_aName, sizeof(ITInstrument.m_aName));
			}

			if (pModuleInfo != nullptr)
				pModuleInfo->m_InstrumentNames.PushBack(Name);
		}

		for (int i = 0; i < Header.m_nSamples; i++)
			rSong.m_Samples.PushBack(FUniquePtr<FModuleSample>(new FModuleSample));
	}
	else
	{
		// Every sample is an instrument in sample mode
		rSong.AllocateInstruments<FModuleInstrument_IT>(Header.m_nSamples);

		for (int i = 0; i < Header.m_nSamples; i++)
		{
			rSong.m_Instruments[i]->AllocateSamples(rSong.m_Samples, 1);
			rSong.m_Instruments[i]->m_bValid = SamplePointers[i] != 0;
		}
	}

	// IT2 before 2.14 can mark left-only samples as stereo
	const bool bLeftOnlyStereo = Header.m_CreatedWith >= 0x0001 && Header.m_CreatedWith <= 0x0213;
	int nLeftOnlyStereo = 0;

	// Load samples in file order
	for (int i = 0; i < Header.m_nSamples; i++)
	{
		FString Name;
		const uint32 Pointer = SamplePointers[i];

		// IT2 clears every sample to a blank header with volume 64 before loading
		rSong.m_Samples[i]->m_Volume = 64;

		if (Pointer != 0 && fint(Pointer) >= rStream.GetSize())
		{
			FLog::Warning("IT: Sample %i is past the end of the file, skipping", i + 1);
		}
		else if (Pointer != 0)
		{
			F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::BEGIN, Pointer));

			if (!IT_LoadSample(rStream, *rSong.m_Samples[i], Name, bLeftOnlyStereo, nLeftOnlyStereo))
				return false;
		}

		if (pModuleInfo != nullptr && !bInstrumentMode)
			pModuleInfo->m_InstrumentNames.PushBack(Name);
	}

	if (nLeftOnlyStereo > 0)
		FLog::Warning("IT: Stereo flag of an IT 2.1x sample ignored, playing the left channel (%i samples)", nLeftOnlyStereo);

	// Keyboard of an instrument uses the sample numbers of the song
	if (bInstrumentMode)
	{
		for (FUniquePtr<FModuleInstrument>& rInstrument : rSong.m_Instruments)
		{
			if (rInstrument->m_bValid)
				rInstrument->AssignSongSamples(rSong.m_Samples);
		}
	}

	// Load patterns
	{
		// Pattern that is not in the file plays as 64 empty rows
		const int nLoadedPatterns = FMin(int(Header.m_nPatterns), int(FModuleSequencer_IT::MAX_PATTERNS));
		int nPatterns = nLoadedPatterns;
		for (int i = 0; i < rSong.m_nOrders; i++)
		{
			if (rSong.m_aOrders[i] < FModuleSequencer_IT::MAX_PATTERNS)
				nPatterns = FMax(nPatterns, rSong.m_aOrders[i] + 1);
		}

		FArray<FArray<FModuleNote>> PatternNotes;
		PatternNotes.SetNum(nPatterns);
		FArray<int> PatternRows;
		PatternRows.SetNum(nPatterns, 64);

		IT_PatternWarnings Warnings;
		int nChannels = 1;

		for (int i = 0; i < nLoadedPatterns; i++)
		{
			const uint32 Pointer = PatternPointers[i];
			if (Pointer == 0)
				continue;

			if (fint(Pointer) >= rStream.GetSize())
			{
				FLog::Warning("IT: Pattern %i is past the end of the file, skipping", i);
				continue;
			}

			F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::BEGIN, Pointer));

			if (!IT_LoadPattern(rStream, PatternNotes[i], PatternRows[i], nChannels, Warnings))
				return false;
		}

		if (Warnings.m_nInvalidChannels > 0)
			FLog::Warning("IT: Invalid pattern channel, skipping (%i times)", Warnings.m_nInvalidChannels);
		if (Warnings.m_nDuplicateChannels > 0)
			FLog::Warning("IT: Pattern channel used twice in a row, using the last (%i times)", Warnings.m_nDuplicateChannels);
		if (Warnings.m_nUnsetValues > 0)
			FLog::Warning("IT: Pattern reuses a value that is not set, skipping (%i times)", Warnings.m_nUnsetValues);
		if (Warnings.m_nTruncatedPatterns > 0)
			FLog::Warning("IT: Pattern data is truncated (%i patterns)", Warnings.m_nTruncatedPatterns);

		// Index the notes by the number of channels
		rSong.AllocatePatterns(nPatterns, nLoadedPatterns);

		for (int i = 0; i < nPatterns; i++)
		{
			for (FModuleNote& rNote : PatternNotes[i])
				rNote.m_Index = uint16(rNote.m_Index / F_MOD_MAX_CHANNELS * nChannels + rNote.m_Index % F_MOD_MAX_CHANNELS);

			rSong.m_Patterns[i].Construct(PatternNotes[i], PatternRows[i]);
		}

		rSong.m_nChannels = uint8(nChannels);
	}

	// Initialize
	rSong.m_bLoaded = true;
	rSong.m_Flags = Header.m_Flags;
	rSong.m_InitialTempo = FMax(Header.m_InitialTempo, uint8(IT_MIN_TEMPO));
	rSong.m_InitialSpeed = FMax(Header.m_InitialSpeed, uint8(1));
	rSong.m_InitialGlobalVolume = Header.m_GlobalVolume;
	rSong.m_MixVolume = Header.m_MixVolume;
	rSong.m_PanningSeparation = Header.m_PanningSeparation;
	rSong.m_iRestartPosition = 0;

	FMemory::Copy(rSong.m_aInitialPanning, Header.m_aChannelPanning, sizeof(rSong.m_aInitialPanning));
	FMemory::Copy(rSong.m_aInitialChannelVolume, Header.m_aChannelVolume, sizeof(rSong.m_aInitialChannelVolume));

	// Module info
	if (pModuleInfo != nullptr)
	{
		pModuleInfo->m_Name = IT_GetString(Header.m_aSongName, sizeof(Header.m_aSongName));
		pModuleInfo->m_Name.Trim();
		pModuleInfo->m_Format = "IT (Impulse Tracker)";

		IT_TrackerHints Hints;
		IT_GetTrackerHints(rStream, Header, InstrumentPointers, SamplePointers, PatternPointers, Hints);
		pModuleInfo->m_TrackerName = IT_GetTrackerName(Header, Hints);
	}

	return true;
}
