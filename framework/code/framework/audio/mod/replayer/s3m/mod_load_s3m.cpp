// ----------------------------------------------------------------
// File: mod_load_s3m.cpp
//
// ST3 Sound Blaster and Gravis Ultrasound driver behavior and how this replayer works:
// - Sample pitch as SB in stereo and saved with SB driver
// - Sample pitch of other songs as SB in mono
// - Pan positions as GUS (SB Pro plays each channel hard left or right with the sides swapped)
// - SAx stereo control as SB (GUS driver ignores it)
// - An Oxx offset at or past the loop end of a looped sample wraps into the loop as GUS (SB does not play the note)
// - An instrument without a note keeps the playing sample as GUS (SB swaps to the new sample at the playing position and after ^^ plays it without loop)
// - A Qxy retrigger restarts the sample as GUS (SB keeps the distance to the sample end so a sample that ran out stays silent)
// - An instrument without a note or a note with G after the zero volume optimization stays silent as SB (GUS plays the sample from the loop)
// - Stereo samples (sample flag bit 1), which ST3 does not support, play in stereo as in XM and IT
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/container/array.h>
#include <framework/base/container/arrayview.h>
#include <framework/base/io/stream.h>
#include <framework/base/io/memorystream.h>
#include <framework/audio/mod/replayer/mod_load.h>
#include <framework/audio/mod/replayer/mod_util.h>
#include <framework/audio/mod/replayer/it/mod_channel_it.h>
#include <framework/audio/mod/replayer/it/mod_song_it.h>
#include "mod_channel_st3.h"
#include "mod_song_st3.h"

// S3M constants
constexpr int S3M_MAX_INSTRUMENTS		= 255;			// ST3 has 99 instruments and a pattern stores the instrument in a byte
constexpr int S3M_MAX_PATTERNS			= 256;			// ST3 has 100 patterns and an order stores the pattern in a byte
constexpr int S3M_MAX_ORDERS			= 256;
constexpr int S3M_MASTERVOLUME_STEREO	= F_BIT(7);

// S3M IDs
enum
{
	S3M_ID_SCRM							= 0x4D524353,
	S3M_ID_SCRS							= 0x53524353,
};

// S3M sample type
enum
{
	S3M_SAMPLE_TYPE_SAMPLE				= 1,
	S3M_SAMPLE_TYPE_ADLIB_MELODY		= 2,
	S3M_SAMPLE_TYPE_ADLIB_DRUM			= 3,
	S3M_SAMPLE_TYPE_ADLIB_SNARE			= 4,
	S3M_SAMPLE_TYPE_ADLIB_TOM			= 5,
	S3M_SAMPLE_TYPE_ADLIB_CYMBAL		= 6,
	S3M_SAMPLE_TYPE_ADLIB_HIHAT			= 7,
};

// S3M tracker, the top 4 bits of the created with version
enum
{
	S3M_TRACKER_SCREAM_TRACKER			= 1,
	S3M_TRACKER_IMAGO_ORPHEUS			= 2,
	S3M_TRACKER_IMPULSE_TRACKER			= 3,
	S3M_TRACKER_SCHISM_TRACKER			= 4,
	S3M_TRACKER_OPENMPT					= 5,
	S3M_TRACKER_BEROTRACKER				= 6,
	S3M_TRACKER_CREAMTRACKER			= 7,
};

// S3M created with
enum
{
	S3M_CREATEDWITH_AKORD				= 0x0208,
	S3M_CREATEDWITH_ST300				= 0x1300,
	S3M_CREATEDWITH_ST301				= 0x1301,
	S3M_CREATEDWITH_ST320				= 0x1320,
	S3M_CREATEDWITH_PLAYERPRO			= 0x2013,
	S3M_CREATEDWITH_IT103				= 0x3320,
	S3M_CREATEDWITH_BEROTRACKER_OLD		= 0x4100,
	S3M_CREATEDWITH_GRAOUMF_TRACKER		= 0x5447,
	S3M_CREATEDWITH_NESMUSA				= 0x5700,
	S3M_CREATEDWITH_CAMOTO				= 0xCA00,
};

// S3M header flags
enum
{
	S3M_FLAG_ST2_VIBRATO				= F_BIT(0),
	S3M_FLAG_ST2_TEMPO					= F_BIT(1),
	S3M_FLAG_AMIGA_SLIDES				= F_BIT(2),
	S3M_FLAG_0VOL_OPTIMIZATION			= F_BIT(3),
	S3M_FLAG_AMIGA_LIMITS				= F_BIT(4),
	S3M_FLAG_SB_FILTER					= F_BIT(5),
	S3M_FLAG_ST300_VOLUMESLIDES			= F_BIT(6),
	S3M_FLAG_MODPLUG_OCTAVES			= F_BIT(14),	// Not in the file
	S3M_FLAG_SBPRO_STEREO				= F_BIT(15),	// Not in the file
};

// S3M packed pattern
enum
{
	S3M_PACKED_PATTERN_CHANNEL_MASK		= 31,
	S3M_PACKED_PATTERN_NOTE				= F_BIT(5),
	S3M_PACKED_PATTERN_VOLUME			= F_BIT(6),
	S3M_PACKED_PATTERN_COMMAND			= F_BIT(7),
};

// S3M sample flags
enum
{
	S3M_SAMPLE_FLAG_LOOP				= 1,
	S3M_SAMPLE_FLAG_STEREO				= 2,
	S3M_SAMPLE_FLAG_16BIT				= 4,
};

// ----------------------------------------------------------------
// Struct:		S3M_Header
// Description:	N/A
// ----------------------------------------------------------------
struct S3M_Header
{
	char m_aSongName[28];
	uint8 m_1A;
	uint8 m_Type;
	uint8 m_aUnused[2];
	uint16 m_nOrders;
	uint16 m_nInstruments;
	uint16 m_nPatterns;
	uint16 m_Flags;
	uint16 m_CreatedWith;
	uint16 m_FileFormatInfo;
	uint32 m_Identifier;
	uint8 m_GlobalVolume;
	uint8 m_InitialSpeed;
	uint8 m_InitialTempo;
	uint8 m_MasterVolume;
	uint8 m_UltraClickRemoval;
	uint8 m_DefaultPanSetting;
	uint8 m_aReserved[8];
	uint16 m_Special;
};

// ----------------------------------------------------------------
// Struct:		S3M_Sample
// Description:	N/A
// ----------------------------------------------------------------
struct S3M_Sample
{
	char m_aFilename[12];
	uint8 m_MemSegHigh;
	uint16 m_MemSegLow;
	uint32 m_Length;
	uint32 m_LoopStart;
	uint32 m_LoopEnd;
	uint8 m_Volume;
	uint8 m_Unused;
	uint8 m_Pack;
	uint8 m_Flags;
	uint32 m_C4Freq;
	uint8 m_aUnused[12];
	char m_aName[28];
	uint32 m_Identifier;
};

// ----------------------------------------------------------------
// Struct:		S3M_AdlibInstrument
// Description:	N/A
// ----------------------------------------------------------------
struct S3M_AdlibInstrument
{
	char m_aFilename[12];
	uint8 m_aUnused[3];
	uint8 m_aRegisters[12];
	uint8 m_Volume;
	uint8 m_Disk;
	uint8 m_aUnused2[2];
	uint32 m_C4Freq;
	uint8 m_aUnused3[12];
	char m_aName[28];
};

// ----------------------------------------------------------------
// Struct:		S3M_ConvertITParams
// Description:	N/A
// ----------------------------------------------------------------
struct S3M_ConvertITParams
{
	uint8 m_GlobalVolume;
	uint8 m_InitialTempo;
	uint8 m_MasterVolume;
	uint8 m_aChannelSettings[32];
	uint8 m_aPanSettings[32];
};

// ----------------------------------------------------------------
// Struct:		S3M_TrackerHints
// Description:	What the samples tell about which tracker saved the module
// ----------------------------------------------------------------
struct S3M_TrackerHints
{
	uint16 m_GusAddresses = 0;			// GUS addresses of the samples or-ed together
	int m_nGusAddresses = 0;			// Samples with a GUS address
	bool m_bHasSampleData = false;
	bool m_bPSM2S3M = false;
};

// ----------------------------------------------------------------
// Function:	S3M_LoadInstrument
// Description:	N/A
// ----------------------------------------------------------------
static bool S3M_LoadInstrument(FReader& rStream, FModuleInstrument& rInstrument, FArray<FUniquePtr<FModuleSample>>& rSamples, FModuleInfo* pInfo, const bool bImpulseTracker)
{
	// Read sample type
	uint8 Type;
	F_MOD_HANDLE_IO(rStream.ReadLE(Type));

	if (Type == S3M_SAMPLE_TYPE_SAMPLE)
	{
		// Read sample
		S3M_Sample S3MSample;
		F_MOD_HANDLE_IO(
			rStream.ReadNE(S3MSample.m_aFilename) &&
			rStream.ReadLE(S3MSample.m_MemSegHigh) &&
			rStream.ReadLE(S3MSample.m_MemSegLow) &&
			rStream.ReadLE(S3MSample.m_Length) &&
			rStream.ReadLE(S3MSample.m_LoopStart) &&
			rStream.ReadLE(S3MSample.m_LoopEnd) &&
			rStream.ReadLE(S3MSample.m_Volume) &&
			rStream.ReadLE(S3MSample.m_Unused) &&
			rStream.ReadLE(S3MSample.m_Pack) &&
			rStream.ReadLE(S3MSample.m_Flags) &&
			rStream.ReadLE(S3MSample.m_C4Freq) &&
			rStream.ReadNE(S3MSample.m_aUnused) &&
			rStream.ReadNE(S3MSample.m_aName) &&
			rStream.ReadLE(S3MSample.m_Identifier)
		);

		// Check id
		if (S3MSample.m_Identifier != S3M_ID_SCRS)
		{
			FLog::Error("S3M: Unknown sample identifier 0x%.4X", S3MSample.m_Identifier);
			return false;
		}

		// Check packing
		if (S3MSample.m_Pack != 0)
		{
			FLog::Error("S3M: Sample packing not implemented");
			return false;
		}

		// Add instrument info
		if (pInfo)
		{
			FString Name(S3MSample.m_aName, sizeof(S3MSample.m_aName));
			Name.TrimTrailing();
			pInfo->m_InstrumentNames.PushBack(Name);
		}

		// Allocate sample
		rInstrument.m_bValid = true;
		rInstrument.AllocateSamples(rSamples, 1);
		FModuleSample& rSample = rInstrument.GetSample(0);

		// Initialize sample
		rSample.m_bValid = true;
		rSample.m_FineTune = FMin(int32(S3MSample.m_C4Freq), 65535) & 0xFFFF;
		rSample.m_Volume = uint8(FClamp(int8(S3MSample.m_Volume), int8(0), int8(64)));
		rSample.m_Panning = 128;
		rSample.m_LoopStart = int32(FMin(S3MSample.m_LoopStart, S3MSample.m_Length));
		rSample.m_LoopEnd = int32(FMin(FMax(S3MSample.m_LoopEnd, S3MSample.m_LoopStart + 1), S3MSample.m_Length));
		rSample.m_nSamples = S3MSample.m_Length;
		rSample.m_RelativeNote = 0;

		// ST3 turns off a loop that ends at the loop start
		if ((S3MSample.m_Flags & S3M_SAMPLE_FLAG_LOOP) && S3MSample.m_LoopEnd != S3MSample.m_LoopStart)
			rSample.m_LoopMode = FModuleWaveform::LLoopMode::FORWARD;
		else
			rSample.m_LoopMode = FModuleWaveform::LLoopMode::NONE;

		// Non-standard S3M: a stereo sample stores the left channel and then the right one. IT2 only loads the left one
		const bool bStereo = (S3MSample.m_Flags & S3M_SAMPLE_FLAG_STEREO) != 0 && !bImpulseTracker;
		const bool b16Bit = (S3MSample.m_Flags & S3M_SAMPLE_FLAG_16BIT) != 0;
		const int nValues = rSample.m_nSamples * (bStereo ? 2 : 1);

		// ST3 keeps the length of a sample that the end of the file cuts off. The missing data is silent
		const fint Offset = (fint(S3MSample.m_MemSegHigh) << 16 | fint(S3MSample.m_MemSegLow)) << 4;
		const int nRead = int(FClamp((rStream.GetSize() - Offset) / (b16Bit ? 2 : 1), fint(0), fint(nValues)));
		if (nRead < nValues)
			FLog::Warning("S3M: Sample data is truncated");

		// Read sample data
		if (nRead > 0)
			F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::BEGIN, Offset));

		if (b16Bit)
		{
			FArray<int16> SampleData;
			SampleData.SetNum(nValues);
			SampleData.SetMemoryZero();

			F_MOD_HANDLE_IO(rStream.ReadArrayLE(SampleData.GetPtr(), nRead));

			for (int i = 0; i < nRead; i++)
				SampleData[i] = (uint16)SampleData[i] - 0x8000;

			// Allocate waveform
			if (bStereo)
				rSample.m_Waveform.AllocateStereo(SampleData.GetPtr(), SampleData.GetPtr() + rSample.m_nSamples, rSample.m_nSamples);
			else
				rSample.m_Waveform.Allocate(SampleData.GetPtr(), rSample.m_nSamples);
		}
		else
		{
			FArray<int8> SampleData;
			SampleData.SetNum(nValues);
			SampleData.SetMemoryZero();

			F_MOD_HANDLE_IO(rStream.ReadArrayNE(SampleData.GetPtr(), nRead));

			for (int i = 0; i < nRead; i++)
				SampleData[i] = (uint8)SampleData[i] - 0x80;

			// Allocate waveform
			if (bStereo)
				rSample.m_Waveform.AllocateStereo(SampleData.GetPtr(), SampleData.GetPtr() + rSample.m_nSamples, rSample.m_nSamples);
			else
				rSample.m_Waveform.Allocate(SampleData.GetPtr(), rSample.m_nSamples);
		}
	}
	else if (Type >= S3M_SAMPLE_TYPE_ADLIB_MELODY)
	{
		// Read AdLib instrument
		S3M_AdlibInstrument S3MAdlib;
		F_MOD_HANDLE_IO(
			rStream.ReadNE(S3MAdlib.m_aFilename) &&
			rStream.ReadNE(S3MAdlib.m_aUnused) &&
			rStream.ReadNE(S3MAdlib.m_aRegisters) &&
			rStream.ReadLE(S3MAdlib.m_Volume) &&
			rStream.ReadLE(S3MAdlib.m_Disk) &&
			rStream.ReadNE(S3MAdlib.m_aUnused2) &&
			rStream.ReadLE(S3MAdlib.m_C4Freq) &&
			rStream.ReadNE(S3MAdlib.m_aUnused3) &&
			rStream.ReadNE(S3MAdlib.m_aName)
		);

		// Add instrument info
		if (pInfo)
		{
			FString Name(S3MAdlib.m_aName, sizeof(S3MAdlib.m_aName));
			Name.TrimTrailing();
			pInfo->m_InstrumentNames.PushBack(Name);
		}

		// AdLib instrument has no samples and is only played by AdLib channels
		rInstrument.m_bValid = false;
		rInstrument.m_bAdlib = true;
		rInstrument.m_Adlib.m_Volume = S3MAdlib.m_Volume;
		rInstrument.m_Adlib.m_C4Frequency = uint16(S3MAdlib.m_C4Freq);
		rInstrument.m_Adlib.m_bMelody = Type == S3M_SAMPLE_TYPE_ADLIB_MELODY;
		FMemory::Copy(rInstrument.m_Adlib.m_aRegisters, S3MAdlib.m_aRegisters, sizeof(rInstrument.m_Adlib.m_aRegisters));
	}
	else
	{
		rInstrument.m_bValid = false;
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	S3M_IsNoteDelay
// Description:	N/A
// ----------------------------------------------------------------
static bool S3M_IsNoteDelay(const FModuleNote& Note)
{
	return Note.m_Effect == FModuleChannel_ST3::EFFECT_S_COMMANDS && Note.GetEffectParamX() == FModuleChannel_ST3::EFFECT_S_NOTE_DELAY;
}

// ----------------------------------------------------------------
// Function:	S3M_AddRow
// Description:	N/A
// ----------------------------------------------------------------
static void S3M_AddRow(FArray<FModuleNote>& rNotes, FModuleNote aRow[F_MOD_MAX_CHANNELS], FArray<FModuleNote> aPrevious[F_MOD_MAX_CHANNELS], const int Row, const int nChannels)
{
	for (int i = 0; i < nChannels; i++)
	{
		if (aRow[i].IsEmpty() && !aPrevious[i].IsEmpty())
			aRow[i] = aPrevious[i].PopBack();

		if (!aRow[i].IsEmpty())
		{
			aPrevious[i].PushBack(aRow[i]);

			for (FModuleNote& rNote : aPrevious[i])
			{
				rNote.m_Index = uint16(Row * nChannels + i);
				rNotes.PushBack(rNote);
			}
		}

		aRow[i] = FModuleNote();
		aPrevious[i].Clear();
	}
}

// ----------------------------------------------------------------
// Function:	S3M_LoadPattern
// Description:	N/A
// ----------------------------------------------------------------
static bool S3M_LoadPattern(FReader& rStream, FModulePattern& rPattern, int aChannelMap[32], int nChannels, int nOctaves, int& rnIgnoredNotes, const bool bImpulseTracker)
{
	// Length includes itself. ST3 reads the bytes past it as mostly zero while IT2 reads the full length
	uint16 ByteLength;
	F_MOD_HANDLE_IO(rStream.ReadLE(ByteLength));

	FMemoryWriter PatternWriter;
	rStream.ReadTo(PatternWriter, bImpulseTracker ? ByteLength : FMax(ByteLength - 2, 0));

	FMemoryReader PatternReader(PatternWriter);
	FArray<FModuleNote> Notes;
	FModuleNote aRow[F_MOD_MAX_CHANNELS];
	FArray<FModuleNote> aPrevious[F_MOD_MAX_CHANNELS];

	for (int Row = 0; Row < 64;)
	{
		uint8 PackedData = 0;
		PatternReader.ReadNE(PackedData);

		if (PackedData)
		{
			const int iChannel = aChannelMap[PackedData & S3M_PACKED_PATTERN_CHANNEL_MASK];

			// Check if channel is enabled
			if (iChannel != -1)
			{
				FModuleNote& rNote = aRow[iChannel];

				if ((rNote.m_NoteNumber != -1 || rNote.m_iInstrument != -1 || rNote.m_VolumeColumn) && !S3M_IsNoteDelay(rNote) && !bImpulseTracker)
					aPrevious[iChannel].PushBack(rNote);

				// Has note
				if (PackedData & S3M_PACKED_PATTERN_NOTE)
				{
					uint8 Byte = 0;
					PatternReader.ReadLE(Byte);

					if (Byte == 255)
					{
						rNote.m_NoteNumber = -1;
					}
					else if (Byte == 254)
					{
						rNote.m_NoteNumber = F_MOD_NOTE_KEY_OFF;
					}
					else
					{
						// Compute note number
						// 4 bits for note number and 4 bits for octave
						const int NoteNumber = (Byte & 0xF) + 12 * (Byte >> 4);
						if (NoteNumber >= 12 * nOctaves)
						{
							rNote.m_NoteNumber = -1;
							rnIgnoredNotes++;
						}
						else
						{
							rNote.m_NoteNumber = int8(NoteNumber);
						}
					}

					uint8 iInstrument = 0;
					PatternReader.ReadLE(iInstrument);
					rNote.m_iInstrument = iInstrument - 1;
				}

				// Has volume
				if (PackedData & S3M_PACKED_PATTERN_VOLUME)
				{
					uint8 Volume = 0;
					PatternReader.ReadLE(Volume);

					// ST3 reads a volume of 255 as no volume
					rNote.m_VolumeColumn = 0;
					if (Volume != 255)
						rNote.m_VolumeColumn = FMin(Volume, uint8(64)) + 1; // 0 = no volume change, hence the +1
				}

				// Has command
				if (PackedData & S3M_PACKED_PATTERN_COMMAND)
				{
					PatternReader.ReadLE(rNote.m_Effect);
					PatternReader.ReadLE(rNote.m_EffectParam);
				}
			}
			else
			{
				// Huh
				if (PackedData & S3M_PACKED_PATTERN_NOTE)
					PatternReader.Seek(FSeekOrigin::CURRENT, 2);
				if (PackedData & S3M_PACKED_PATTERN_VOLUME)
					PatternReader.Seek(FSeekOrigin::CURRENT, 1);
				if (PackedData & S3M_PACKED_PATTERN_COMMAND)
					PatternReader.Seek(FSeekOrigin::CURRENT, 2);
			}
		}
		else
		{
			S3M_AddRow(Notes, aRow, aPrevious, Row, nChannels);
			Row++;
		}
	}

	rPattern.Construct(Notes, 64);

	return true;
}

// ----------------------------------------------------------------
// Function:	S3M_BuildChannelMap
// Description:	Maps S3M channel index to internal channel index
//				AdLib drum channels (25 - 31) are dropped
// ----------------------------------------------------------------
static int S3M_BuildChannelMap(const uint8 aChannelSettings[32], const bool bConvertToIT, int aChannelMap[32], sint8 aAdlibChannel[F_MOD_MAX_CHANNELS])
{
	// AdLib drum channels (25 - 31) are dropped as no known module has a drum instrument
	int nChannels = 0;
	int aSettingChannel[25];
	FMemory::Fill(aSettingChannel, sizeof(aSettingChannel), 0xFF);

	for (int i = 0; i < 32; i++)
	{
		const uint8 Setting = aChannelSettings[i];
		aChannelMap[i] = -1;

		if (bConvertToIT)
		{
			// IT2 plays every channel as a sample channel and mutes the disabled ones
			aChannelMap[i] = nChannels++;
		}
		else if (Setting < 25)
		{
			if (aSettingChannel[Setting] == -1)
			{
				// Channel 16 is AdLib melody channels, drum channels (25 - 31) are ignored
				if (Setting >= 16)
					aAdlibChannel[nChannels] = sint8(Setting - 16);

				aSettingChannel[Setting] = nChannels++;
			}

			aChannelMap[i] = aSettingChannel[Setting];
		}
	}

	return nChannels;
}

// ----------------------------------------------------------------
// Function:	S3M_SetInitialPanning
// Description:	N/A
// ----------------------------------------------------------------
static void S3M_SetInitialPanning(const uint8 aChannelSettings[32], const uint8 aPanSettings[32], const int aChannelMap[32], uint8 aInitialPanning[F_MOD_MAX_CHANNELS])
{
	// Default stereo panning by channel type
	for (int i = 0; i < 32; i++)
	{
		const int iChannel = aChannelMap[i];
		if (iChannel != -1)
		{
			const int DefaultPanning = aChannelSettings[i] < 8 ? 0x3 : 0xC;
			aInitialPanning[iChannel] = uint8(DefaultPanning * 256 / 16 + 8);
		}
	}

	// Columns with the same setting share a channel, so the last column pan wins
	for (int i = 0; i < 32; i++)
	{
		if (aPanSettings[i] & F_BIT(5))
		{
			for (int j = 0; j < 32; j++)
			{
				if (aChannelMap[j] != -1 && aChannelSettings[j] == (aChannelSettings[i] & 0x7F))
				{
					aInitialPanning[aChannelMap[j]] = uint8((aPanSettings[i] & 0xF) * 256 / 16 + 8);
					break;
				}
			}
		}
	}
}

// ----------------------------------------------------------------
// Function:	S3M_GetAdlibGain
// Description:	Returns the gain of the AdLib channels for the header master volume
// ----------------------------------------------------------------
static float32 S3M_GetAdlibGain(const uint8 HeaderMasterVolume)
{
	// Adjust AdLib gain because ST3 applies master volume only to samples
	const bool bStereo = (HeaderMasterVolume & S3M_MASTERVOLUME_STEREO) != 0;
	int MasterVolume = HeaderMasterVolume & 127;

	if (bStereo)
	{
		MasterVolume = MasterVolume * 11 / 8 - 2;
		if (MasterVolume < 0)
			MasterVolume = 127;
	}
	else if (MasterVolume == 0)
	{
		MasterVolume = 0x30;
	}

	// Double stereo gain to match the level of hard-panned samples on the Sound Blaster in ST3
	return (bStereo ? 188.0f : 94.0f) / float32(FClamp(MasterVolume, 16, 127));
}

// ----------------------------------------------------------------
// Function:	S3M_GetTrackerHints
// Description:	Reads the sample fields that trackers write differently
// ----------------------------------------------------------------
static void S3M_GetTrackerHints(FReader& rStream, const FArrayView<uint16>& InstrumentPointers, S3M_TrackerHints& rHints)
{
	for (const uint16 Pointer : InstrumentPointers)
	{
		// Bartcore PSM2S3M writes "Converted from PSM to S3M with PSM2S3M <version>" over the first sample names
		const fint Offset = fint(Pointer) * 16;
		char aName[28];
		if (rStream.Seek(FSeekOrigin::BEGIN, Offset + 0x30) && rStream.ReadNE(aName) && FStringView(aName, sizeof(aName)).Find("PSM2S3M") != F_STRING_INVALID_POSITION)
			rHints.m_bPSM2S3M = true;

		// Length and GUS address of an empty or PCM sample
		uint8 Type;
		uint32 Length;
		uint16 GusAddress;

		if (!rStream.Seek(FSeekOrigin::BEGIN, Offset) || !rStream.ReadLE(Type) || Type >= S3M_SAMPLE_TYPE_ADLIB_MELODY)
			continue;
		if (!rStream.Seek(FSeekOrigin::BEGIN, Offset + 0x10) || !rStream.ReadLE(Length) || !rStream.Seek(FSeekOrigin::BEGIN, Offset + 0x28) || !rStream.ReadLE(GusAddress))
			continue;

		if (Length != 0)
			rHints.m_bHasSampleData = true;

		rHints.m_GusAddresses |= GusAddress;
		if (GusAddress != 0)
			rHints.m_nGusAddresses++;
	}
}

// ----------------------------------------------------------------
// Function:	S3M_IsSavedOnSB
// Description:	Returns true if ST3 saved the module with the SB driver
// ----------------------------------------------------------------
static bool S3M_IsSavedOnSB(const S3M_Header& Header, const S3M_TrackerHints& Hints)
{
	// SB writes 1 as every address and GUS puts the first sample at 1, so a single sample could be either
	return Header.m_CreatedWith >> 12 == S3M_TRACKER_SCREAM_TRACKER && Hints.m_GusAddresses == 1 && Hints.m_nGusAddresses >= 2;
}

// ----------------------------------------------------------------
// Function:	S3M_IsSavedOnGUS
// Description:	Returns true if ST3 saved the module with the GUS driver
// ----------------------------------------------------------------
static bool S3M_IsSavedOnGUS(const S3M_Header& Header, const S3M_TrackerHints& Hints)
{
	return Header.m_CreatedWith >> 12 == S3M_TRACKER_SCREAM_TRACKER && Hints.m_GusAddresses > 1;
}

// ----------------------------------------------------------------
// Function:	S3M_HasModPlugHeader
// Description:	Returns true if the header is written the way ModPlug Tracker and Schism Tracker write it
// ----------------------------------------------------------------
static bool S3M_HasModPlugHeader(const S3M_Header& Header, const FArrayView<uint16>& InstrumentPointers, const FArrayView<uint16>& PatternPointers)
{
	// ST3.20 with only the Amiga limits and ST3.00 volume slides flags, an even order count, pan settings and the patterns after the samples
	const bool bST320 = Header.m_CreatedWith == S3M_CREATEDWITH_ST320 && Header.m_Special == 0 && Header.m_UltraClickRemoval == 0;
	const bool bPatternsLast = InstrumentPointers.GetNum() > 0 && PatternPointers.GetNum() > 0 && PatternPointers[0] > InstrumentPointers[0];

	return bST320 && (Header.m_nOrders & 1) == 0 && (Header.m_Flags & ~(S3M_FLAG_AMIGA_LIMITS | S3M_FLAG_ST300_VOLUMESLIDES)) == 0 && Header.m_DefaultPanSetting == 252 && bPatternsLast;
}

// ----------------------------------------------------------------
// Function:	S3M_IsSavedByModPlug
// Description:	Returns true if ModPlug Tracker or OpenMPT saved the module
// ----------------------------------------------------------------
static bool S3M_IsSavedByModPlug(const S3M_Header& Header, const FArrayView<uint16>& InstrumentPointers, const FArrayView<uint16>& PatternPointers)
{
	// ModPlug Tracker writes an order count that is a multiple of 16
	return Header.m_CreatedWith >> 12 == S3M_TRACKER_OPENMPT || (S3M_HasModPlugHeader(Header, InstrumentPointers, PatternPointers) && (Header.m_nOrders & 15) == 0);
}

// ----------------------------------------------------------------
// Function:	S3M_GetConverterName
// Description:	Identifies the converters that save as ST3 without GUS addresses
// ----------------------------------------------------------------
static const char* S3M_GetConverterName(const S3M_Header& Header)
{
	const bool bPanSettings = Header.m_DefaultPanSetting == 252;

	// S3M rips of Epic MegaGames PSM music save as ST3.20 with an ultra click removal of 16 and only the ST3.00 volume slides flag
	if (Header.m_CreatedWith == S3M_CREATEDWITH_ST320 && Header.m_UltraClickRemoval == 16 && Header.m_Flags == S3M_FLAG_ST300_VOLUMESLIDES && bPanSettings)
		return "PSM to S3M";

	if (Header.m_CreatedWith != S3M_CREATEDWITH_ST301 || Header.m_UltraClickRemoval != 0)
		return "Unknown";

	if ((Header.m_Flags & ~(S3M_FLAG_AMIGA_LIMITS | S3M_FLAG_ST300_VOLUMESLIDES)) == 0 && (Header.m_MasterVolume & S3M_MASTERVOLUME_STEREO) && bPanSettings)
		return "UNMO3";
	if (Header.m_Flags != 0 || bPanSettings)
		return "Unknown";

	// deMODifier converts from SoundSmith and Kosmic To-S3M from MTM
	if (Header.m_GlobalVolume == 48 && Header.m_MasterVolume == 176 && Header.m_InitialTempo == 150)
		return "deMODifier";
	if (Header.m_GlobalVolume == 64 && (Header.m_MasterVolume & 127) == 48 && Header.m_InitialSpeed == 6 && Header.m_InitialTempo == 125)
		return "Kosmic To-S3M";

	return "Unknown";
}

// ----------------------------------------------------------------
// Function:	S3M_GetTrackerName
// Description:	Identifies the tracker from the version fields, the header values that it writes and the hints
// ----------------------------------------------------------------
static FString S3M_GetTrackerName(const S3M_Header& Header, const uint8 aChannelSettings[32], const uint8 aPanSettings[32], const FArrayView<uint16>& InstrumentPointers, const FArrayView<uint16>& PatternPointers, const S3M_TrackerHints& Hints)
{
	const uint16 CreatedWith = Header.m_CreatedWith;
	const uint16 Version = CreatedWith & 0xFFF;
	const FString VersionName = FStringFormat(" %x.%.2x", Version >> 8, Version & 0xFF);

	// Schism Tracker and OpenMPT write the rest of their version in the first reserved field
	const uint16 Reserved = uint16(Header.m_aReserved[0] | Header.m_aReserved[1] << 8);

	switch (CreatedWith >> 12)
	{
		case 0:
			if (CreatedWith == S3M_CREATEDWITH_AKORD)
				return "Akord";

			return "Unknown";
		case S3M_TRACKER_SCREAM_TRACKER:
			break;
		case S3M_TRACKER_IMAGO_ORPHEUS:
			if (CreatedWith == S3M_CREATEDWITH_PLAYERPRO)
				return "PlayerPRO";

			return "Imago Orpheus" + VersionName;
		case S3M_TRACKER_IMPULSE_TRACKER:
			if (CreatedWith == S3M_CREATEDWITH_IT103)
				return "Impulse Tracker 1.03";

			return FModuleUtil::GetImpulseTrackerName(Version);
		case S3M_TRACKER_SCHISM_TRACKER:
			// BeRoTracker writes 4100h from 2004 to 2012
			if (CreatedWith == S3M_CREATEDWITH_BEROTRACKER_OLD)
				return "BeRoTracker";

			return FModuleUtil::GetSchismTrackerName(Version, Reserved);
		case S3M_TRACKER_OPENMPT:
			if ((CreatedWith & 0xFF00) == S3M_CREATEDWITH_NESMUSA)
				return "NESMusa" + VersionName;

			// Liquid Tracker identifies as OpenMPT with an ultra click removal of 16, which OpenMPT only writes with the full version from 1.29
			if (Reserved == 0 && Header.m_UltraClickRemoval == 16 && aChannelSettings[1] != 1)
				return "Liquid Tracker" + VersionName;
			if (CreatedWith == S3M_CREATEDWITH_GRAOUMF_TRACKER)
				return "Graoumf Tracker";

			return FModuleUtil::GetOpenMPTName(uint32(Version) << 16 | (Version >= 0x129 ? uint32(Reserved) : 0u));
		case S3M_TRACKER_BEROTRACKER:
			return "BeRoTracker";
		case S3M_TRACKER_CREAMTRACKER:
			return "CreamTracker";
		default:
			if (CreatedWith == S3M_CREATEDWITH_CAMOTO)
				return "Camoto";

			return "Unknown";
	}

	if (FMemory::IsEqual(Header.m_aReserved, "SCLUB2.0", sizeof(Header.m_aReserved)))
		return "Sound Club 2";

	// PSM2S3M saves as ST3.00 without GUS addresses, which some early 3.00 versions also do
	if (Hints.m_bPSM2S3M)
		return "PSM2S3M";

	const bool bStereo = (Header.m_MasterVolume & S3M_MASTERVOLUME_STEREO) != 0;
	const bool bPanSettings = Header.m_DefaultPanSetting == 252;
	const bool bST320 = CreatedWith == S3M_CREATEDWITH_ST320 && Header.m_Special == 0 && Header.m_UltraClickRemoval == 0;

	if (S3M_HasModPlugHeader(Header, InstrumentPointers, PatternPointers))
	{
		// ModPlug Tracker writes an order count that is a multiple of 16
		if ((Header.m_nOrders & 15) != 0)
			return bStereo ? "Schism Tracker" : "Unknown";

		// ModPlug Tracker 1.0 alpha 5 saves mono songs
		if (!bStereo)
			return "ModPlug Tracker 1.0 alpha";

		int nChannels = 4;
		for (int i = 0; i < 32; i++)
		{
			if (aChannelSettings[i] != 255)
				nChannels = i + 1;
		}
		if (nChannels == 32)
			return "ModPlug Tracker / OpenMPT 1.17";

		// ModPlug Tracker sets the pan of every channel up to 1.16.203
		for (int i = 0; i < nChannels; i++)
		{
			if (aPanSettings[i] < 16)
				return "ModPlug Tracker 1.16 / OpenMPT 1.17";
		}

		return "ModPlug Tracker";
	}

	// PlayerPRO and Velvet Studio, which always saves stereo songs, save as ST3.20 without flags and pan settings
	if (bST320 && Header.m_Flags == 0 && !bPanSettings)
		return Header.m_GlobalVolume == 64 && Header.m_MasterVolume == 48 ? "PlayerPRO" : "Velvet Studio";
	if (bST320 && Header.m_Flags == S3M_FLAG_0VOL_OPTIMIZATION && !bPanSettings)
		return "Impulse Tracker < 1.03";

	// ST3 writes a GUS address for every sample in use, except for some early 3.00 versions
	if (Hints.m_bHasSampleData && Hints.m_GusAddresses == 0 && CreatedWith != S3M_CREATEDWITH_ST300)
		return S3M_GetConverterName(Header);

	// 3.21 writes 3.20 as the version
	const char* pDriver = S3M_IsSavedOnGUS(Header, Hints) ? " (GUS)" : " (SB)";
	if (CreatedWith == S3M_CREATEDWITH_ST320)
		return FString("Scream Tracker 3.20 - 3.21") + pDriver;

	return "Scream Tracker" + VersionName + pDriver;
}

// ----------------------------------------------------------------
// Function:	LoadS3M
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSongLoader::LoadS3M(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences& Preferences, FModuleInfo* pModuleInfo)
{
	// Read header
	S3M_Header Header;
	F_MOD_HANDLE_IO(
		rStream.ReadNE(Header.m_aSongName) &&
		rStream.ReadLE(Header.m_1A) &&
		rStream.ReadLE(Header.m_Type) &&
		rStream.ReadNE(Header.m_aUnused) &&
		rStream.ReadLE(Header.m_nOrders) &&
		rStream.ReadLE(Header.m_nInstruments) &&
		rStream.ReadLE(Header.m_nPatterns) &&
		rStream.ReadLE(Header.m_Flags) &&
		rStream.ReadLE(Header.m_CreatedWith) &&
		rStream.ReadLE(Header.m_FileFormatInfo) &&
		rStream.ReadLE(Header.m_Identifier) &&
		rStream.ReadLE(Header.m_GlobalVolume) &&
		rStream.ReadLE(Header.m_InitialSpeed) &&
		rStream.ReadLE(Header.m_InitialTempo) &&
		rStream.ReadLE(Header.m_MasterVolume) &&
		rStream.ReadLE(Header.m_UltraClickRemoval) &&
		rStream.ReadLE(Header.m_DefaultPanSetting) &&
		rStream.ReadNE(Header.m_aReserved) &&
		rStream.ReadLE(Header.m_Special)
	);

	// Check 0x1A, but don't fail on it
	if (Header.m_1A != 0x1A)
		FLog::Warning("S3M: 0x1A is 0x%.2X", Header.m_1A);

	// Check type
	if (Header.m_Type != 0x10)
	{
		FLog::Error("S3M: Unknown type 0x%.2X", Header.m_Type);
		return false;
	}

	// Check identifier
	if (Header.m_Identifier != S3M_ID_SCRM)
	{
		FLog::Error("S3M: Unknown identifier 0x%.4X", Header.m_Identifier);
		return false;
	}

	// Check limits
	if (Header.m_nInstruments > S3M_MAX_INSTRUMENTS)
	{
		FLog::Error("S3M: %i instruments, max is %i", Header.m_nInstruments, S3M_MAX_INSTRUMENTS);
		return false;
	}
	if (Header.m_nPatterns > S3M_MAX_PATTERNS)
	{
		FLog::Error("S3M: %i patterns, max is %i", Header.m_nPatterns, S3M_MAX_PATTERNS);
		return false;
	}

	// Play a module that Impulse Tracker saved as IT2 loads it
	const bool bConvertToIT = Preferences.m_bConvertS3MToIT && Header.m_CreatedWith >> 12 == S3M_TRACKER_IMPULSE_TRACKER;
	if (bConvertToIT)
		Create<FModuleSong_IT>(rResult);
	else
		Create<FModuleSong_ST3>(rResult);

	FModuleSong& rSong = *rResult;

	// Check flags
	uint16 Flags = Header.m_Flags;
	if (Header.m_CreatedWith == S3M_CREATEDWITH_ST300)
		Flags |= S3M_FLAG_ST300_VOLUMESLIDES;

	if (Header.m_Flags & S3M_FLAG_SB_FILTER)
		FLog::Warning("S3M: \"enable filter/sfx with sb\" not implemented");

	// Read channel settings
	uint8 aChannelSettings[32];
	F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::BEGIN, 0x40));
	F_MOD_HANDLE_IO(rStream.ReadNE(aChannelSettings));

	// Read pattern orders. ST3 and IT2 play a module with more than 256 orders, where IT2 drops the rest
	const uint16 nOrders = FMin(Header.m_nOrders, uint16(S3M_MAX_ORDERS));
	uint8 aOrders[S3M_MAX_ORDERS];
	F_MOD_HANDLE_IO(rStream.Read(aOrders, nOrders));
	for (int i = 0; i < F_MOD_MAX_ORDERS; i++)
		rSong.m_aOrders[i] = i < nOrders ? aOrders[i] : 0xFF;
	rSong.m_nOrders = nOrders;

	for (int i = nOrders; i < Header.m_nOrders; i++)
	{
		uint8 Order;
		F_MOD_HANDLE_IO(rStream.ReadLE(Order));
		if (Order < 254)
			FLog::Warning("S3M: Order %i is past the order limit", i);
	}

	// Read parapointers
	FArrayInplace<uint16, S3M_MAX_INSTRUMENTS> InstrumentPointers;
	FArrayInplace<uint16, S3M_MAX_PATTERNS> PatternPointers;

	InstrumentPointers.SetNum(Header.m_nInstruments);
	for (int i = 0; i < Header.m_nInstruments; i++)
		F_MOD_HANDLE_IO(rStream.ReadLE(InstrumentPointers[i]));

	PatternPointers.SetNum(Header.m_nPatterns);
	for (int i = 0; i < Header.m_nPatterns; i++)
		F_MOD_HANDLE_IO(rStream.ReadLE(PatternPointers[i]));

	// Map S3M channel index to internal channel index
	int aChannelMap[32];
	sint8 aAdlibChannel[F_MOD_MAX_CHANNELS];
	FMemory::Fill(aAdlibChannel, sizeof(aAdlibChannel), 0xFF);
	const int nChannels = S3M_BuildChannelMap(aChannelSettings, bConvertToIT, aChannelMap, aAdlibChannel);
	if (nChannels == 0 || nChannels > F_MOD_MAX_CHANNELS)
	{
		FLog::Error("S3M: %i channels, max is %i", nChannels, F_MOD_MAX_CHANNELS);
		return false;
	}

	// Read default pan positions only if header pan setting is 252
	uint8 aPanSettings[32] = { };
	if (Header.m_DefaultPanSetting == 252)
	{
		F_MOD_HANDLE_IO(rStream.ReadNE(aPanSettings));
	}

	S3M_TrackerHints Hints;
	S3M_GetTrackerHints(rStream, InstrumentPointers, Hints);

	// Stereo song saved on the SB plays the samples at the SB Pro rate
	const bool bStereo = (Header.m_MasterVolume & S3M_MASTERVOLUME_STEREO) != 0;
	if (bStereo && S3M_IsSavedOnSB(Header, Hints))
		Flags |= S3M_FLAG_SBPRO_STEREO;

	// ST3 plays a note past octave 7 by reading past the octave table, ModPlug Tracker plays them normally
	const bool bModPlugOctaves = S3M_IsSavedByModPlug(Header, InstrumentPointers, PatternPointers);
	if (bModPlugOctaves)
		Flags |= S3M_FLAG_MODPLUG_OCTAVES;

	// Set initial panning
	S3M_SetInitialPanning(aChannelSettings, aPanSettings, aChannelMap, rSong.m_aInitialPanning);

	// Mono song plays every channel at the centre, including the pans of S8x
	if (!bStereo)
		rSong.m_PanningSeparation = 0;

	// Load instruments, which the conversion to IT replaces with IT instruments
	{
		rSong.AllocateInstruments<FModuleInstrument>(Header.m_nInstruments);

		for (int i = 0; i < Header.m_nInstruments; i++)
		{
			F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::BEGIN, InstrumentPointers[i] * 16));

			if (!S3M_LoadInstrument(rStream, *rSong.m_Instruments[i], rSong.m_Samples, pModuleInfo, bConvertToIT))
				return false;
		}
	}

	// Load patterns
	{
		// Pattern that is not in the file plays as 64 empty rows
		int nPatterns = Header.m_nPatterns;
		for (int i = 0; i < rSong.m_nOrders; i++)
		{
			if (rSong.m_aOrders[i] < 254)
				nPatterns = FMax(nPatterns, rSong.m_aOrders[i] + 1);
		}

		rSong.AllocatePatterns(nPatterns, Header.m_nPatterns);

		const int nOctaves = bModPlugOctaves ? 10 : 8;
		int nIgnoredNotes = 0;

		for (int i = 0; i < nPatterns; i++)
		{
			// ST3 loads a module with a pattern past the end of the file
			const bool bPastEnd = i < Header.m_nPatterns && PatternPointers[i] * 16 >= rStream.GetSize();
			if (bPastEnd)
				FLog::Warning("S3M: Pattern %i is past the end of the file", i);

			if (i < Header.m_nPatterns && PatternPointers[i] != 0 && !bPastEnd)
			{
				F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::BEGIN, PatternPointers[i] * 16));

				if (!S3M_LoadPattern(rStream, rSong.m_Patterns[i], aChannelMap, nChannels, nOctaves, nIgnoredNotes, bConvertToIT))
					return false;
			}
			else
			{
				rSong.m_Patterns[i].ConstructEmpty(64);
			}
		}

		if (nIgnoredNotes > 0)
			FLog::Warning("S3M: %i notes above B-%i are ignored", nIgnoredNotes, nOctaves - 1);
	}

	// Initialize
	rSong.m_bLoaded = true;
	rSong.m_nChannels = uint8(nChannels);
	rSong.m_InitialTempo = Header.m_InitialTempo > 0x20 ? Header.m_InitialTempo : 0x7D;
	rSong.m_InitialSpeed = FMax(Header.m_InitialSpeed, uint8(1));
	rSong.m_InitialGlobalVolume = Header.m_GlobalVolume;
	rSong.m_iRestartPosition = 0;

	// Convert S3M to IT if applicable
	if (bConvertToIT)
	{
		S3M_ConvertITParams Params;
		Params.m_GlobalVolume = Header.m_GlobalVolume;
		Params.m_InitialTempo = Header.m_InitialTempo;
		Params.m_MasterVolume = Header.m_MasterVolume;
		FMemory::Copy(Params.m_aChannelSettings, aChannelSettings);
		FMemory::Copy(Params.m_aPanSettings, aPanSettings);
		ConvertS3MToIT(static_cast<FModuleSong_IT&>(rSong), Params);
	}
	else
	{
		FMemory::Copy(rSong.m_aAdlibChannel, aAdlibChannel);
		rSong.m_AdlibGain = S3M_GetAdlibGain(Header.m_MasterVolume);
		static_cast<FModuleSong_ST3&>(rSong).m_Flags = Flags;

		for (int i = 0; i < 32; i++)
		{
			if (aChannelMap[i] != -1)
				static_cast<FModuleSong_ST3&>(rSong).m_aChannelSetting[aChannelMap[i]] = aChannelSettings[i];
		}
	}

	// Module info
	if (pModuleInfo)
	{
		pModuleInfo->m_Name = FString(Header.m_aSongName, sizeof(Header.m_aSongName));
		pModuleInfo->m_Format = "S3M (Scream Tracker 3)";
		pModuleInfo->m_Comment = "";
		pModuleInfo->m_Name.Replace('\0', ' ');
		pModuleInfo->m_Name.Trim();
		pModuleInfo->m_TrackerName = S3M_GetTrackerName(Header, aChannelSettings, aPanSettings, InstrumentPointers, PatternPointers, Hints);
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	ConvertS3MToIT
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSongLoader::ConvertS3MToIT(FModuleSong_IT& rSong, const S3M_ConvertITParams& Params)
{
	// AdLib channels, gain and flags of ST3 are dropped, as IT2 plays every channel as a sample channel
	rSong.m_InitialTempo = FMax(Params.m_InitialTempo, uint8(31));
	rSong.m_InitialGlobalVolume = uint8(Params.m_GlobalVolume * 2);
	rSong.m_PanningSeparation = 128;

	rSong.m_Flags = FModuleChannel_IT::SONG_FLAG_OLD_EFFECTS;
	if (Params.m_MasterVolume & S3M_MASTERVOLUME_STEREO)
		rSong.m_Flags |= FModuleChannel_IT::SONG_FLAG_STEREO;

	// IT2 pans a left channel to 0 and a right channel to 64 and centres the rest
	for (int i = 0; i < 32; i++)
	{
		const uint8 Setting = Params.m_aChannelSettings[i];
		uint8 Panning;
		if (Setting >= 128)
			Panning = 32 | 128;
		else if (Setting < 8)
			Panning = 0;
		else if (Setting < 16)
			Panning = 64;
		else
			Panning = 32;

		if (Params.m_aPanSettings[i] & F_BIT(5))
			Panning = uint8((((Params.m_aPanSettings[i] & 0xF) << 2) + 2) | (Panning & 128));

		rSong.m_aInitialPanning[i] = Panning;
	}

	// IT2 plays the sample with the number of the instrument, which has no data for an AdLib or empty instrument
	for (int i = 0; i < rSong.m_Instruments.GetNum(); i++)
	{
		const FModuleInstrument& Instrument = *rSong.m_Instruments[i];
		if (Instrument.GetNumSamples() == 0)
		{
			FModuleSample* pSample = new FModuleSample;
			if (Instrument.m_bAdlib)
			{
				pSample->m_Volume = FMin(Instrument.m_Adlib.m_Volume, uint8(64));
				pSample->m_FineTune = Instrument.m_Adlib.m_C4Frequency;
			}

			rSong.m_Samples.InsertAt(i, FUniquePtr<FModuleSample>(pSample));
		}

		rSong.m_Samples[i]->m_Panning = 32;

		// IT2 plays the instrument with the defaults of an IT instrument
		rSong.m_Instruments[i].Reset(new FModuleInstrument_IT(Instrument));
	}

	// IT2 keeps the channels up to the last one with data
	const int nLoadedChannels = rSong.m_nChannels;
	int nChannels = 1;
	for (const FModulePattern& Pattern : rSong.m_Patterns)
	{
		for (const FModuleNote& Note : Pattern.GetNotes())
			nChannels = FMax(nChannels, Note.m_Index % nLoadedChannels + 1);
	}

	for (FModulePattern& rPattern : rSong.m_Patterns)
	{
		FArray<FModuleNote> Notes;

		for (FModuleNote Note : rPattern.GetNotes())
		{
			Note.m_Index = uint16(Note.m_Index / nLoadedChannels * nChannels + Note.m_Index % nLoadedChannels);
			Note.m_Mask = FModuleNote::MASK_PRESENT;

			// IT2 plays the notes an octave up and the key off as a note cut
			if (Note.m_NoteNumber == F_MOD_NOTE_KEY_OFF)
			{
				Note.m_NoteNumber = F_MOD_NOTE_CUT;
				Note.m_Mask |= FModuleNote::MASK_NOTE;
			}
			else if (Note.m_NoteNumber != -1)
			{
				Note.m_NoteNumber = sint8(Note.m_NoteNumber + 12);
				Note.m_Mask |= FModuleNote::MASK_NOTE;
			}

			// IT2 has up to 99 instruments
			if (Note.m_iInstrument >= 0 && Note.m_iInstrument < 99)
				Note.m_Mask |= FModuleNote::MASK_INSTRUMENT;
			else
				Note.m_iInstrument = -1;

			if (Note.m_VolumeColumn != 0)
			{
				Note.m_VolumeColumn--;
				Note.m_Mask |= FModuleNote::MASK_VOLUME_COLUMN;
			}

			if (Note.m_Effect != 0 || Note.m_EffectParam != 0)
			{
				uint8& rParam = Note.m_EffectParam;

				// IT2 keeps D as it is because the IT2 conversion of D tests the command in place of the parameter and never runs
				switch (Note.m_Effect)
				{
					case FModuleChannel_IT::CMD_BREAK_TO_ROW:
						// IT2 reads the row as decimal and gets the tens wrong
						rParam = uint8((rParam & 0x0F) + ((rParam & 0xF0) >> 1) + ((rParam & 0xF0) >> 3));
						break;
					case FModuleChannel_IT::CMD_SET_PANNING:
						// IT2 reads XA4 as surround and doubles the other pans
						if (rParam == 0xA4)
						{
							Note.m_Effect = FModuleChannel_IT::CMD_SPECIAL;
							rParam = 0x91;
						}
						else
						{
							rParam = rParam < 128 ? uint8(rParam << 1) : 255;
						}
						break;
					case FModuleChannel_IT::CMD_SET_GLOBAL_VOLUME:
						rParam = rParam < 128 ? uint8(rParam << 1) : 255;
						break;
				}

				Note.m_Mask |= FModuleNote::MASK_EFFECT;
			}

			// IT2 skips a cell without a field
			if (Note.m_Mask != FModuleNote::MASK_PRESENT)
				Notes.PushBack(Note);
		}

		rPattern.Construct(Notes, rPattern.GetNumRows());
	}

	rSong.m_nChannels = uint8(nChannels);
}
