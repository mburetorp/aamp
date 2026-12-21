// ----------------------------------------------------------------
// File: mod_load_xm.cpp
//
// Supported extensions:
// - Up to 64 channels and odd channel counts (FT2 has 2 - 32 in steps of 2)
// - Up to 255 instruments like MilkyTracker and OpenMPT (FT2 has 128)
// - Up to 32 samples per instrument (FT2 has 16)
// - Patterns of more than 256 rows as long as a pattern has at most 65535 cells
// - Song message in a ModPlug text chunk directly after the sample data
// - Stereo samples (bit 5) play as one double-length mono sample in FT2
// - ModPlug ADPCM samples (reserved byte 0xAD) of 8-bit mono samples
//
// Non-supported extensions:
// - Ogg Vorbis sample data is not detected and plays as noise
// - More than 64 channels fails to load
// - Other ModPlug and OpenMPT chunks (MIDI, PNAM, CNAM, CHFX, FXnn) and instrument and song extensions are ignored
// - OpenMPT effects (X5x - XAx, Yxx, Zxx, \xx, #xx) are ignored and volume column slides have no memory as in FT2
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/cpu/numericlimits.h>
#include <framework/base/container/flatmap.h>
#include <framework/base/io/stream.h>
#include <framework/base/io/memorystream.h>
#include <framework/audio/mod/replayer/mod_load.h>
#include <framework/audio/mod/replayer/mod_util.h>
#include "mod_channel_ft2.h"
#include "mod_song_ft2.h"

// XM constants
constexpr int XM_MAX_NOTES				= 96;
constexpr int XM_MAX_ENVELOPE_POINTS	= 12;
constexpr int XM_MAX_INSTRUMENTS		= 255;
constexpr int XM_MAX_PATTERNS			= 256;
constexpr int XM_MAX_ORDERS				= 256;
constexpr uint8 XM_NOTE_KEY_OFF			= 96;

// XM header flags
enum
{
	XM_FLAG_LINEAR_FREQUENCY_TABLE		= F_BIT(0),
	XM_FLAG_EXTENDED_FILTER_RANGE		= F_BIT(12),	// ModPlug Tracker extension
};

// XM envelope flags
enum
{
	XM_ENVELOPE_ON						= F_BIT(0),
	XM_ENVELOPE_SUSTAIN					= F_BIT(1),
	XM_ENVELOPE_LOOP					= F_BIT(2),
};

// XM sample flags
enum
{
	XM_SAMPLE_FLAG_LOOP					= F_BIT(0),
	XM_SAMPLE_FLAG_LOOP_PINGPONG		= F_BIT(1),
	XM_SAMPLE_FLAG_16BIT				= F_BIT(4),
	XM_SAMPLE_FLAG_STEREO				= F_BIT(5),		// Non-standard
};

// XM pattern entry mask
enum
{
	XM_PATTERN_ENTRY_PACKED				= F_BIT(7),
	XM_PATTERN_ENTRY_NOTE				= F_BIT(0),
	XM_PATTERN_ENTRY_INSTRUMENT			= F_BIT(1),
	XM_PATTERN_ENTRY_VOLUME_COLUMN		= F_BIT(2),
	XM_PATTERN_ENTRY_EFFECT				= F_BIT(3),
	XM_PATTERN_ENTRY_EFFECT_PARAM		= F_BIT(4),
};

// Trackers that may have saved a module with the tracker name of FT2
enum
{
	XM_TRACKER_FT2						= F_BIT(0),
	XM_TRACKER_NOT_FT2					= F_BIT(1),
	XM_TRACKER_MODPLUG					= F_BIT(2),
	XM_TRACKER_MODPLUG_LOOP_FLAGS		= F_BIT(3),
	XM_TRACKER_PLAYERPRO				= F_BIT(4),
	XM_TRACKER_CONFIRMED				= F_BIT(5),
};

// ----------------------------------------------------------------
// Struct:		XM_Header
// Description:	N/A
// ----------------------------------------------------------------
struct XM_Header
{
	char m_aIdentifier[17];
	char m_aSongName[20];
	uint8 m_Dummy1A;
	char m_aTrackerName[20];
	uint16 m_Version;
	uint32 m_HeaderSize;
	uint16 m_nOrders;
	uint16 m_RestartPosition;
	uint16 m_nChannels;
	uint16 m_nPatterns;
	uint16 m_nInstruments;
	uint16 m_Flags;
	uint16 m_Speed;
	uint16 m_Tempo;
};

// ----------------------------------------------------------------
// Struct:		XM_Sample
// Description:	N/A
// ----------------------------------------------------------------
struct XM_Sample
{
	uint32 m_DataLength;
	int32 m_LoopStart;
	int32 m_LoopLength;
	uint8 m_Volume;
	sint8 m_FineTune;
	uint8 m_Flags;
	uint8 m_Panning;
	uint8 m_RelativeNote;
	uint8 m_Reserved;
	char m_aName[22];
};

// ----------------------------------------------------------------
// Struct:		XM_EnvelopePoint
// Description:	N/A
// ----------------------------------------------------------------
struct XM_EnvelopePoint
{
	uint16 x;
	uint16 y;
};

// ----------------------------------------------------------------
// Struct:		XM_Instrument
// Description:	N/A
// ----------------------------------------------------------------
struct XM_Instrument
{
	int32 m_HeaderSize;
	char m_aName[22];
	uint8 m_Type;
	uint16 m_nSamples;
	int32 m_SampleHeaderSize;
	uint8 m_aNoteToSample[XM_MAX_NOTES];
	XM_EnvelopePoint m_aVolumeEnvelopePoints[XM_MAX_ENVELOPE_POINTS];
	XM_EnvelopePoint m_aPanningEnvelopePoints[XM_MAX_ENVELOPE_POINTS];
	uint8 m_nVolumeEnvelopePoints;
	uint8 m_nPanningEnvelopePoints;
	uint8 m_VolumeSustainPoint;
	uint8 m_VolumeLoopStartPoint;
	uint8 m_VolumeLoopEndPoint;
	uint8 m_PanningSustainPoint;
	uint8 m_PanningLoopStartPoint;
	uint8 m_PanningLoopEndPoint;
	uint8 m_VolumeEnvelopeType;
	uint8 m_PanningEnvelopeType;
	uint8 m_VibratoType;
	uint8 m_VibratoSweep;
	uint8 m_VibratoDepth;
	uint8 m_VibratoRate;
	uint16 m_FadeOut;
	uint8 m_MIDIOn;
	uint8 m_MIDIChannel;
	int16 m_MIDIProgram;
	int16 m_MIDIBend;
	int8 m_Mute;
	uint8 m_aReserved[15];
	XM_Sample m_aSamples[32];
};

// ----------------------------------------------------------------
// Struct:		XM_TrackerHints
// Description:	N/A
// ----------------------------------------------------------------
struct XM_TrackerHints
{
	uint32 m_OpenMPTVersion = 0;
	bool m_bOpenMPTExtensions = false;
	bool m_bModPlugChunks = false;
};

// ----------------------------------------------------------------
// Function:	XM_LoadEnvelope
// Description:	N/A
// ----------------------------------------------------------------
static void XM_LoadEnvelope(FModuleInstrument::LEnvelope& rEnvelope, const XM_EnvelopePoint aPoints[XM_MAX_ENVELOPE_POINTS], int nPoints, int iSustainPoint, int iLoopStart, int iLoopEnd, uint8 Flags)
{
	for (int i = 0; i < XM_MAX_ENVELOPE_POINTS; i++)
	{
		rEnvelope.m_aPoints[i].x = aPoints[i].x;
		rEnvelope.m_aPoints[i].y = int16(aPoints[i].y);
	}

	if (nPoints > XM_MAX_ENVELOPE_POINTS)
	{
		FLog::Warning("XM: Too many envelope points, clamping");
		nPoints = XM_MAX_ENVELOPE_POINTS;
	}

	if (iLoopStart >= XM_MAX_ENVELOPE_POINTS)
	{
		FLog::Warning("XM: Invalid envelope loop start, clamping");
		iLoopStart = XM_MAX_ENVELOPE_POINTS - 1;
	}

	rEnvelope.m_nPoints = uint8(nPoints);
	rEnvelope.m_iSustainStart = uint8(iSustainPoint);
	rEnvelope.m_iSustainEnd = uint8(iSustainPoint);
	rEnvelope.m_iLoopStart = uint8(iLoopStart);
	rEnvelope.m_iLoopEnd = uint8(iLoopEnd);
	rEnvelope.m_Flags = Flags & (XM_ENVELOPE_ON | XM_ENVELOPE_SUSTAIN | XM_ENVELOPE_LOOP);
}

// ----------------------------------------------------------------
// Function:	XM_LoadPattern
// Description:	N/A
// ----------------------------------------------------------------
static bool XM_LoadPattern(FReader& rStream, FModulePattern& rPattern, int nChannels, uint16 Version, FFlatMap<int, int>& rInvalidNotes, int& rnTruncatedPatterns)
{
	// Version 0x0102 stores the pattern length in one byte
	const uint32 MinHeaderSize = Version == 0x0102 ? 8 : 9;

	uint32 PatternHeaderSize;
	uint8 PatternPackingType;
	uint16 PatternLength;
	uint16 PatternDataSize;

	F_MOD_HANDLE_IO(rStream.ReadLE(PatternHeaderSize));

	if (PatternHeaderSize < MinHeaderSize)
	{
		FLog::Error("XM: Invalid pattern header size");
		return false;
	}

	F_MOD_HANDLE_IO(rStream.ReadLE(PatternPackingType));

	if (Version == 0x0102)
	{
		// Length is stored minus one
		uint8 PatternLength8;
		F_MOD_HANDLE_IO(rStream.ReadLE(PatternLength8));
		PatternLength = uint16(PatternLength8 + 1);
	}
	else
	{
		F_MOD_HANDLE_IO(rStream.ReadLE(PatternLength));
	}

	F_MOD_HANDLE_IO(rStream.ReadLE(PatternDataSize));

	if (PatternHeaderSize > MinHeaderSize)
		F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::CURRENT, PatternHeaderSize - MinHeaderSize));

	FArray<FModuleNote> Notes;

	if (PatternDataSize > 0)
	{
		const int nNotes = PatternLength * nChannels;
		if (uint(nNotes) > uint(FNumericLimits<uint16>::GetMax())) {
			FLog::Error("XM: Too many notes (%i) in pattern", nNotes);
			return false;
		}

		FArray<uint8> PatternData;
		PatternData.SetNum(PatternDataSize);
		F_MOD_HANDLE_IO(rStream.Read(PatternData.GetPtr(), PatternDataSize) == PatternDataSize);

		int iData = 0;
		bool bTruncated = false;
		auto ReadByte = [&]() -> uint8
		{
			if (iData < PatternData.GetNum())
				return PatternData[iData++];

			bTruncated = true;
			return 0;
		};

		for (int j = 0; j < nNotes; j++)
		{
			FModuleNote Note;
			Note.m_Index = uint16(j);

			uint8 Mask = ReadByte();

			if (!(Mask & XM_PATTERN_ENTRY_PACKED))
			{
				Note.m_NoteNumber = Mask - 1;
				Mask = 0xFE;
			}
			if (Mask & XM_PATTERN_ENTRY_NOTE)
				Note.m_NoteNumber = sint8(ReadByte() - 1);
			if (Mask & XM_PATTERN_ENTRY_INSTRUMENT)
				Note.m_iInstrument = int16(ReadByte() - 1);
			if (Mask & XM_PATTERN_ENTRY_VOLUME_COLUMN)
				Note.m_VolumeColumn = ReadByte();
			if (Mask & XM_PATTERN_ENTRY_EFFECT)
				Note.m_Effect = ReadByte();
			if (Mask & XM_PATTERN_ENTRY_EFFECT_PARAM)
				Note.m_EffectParam = ReadByte();

			// Kill invalid note numbers
			if (Note.m_NoteNumber < -1 || Note.m_NoteNumber > 96)
			{
				++rInvalidNotes[uint8(Note.m_NoteNumber)];
				Note.m_NoteNumber = -1;
			}

			// Key Off
			if (Note.m_NoteNumber == XM_NOTE_KEY_OFF)
				Note.m_NoteNumber = F_MOD_NOTE_KEY_OFF;

			// Only add non-empty nodes
			if (!Note.IsEmpty())
				Notes.PushBack(Note);
		}

		if (bTruncated)
			rnTruncatedPatterns++;
	}

	if (Notes.IsEmpty())
		rPattern.ConstructEmpty(64);
	else
		rPattern.Construct(Notes, PatternLength);

	return true;
}

// ----------------------------------------------------------------
// Function:	XM_LoadInstrument
// Description:	Loads the instrument and sample headers
// ----------------------------------------------------------------
static bool XM_LoadInstrument(FReader& rStream, XM_Instrument& rXMInstrument, FModuleInstrument_FT2& rInstrument, FArray<FUniquePtr<FModuleSample>>& rSamples, FModuleInfo* pInfo)
{
	FMemory::Zero(rXMInstrument);

	// Read header size
	F_MOD_HANDLE_IO(rStream.ReadLE(rXMInstrument.m_HeaderSize));

	// Not sure what this means but at least one module had this
	if (rXMInstrument.m_HeaderSize == 0)
	{
		F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::CURRENT, -4));
		return true;
	}

	// Check for corrupt headers
	if (rXMInstrument.m_HeaderSize > 263)
	{
		FLog::Error("XM: Instrument header size %i is larger than 263 (corrupt file?)", rXMInstrument.m_HeaderSize);
		return false;
	}

	// Read header
	// Use a temporary memory stream to read the header because the header size is serialized and does not necessarily match the struct
	FMemoryWriter HeaderWriter;
	const int HeaderReadSize = rXMInstrument.m_HeaderSize - 4;
	if (HeaderReadSize > 0)
		F_MOD_HANDLE_IO(rStream.ReadTo(HeaderWriter, HeaderReadSize) == HeaderReadSize);

	FMemoryReader HeaderReader(HeaderWriter);
	HeaderReader.ReadNE(rXMInstrument.m_aName);
	HeaderReader.ReadLE(rXMInstrument.m_Type);
	HeaderReader.ReadLE(rXMInstrument.m_nSamples);
	HeaderReader.ReadLE(rXMInstrument.m_SampleHeaderSize);
	HeaderReader.ReadLE(rXMInstrument.m_aNoteToSample);

	for (int i = 0; i < XM_MAX_ENVELOPE_POINTS; i++)
	{
		HeaderReader.ReadLE(rXMInstrument.m_aVolumeEnvelopePoints[i].x);
		HeaderReader.ReadLE(rXMInstrument.m_aVolumeEnvelopePoints[i].y);
	}

	for (int i = 0; i < XM_MAX_ENVELOPE_POINTS; i++)
	{
		HeaderReader.ReadLE(rXMInstrument.m_aPanningEnvelopePoints[i].x);
		HeaderReader.ReadLE(rXMInstrument.m_aPanningEnvelopePoints[i].y);
	}

	HeaderReader.ReadLE(rXMInstrument.m_nVolumeEnvelopePoints);
	HeaderReader.ReadLE(rXMInstrument.m_nPanningEnvelopePoints);
	HeaderReader.ReadLE(rXMInstrument.m_VolumeSustainPoint);
	HeaderReader.ReadLE(rXMInstrument.m_VolumeLoopStartPoint);
	HeaderReader.ReadLE(rXMInstrument.m_VolumeLoopEndPoint);
	HeaderReader.ReadLE(rXMInstrument.m_PanningSustainPoint);
	HeaderReader.ReadLE(rXMInstrument.m_PanningLoopStartPoint);
	HeaderReader.ReadLE(rXMInstrument.m_PanningLoopEndPoint);
	HeaderReader.ReadLE(rXMInstrument.m_VolumeEnvelopeType);
	HeaderReader.ReadLE(rXMInstrument.m_PanningEnvelopeType);
	HeaderReader.ReadLE(rXMInstrument.m_VibratoType);
	HeaderReader.ReadLE(rXMInstrument.m_VibratoSweep);
	HeaderReader.ReadLE(rXMInstrument.m_VibratoDepth);
	HeaderReader.ReadLE(rXMInstrument.m_VibratoRate);
	HeaderReader.ReadLE(rXMInstrument.m_FadeOut);
	HeaderReader.ReadLE(rXMInstrument.m_MIDIOn);
	HeaderReader.ReadLE(rXMInstrument.m_MIDIChannel);
	HeaderReader.ReadLE(rXMInstrument.m_MIDIProgram);
	HeaderReader.ReadLE(rXMInstrument.m_MIDIBend);
	HeaderReader.ReadLE(rXMInstrument.m_Mute);
	HeaderReader.ReadNE(rXMInstrument.m_aReserved);

	for (int i = 0; i < 32; i++)
	{
		XM_Sample& rXMSample = rXMInstrument.m_aSamples[i];
		HeaderReader.ReadLE(rXMSample.m_DataLength);
		HeaderReader.ReadLE(rXMSample.m_LoopStart);
		HeaderReader.ReadLE(rXMSample.m_LoopLength);
		HeaderReader.ReadLE(rXMSample.m_Volume);
		HeaderReader.ReadLE(rXMSample.m_FineTune);
		HeaderReader.ReadLE(rXMSample.m_Flags);
		HeaderReader.ReadLE(rXMSample.m_Panning);
		HeaderReader.ReadLE(rXMSample.m_RelativeNote);
		HeaderReader.ReadLE(rXMSample.m_Reserved);
		HeaderReader.ReadNE(rXMSample.m_aName);
	}

	// 32 samples is the max
	if (rXMInstrument.m_nSamples > 32)
	{
		FLog::Error("XM: Instrument have more than 32 samples (corrupt file?)");
		return false;
	}

	// Add instrument info
	if (pInfo)
	{
		FString Name(rXMInstrument.m_aName, sizeof(rXMInstrument.m_aName));
		Name.TrimTrailing();
		pInfo->m_InstrumentNames.PushBack(Name);
	}

	// Read samples
	if (rXMInstrument.m_nSamples > 0)
	{
		// Copy some data from XM instrument to internal instrument
		for (int i = 0; i < XM_MAX_NOTES; i++)
			rInstrument.m_aKeyboard[i].m_iSample = rXMInstrument.m_aNoteToSample[i];

		rInstrument.m_Vibrato.m_Type = rXMInstrument.m_VibratoType;
		rInstrument.m_Vibrato.m_Sweep = rXMInstrument.m_VibratoSweep;
		rInstrument.m_Vibrato.m_Depth = rXMInstrument.m_VibratoDepth;
		rInstrument.m_Vibrato.m_Rate = rXMInstrument.m_VibratoRate;
		rInstrument.m_FadeOut = rXMInstrument.m_FadeOut;
		rInstrument.m_bValid = true;

		// Check for invalid vibrato type
		if (rInstrument.m_Vibrato.m_Type > 3)
		{
			FLog::Warning("XM: Invalid instrument vibrato type");
			rInstrument.m_Vibrato.m_Type = 0;
		}

		XM_LoadEnvelope(rInstrument.m_VolumeEnvelope, rXMInstrument.m_aVolumeEnvelopePoints, rXMInstrument.m_nVolumeEnvelopePoints, rXMInstrument.m_VolumeSustainPoint, rXMInstrument.m_VolumeLoopStartPoint, rXMInstrument.m_VolumeLoopEndPoint, rXMInstrument.m_VolumeEnvelopeType);
		XM_LoadEnvelope(rInstrument.m_PanningEnvelope, rXMInstrument.m_aPanningEnvelopePoints, rXMInstrument.m_nPanningEnvelopePoints, rXMInstrument.m_PanningSustainPoint, rXMInstrument.m_PanningLoopStartPoint, rXMInstrument.m_PanningLoopEndPoint, rXMInstrument.m_PanningEnvelopeType);

		// Allocate samples
		rInstrument.AllocateSamples(rSamples, rXMInstrument.m_nSamples);

		for (int j = 0; j < rXMInstrument.m_nSamples; j++)
		{
			XM_Sample& rXMSample = rXMInstrument.m_aSamples[j];

			// Read sample
			F_MOD_HANDLE_IO(rStream.ReadNE(rXMSample));

			FModuleSample& rSample = rInstrument.GetSample(j);

			if (rXMSample.m_DataLength > 0)
			{
				rSample.m_bValid = true;
				rSample.m_Volume = rXMSample.m_Volume;
				rSample.m_Panning = rXMSample.m_Panning;
				rSample.m_LoopStart = rXMSample.m_LoopStart;
				rSample.m_LoopEnd = rXMSample.m_LoopStart + rXMSample.m_LoopLength;
				rSample.m_FineTune = rXMSample.m_FineTune;
				rSample.m_RelativeNote = rXMSample.m_RelativeNote;

				if (rXMSample.m_Flags & XM_SAMPLE_FLAG_LOOP_PINGPONG)
					rSample.m_LoopMode = FModuleWaveform::LLoopMode::BIDIRECTIONAL;
				else if (rXMSample.m_Flags & XM_SAMPLE_FLAG_LOOP)
					rSample.m_LoopMode = FModuleWaveform::LLoopMode::FORWARD;
				else
					rSample.m_LoopMode = FModuleWaveform::LLoopMode::NONE;
			}
			else
				rSample.m_bValid = false;
		}
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	XM_LoadSampleData
// Description:	Loads the sample data of an instrument
// ----------------------------------------------------------------
static void XM_LoadSampleData(FReader& rStream, const XM_Instrument& XMInstrument, FModuleInstrument& rInstrument, bool& rbTruncated)
{
	FArray<int8> SampleData;

	for (int j = 0; j < XMInstrument.m_nSamples; j++)
	{
		const XM_Sample& XMSample = XMInstrument.m_aSamples[j];

		if (XMSample.m_DataLength > 0)
		{
			FModuleSample& rSample = rInstrument.GetSample(j);

			// Non-standard XM: ModPlug ADPCM data of an 8-bit mono sample
			if (XMSample.m_Reserved == 0xAD && !(XMSample.m_Flags & (XM_SAMPLE_FLAG_16BIT | XM_SAMPLE_FLAG_STEREO)))
			{
				rSample.m_nSamples = XMSample.m_DataLength;

				FArray<uint8> Data;
				Data.SetNum(FModuleUtil::GetAdpcmSize(rSample.m_nSamples));
				const int nRead = int(rStream.Read(Data.GetPtr(), Data.GetNum()));
				if (nRead < Data.GetNum())
					rbTruncated = true;

				SampleData.SetNum(rSample.m_nSamples);
				SampleData.SetMemoryZero();
				FModuleUtil::DecodeAdpcm(Data.GetPtr(), nRead, SampleData.GetPtr(), rSample.m_nSamples);

				rSample.m_Waveform.Allocate(SampleData.GetPtr(), uint(rSample.m_nSamples));
				continue;
			}

			const bool b16Bit = (XMSample.m_Flags & XM_SAMPLE_FLAG_16BIT) != 0;
			const bool bStereo = (XMSample.m_Flags & XM_SAMPLE_FLAG_STEREO) != 0;
			const int nChannels = bStereo ? 2 : 1;
			const int Shift = (b16Bit ? 1 : 0) + (bStereo ? 1 : 0);
			rSample.m_nSamples = XMSample.m_DataLength >> Shift;
			rSample.m_LoopStart >>= Shift;
			rSample.m_LoopEnd >>= Shift;

			SampleData.SetNum(XMSample.m_DataLength);
			SampleData.SetMemoryZero();

			// Use silence where FT2 reads undefined data from truncated samples
			if (rStream.Read(SampleData.GetPtr(), XMSample.m_DataLength) != XMSample.m_DataLength)
				rbTruncated = true;

			if (b16Bit)
			{
				int16* pSampleData16 = (int16*)SampleData.GetPtr();

				for (int c = 0; c < nChannels; c++)
				{
					int16 PCM = 0;
					for (int s = 0; s < rSample.m_nSamples; s++)
					{
						int16& rData = pSampleData16[c * rSample.m_nSamples + s];
						FCpu::ByteSwapLEtoCPU(rData);
						PCM += rData;
						rData = PCM;
					}
				}

				// Allocate waveform
				if (bStereo)
					rSample.m_Waveform.AllocateStereo(pSampleData16, pSampleData16 + rSample.m_nSamples, rSample.m_nSamples);
				else
					rSample.m_Waveform.Allocate(pSampleData16, rSample.m_nSamples);
			}
			else
			{
				int8* pSampleData8 = SampleData.GetPtr();

				for (int c = 0; c < nChannels; c++)
				{
					int8 PCM = 0;
					for (int s = 0; s < rSample.m_nSamples; s++)
					{
						int8& rData = pSampleData8[c * rSample.m_nSamples + s];
						PCM += rData;
						rData = PCM;
					}
				}

				// Allocate waveform
				if (bStereo)
					rSample.m_Waveform.AllocateStereo(pSampleData8, pSampleData8 + rSample.m_nSamples, rSample.m_nSamples);
				else
					rSample.m_Waveform.Allocate(pSampleData8, rSample.m_nSamples);
			}
		}
	}
}

// ----------------------------------------------------------------
// Function:	XM_ReadChunks
// Description:	Read the song message and tracker hints after sample data
// ----------------------------------------------------------------
static void XM_ReadChunks(FReader& rStream, const int nInstruments, FString& rComment, XM_TrackerHints& rHints)
{
	const auto IsText = [](const uint32 Id)
	{
		for (int i = 0; i < 4; i++)
		{
			if (!FStringTools::IsPrint(char(Id >> (i * 8))))
				return false;
		}

		return true;
	};

	uint32 Id;
	uint32 Size;
	if (!rStream.ReadBE(Id))
		return;

	// ModPlug Tracker writes the song message directly after the sample data
	if (Id == F_FOURCC('t','e','x','t'))
	{
		if (!rStream.ReadLE(Size))
			return;

		const int nLength = int(FMin(fint(Size), rStream.GetSize() - rStream.GetPosition()));
		rComment.SetLength(nLength);
		rStream.Read(rComment.GetPtr(), nLength);
		rHints.m_bModPlugChunks = true;

		if (!rStream.ReadBE(Id))
			return;
	}

	// MIDI configuration, pattern names, channel names and plugins FX00 - FX99 and F100 - F255
	while (IsText(Id) && Id != F_FOURCC('X','T','P','M') && Id != F_FOURCC('S','T','P','M'))
	{
		if (!rStream.ReadLE(Size) || rStream.GetPosition() + fint(Size) > rStream.GetSize())
			return;

		const char a = char(Id >> 24);
		const char b = char(Id >> 16);
		const bool bPlugin = a == 'F' && (b == 'X' || FStringTools::IsNumeric(b)) && FStringTools::IsNumeric(char(Id >> 8)) && FStringTools::IsNumeric(char(Id));
		if (Id == F_FOURCC('M','I','D','I') || Id == F_FOURCC('P','N','A','M') || Id == F_FOURCC('C','N','A','M') || Id == F_FOURCC('C','H','F','X') || bPlugin)
			rHints.m_bModPlugChunks = true;

		if (!rStream.Seek(FSeekOrigin::CURRENT, Size) || !rStream.ReadBE(Id))
			return;
	}

	// OpenMPT instrument extensions store each field code and size followed by one value per instrument
	uint16 FieldSize;
	if (Id == F_FOURCC('X','T','P','M'))
	{
		rHints.m_bOpenMPTExtensions = true;
		while (rStream.ReadBE(Id) && IsText(Id) && Id != F_FOURCC('S','T','P','M'))
		{
			if (!rStream.ReadLE(FieldSize) || !rStream.Seek(FSeekOrigin::CURRENT, fint(FieldSize) * nInstruments))
				return;
		}
	}

	// OpenMPT writes the last saved version as LSWV in little-endian order (VWSL)
	if (Id == F_FOURCC('S','T','P','M'))
	{
		rHints.m_bOpenMPTExtensions = true;
		while (rStream.ReadBE(Id) && IsText(Id) && rStream.ReadLE(FieldSize))
		{
			if (Id == F_FOURCC('V','W','S','L') && FieldSize <= 4)
			{
				uint8 aVersion[4] = { };
				if (rStream.Read(aVersion, FieldSize) == FieldSize)
					rHints.m_OpenMPTVersion = aVersion[0] | aVersion[1] << 8 | aVersion[2] << 16 | uint32(aVersion[3]) << 24;

				return;
			}

			if (!rStream.Seek(FSeekOrigin::CURRENT, FieldSize))
				return;
		}
	}
}

// ----------------------------------------------------------------
// Function:	XM_GetTrackerName
// Description:	Identifies the tracker that saved the module
// ----------------------------------------------------------------
static FString XM_GetTrackerName(const XM_Header& Header, const FArray<XM_Instrument>& Instruments, const XM_TrackerHints& Hints)
{
	// OpenMPT writes extensions from 1.17 and up to 1.17.02.45 it can leave out the version
	if (Hints.m_bOpenMPTExtensions)
		return FModuleUtil::GetOpenMPTName(FMax(Hints.m_OpenMPTVersion, 0x01170000u));

	const char* pTrackerName = Header.m_aTrackerName;
	const int nTrackerName = int(sizeof(Header.m_aTrackerName));
	const bool bFT2 = FMemory::Compare(pTrackerName, "FastTracker v2.00   ", nTrackerName) == 0 && Header.m_HeaderSize == 276;
	const bool bModPlug_1_0 = FMemory::Compare(pTrackerName, "FastTracker v 2.00  ", nTrackerName) == 0;

	// ModPlug 1.0 uses 245-byte instrument headers through alpha 5 and 263 bytes from beta 3
	if (bModPlug_1_0)
	{
		const int HeaderSize = Instruments.GetNum() > 0 ? int(Instruments[0].m_HeaderSize) : 0;
		if (HeaderSize == 245)
			return "ModPlug Tracker 1.0 alpha";
		if (HeaderSize == 263)
			return "ModPlug Tracker 1.0 beta";

		return "Unknown";
	}

	if (!bFT2)
	{
		if (FMemory::Compare(pTrackerName, "MadTracker 2.0\0", 15) == 0)
		{
			// Registered version writes the registration after the name
			if (pTrackerName[15] != '\0' || pTrackerName[16] != '\0' || pTrackerName[17] != '\0' || pTrackerName[18] != '\0')
				return "MadTracker 2 (registered)";

			return "MadTracker 2";
		}

		// Digitrakker writes the format it converted from
		if (FMemory::Compare(pTrackerName, "*Converted ", 11) == 0 && FMemory::Compare(pTrackerName + 14, "-File*", 6) == 0)
			return "Digitrakker";

		int nLength = 0;
		while (nLength < nTrackerName && pTrackerName[nLength] != '\0')
			nLength++;

		FString Name(pTrackerName, nLength);
		Name.Trim();
		if (Name.IsEmpty())
			return "Unknown";

		return Name;
	}

	// FT2 pads song names with spaces, ModPlug with zeros and PlayerPRO with spaces after a zero
	const char* pSongName = Header.m_aSongName;
	const int nSongName = int(sizeof(Header.m_aSongName));
	int iZero = 0;
	while (iZero < nSongName && pSongName[iZero] != '\0')
		iZero++;

	bool bSpacesAfterZero = true;
	for (int i = iZero + 1; i < nSongName; i++)
	{
		if (pSongName[i] != ' ')
			bSpacesAfterZero = false;
	}

	// PlayerPRO writes no restart position
	uint32 Trackers;
	if (Header.m_Version < 0x0104)
		Trackers = XM_TRACKER_FT2 | XM_TRACKER_CONFIRMED;
	else if (iZero == nSongName)
		Trackers = XM_TRACKER_FT2 | XM_TRACKER_MODPLUG | (Header.m_RestartPosition == 0 ? XM_TRACKER_PLAYERPRO : 0);
	else if (Header.m_RestartPosition != 0 || !bSpacesAfterZero)
		Trackers = XM_TRACKER_NOT_FT2 | XM_TRACKER_MODPLUG;
	else if (iZero == nSongName - 1)
		Trackers = XM_TRACKER_NOT_FT2 | XM_TRACKER_MODPLUG | XM_TRACKER_PLAYERPRO;
	else
		Trackers = XM_TRACKER_PLAYERPRO | XM_TRACKER_CONFIRMED;

	if ((Header.m_Flags & XM_FLAG_EXTENDED_FILTER_RANGE) && (Trackers & XM_TRACKER_MODPLUG))
		Trackers = XM_TRACKER_NOT_FT2 | XM_TRACKER_MODPLUG | XM_TRACKER_CONFIRMED;

	int FirstType = -1;
	int FirstSampleReserved = -1;
	int64 LastSampleHeaderSize = -1;
	uint8 SampleReserved = 0;
	bool bSamples = false;
	bool bFT2SampleNames = true;

	for (const XM_Instrument& Instrument : Instruments)
	{
		// Empty instrument headers use 263 bytes with sample header size 0 in ModPlug and 33 bytes in FT2 and PlayerPRO
		// FT2 can also write an unused instrument slot as a 29 byte header
		if (Instrument.m_nSamples == 0)
		{
			if (Instrument.m_HeaderSize == 263 && Instrument.m_SampleHeaderSize == 0 && (Trackers & XM_TRACKER_MODPLUG))
				Trackers |= XM_TRACKER_CONFIRMED;
			else if ((Trackers & (XM_TRACKER_FT2 | XM_TRACKER_NOT_FT2)) && Instrument.m_HeaderSize != 33 && Instrument.m_HeaderSize != 29)
				Trackers = 0;
			else if (Instrument.m_HeaderSize == 29)
				Trackers &= ~XM_TRACKER_MODPLUG;

			// Before the first sampled instrument FT2 reuses one undefined sample header size and PlayerPRO varies it
			const uint32 SampleHeaderSize = uint32(Instrument.m_SampleHeaderSize);
			if (Instrument.m_HeaderSize != 33)
			{
				Trackers &= ~XM_TRACKER_PLAYERPRO;
			}
			else if (SampleHeaderSize > sizeof(XM_Sample) && (Trackers & XM_TRACKER_PLAYERPRO))
			{
				if (bSamples || (LastSampleHeaderSize != -1 && SampleHeaderSize != LastSampleHeaderSize))
					Trackers = XM_TRACKER_PLAYERPRO | XM_TRACKER_CONFIRMED;

				LastSampleHeaderSize = SampleHeaderSize;
			}
		}

		// FT2 repeats one undefined type for used instrument slots and writes 0 for unused slots
		if (Instrument.m_Type != 0)
		{
			if (FirstType == -1)
				FirstType = Instrument.m_Type;
			else if (Instrument.m_Type != FirstType && (Trackers & XM_TRACKER_FT2))
				Trackers = (Trackers & ~XM_TRACKER_FT2) | XM_TRACKER_NOT_FT2;
		}

		if (Instrument.m_nSamples == 0)
			continue;

		bSamples = true;

		// FT2 writes 263 byte headers for instruments with samples from version 0x0104
		if (Instrument.m_HeaderSize != 263 && Header.m_Version >= 0x0104 && (Trackers & XM_TRACKER_FT2))
			Trackers = (Trackers & ~XM_TRACKER_FT2) | XM_TRACKER_NOT_FT2;

		// ModPlug Tracker and PlayerPRO write no MIDI settings and PlayerPRO writes 263 byte headers of type 0
		if (Instrument.m_MIDIOn != 0 || Instrument.m_MIDIChannel != 0 || Instrument.m_MIDIProgram != 0 || Instrument.m_Mute != 0)
			Trackers &= ~(XM_TRACKER_MODPLUG | XM_TRACKER_PLAYERPRO);
		if (Instrument.m_HeaderSize != 263 || Instrument.m_Type != 0)
			Trackers &= ~XM_TRACKER_PLAYERPRO;

		// PlayerPRO writes 255 as the loop points of an envelope without a loop
		if ((Trackers & (XM_TRACKER_PLAYERPRO | XM_TRACKER_CONFIRMED)) == XM_TRACKER_PLAYERPRO)
		{
			const bool bVolume = !(Instrument.m_VolumeEnvelopeType & XM_ENVELOPE_LOOP) && Instrument.m_VolumeLoopStartPoint == 255 && Instrument.m_VolumeLoopEndPoint == 255;
			const bool bPanning = !(Instrument.m_PanningEnvelopeType & XM_ENVELOPE_LOOP) && Instrument.m_PanningLoopStartPoint == 255 && Instrument.m_PanningLoopEndPoint == 255;
			if (bVolume || bPanning)
				Trackers = (Trackers & ~XM_TRACKER_MODPLUG) | XM_TRACKER_CONFIRMED;
		}

		for (int i = 0; i < Instrument.m_nSamples; i++)
		{
			const XM_Sample& Sample = Instrument.m_aSamples[i];
			SampleReserved |= Sample.m_Reserved;

			// ModPlug Tracker writes 0 in the reserved byte or 0xAD for ADPCM data
			if (Sample.m_Reserved != 0 && Sample.m_Reserved != 0xAD)
				Trackers &= ~XM_TRACKER_MODPLUG;

			// PlayerPRO repeats the reserved byte across samples with center pan and finetune steps of 16 or 127
			if (FirstSampleReserved == -1)
				FirstSampleReserved = Sample.m_Reserved;
			else if (Sample.m_Reserved != FirstSampleReserved)
				Trackers &= ~XM_TRACKER_PLAYERPRO;

			if (Sample.m_Panning != 128 || ((uint8(Sample.m_FineTune) & 0x0F) != 0 && Sample.m_FineTune != 127))
				Trackers &= ~XM_TRACKER_PLAYERPRO;

			// FT2 writes the length of the sample name in the reserved byte and pads the name with spaces
			if (Sample.m_Reserved > int(sizeof(Sample.m_aName)))
				bFT2SampleNames = false;

			for (int j = Sample.m_Reserved; j < int(sizeof(Sample.m_aName)) && bFT2SampleNames; j++)
			{
				if (Sample.m_aName[j] != ' ')
					bFT2SampleNames = false;
			}

			if ((Sample.m_Flags & (XM_SAMPLE_FLAG_LOOP | XM_SAMPLE_FLAG_LOOP_PINGPONG)) == (XM_SAMPLE_FLAG_LOOP | XM_SAMPLE_FLAG_LOOP_PINGPONG) && (Trackers & XM_TRACKER_MODPLUG))
				Trackers |= XM_TRACKER_MODPLUG_LOOP_FLAGS;
		}
	}

	// Sample names can exclude FT2 only while ModPlug or PlayerPRO remains possible
	if (!bFT2SampleNames && (Trackers & (XM_TRACKER_FT2 | XM_TRACKER_NOT_FT2)) && (Trackers & (XM_TRACKER_MODPLUG | XM_TRACKER_PLAYERPRO)) && !(Trackers & XM_TRACKER_CONFIRMED))
		Trackers = (Trackers & ~XM_TRACKER_FT2) | XM_TRACKER_NOT_FT2 | XM_TRACKER_CONFIRMED;

	if (SampleReserved == 0 && iZero < nSongName && (Trackers & XM_TRACKER_MODPLUG))
		Trackers |= XM_TRACKER_CONFIRMED;

	// Only ModPlug Tracker writes chunks after the sample data
	if (Hints.m_bModPlugChunks)
		Trackers = (Trackers & ~XM_TRACKER_PLAYERPRO) | XM_TRACKER_CONFIRMED;

	if (Trackers & XM_TRACKER_CONFIRMED)
	{
		if (Trackers & XM_TRACKER_MODPLUG_LOOP_FLAGS)
			return "ModPlug Tracker 1.0 - 1.11";
		if ((Trackers & XM_TRACKER_MODPLUG) && (Trackers & XM_TRACKER_PLAYERPRO))
			return "ModPlug Tracker 1.0 - 1.16 / PlayerPRO";
		if (Trackers & XM_TRACKER_MODPLUG)
			return "ModPlug Tracker 1.0 - 1.16";
		if (Trackers & XM_TRACKER_PLAYERPRO)
			return "PlayerPRO";
	}

	// FT2 did not update the version number after 2.00
	if (Trackers & XM_TRACKER_FT2)
		return "FastTracker v2.0X";

	return "Unknown";
}

// ----------------------------------------------------------------
// Function:	LoadXM
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSongLoader::LoadXM(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences&, FModuleInfo* pModuleInfo)
{
	// Read header
	XM_Header Header;
	F_MOD_HANDLE_IO(
		rStream.ReadNE(Header.m_aIdentifier) &&
		rStream.ReadNE(Header.m_aSongName) &&
		rStream.ReadLE(Header.m_Dummy1A) &&
		rStream.ReadNE(Header.m_aTrackerName) &&
		rStream.ReadLE(Header.m_Version) &&
		rStream.ReadLE(Header.m_HeaderSize) &&
		rStream.ReadLE(Header.m_nOrders) &&
		rStream.ReadLE(Header.m_RestartPosition) &&
		rStream.ReadLE(Header.m_nChannels) &&
		rStream.ReadLE(Header.m_nPatterns) &&
		rStream.ReadLE(Header.m_nInstruments) &&
		rStream.ReadLE(Header.m_Flags) &&
		rStream.ReadLE(Header.m_Speed) &&
		rStream.ReadLE(Header.m_Tempo)
	);

	// Check identifier
	if (FStringTools::Compare(Header.m_aIdentifier, "Extended Module: ", sizeof(Header.m_aIdentifier)))
	{
		FLog::Error("XM: Not an XM file");
		return false;
	}

	// Check 0x1A
	if (Header.m_Dummy1A != 0x1A)
	{
		FLog::Error("XM: 0x1A is 0x%X", Header.m_Dummy1A);
		return false;
	}

	// Check version
	if (Header.m_Version < 0x0102 || Header.m_Version > 0x0104)
	{
		FLog::Error("XM: Unsupported version (0x%X)", Header.m_Version);
		return false;
	}

	// Check limits
	if (Header.m_nChannels == 0 || Header.m_nChannels > F_MOD_MAX_CHANNELS)
	{
		FLog::Error("XM: %i channels, max is %i", Header.m_nChannels, F_MOD_MAX_CHANNELS);
		return false;
	}
	if (Header.m_nOrders > XM_MAX_ORDERS)
	{
		FLog::Error("XM: %i orders, max is %i", Header.m_nOrders, XM_MAX_ORDERS);
		return false;
	}
	if (Header.m_nPatterns > XM_MAX_PATTERNS)
	{
		FLog::Error("XM: %i patterns, max is %i", Header.m_nPatterns, XM_MAX_PATTERNS);
		return false;
	}
	if (Header.m_nInstruments > XM_MAX_INSTRUMENTS)
	{
		FLog::Error("XM: %i instruments, max is %i", Header.m_nInstruments, XM_MAX_INSTRUMENTS);
		return false;
	}

	FModuleSong_FT2& rSong = Create<FModuleSong_FT2>(rResult);

	// Read pattern orders
	uint8 aOrders[XM_MAX_ORDERS];
	F_MOD_HANDLE_IO(rStream.ReadArrayNE(aOrders, XM_MAX_ORDERS));
	for (int i = 0; i < XM_MAX_ORDERS; i++)
		rSong.m_aOrders[i] = aOrders[i];

	// Count used patterns
	int nUsedPatterns = 0;
	for (int i = 0; i < Header.m_nOrders; i++)
	{
		if (rSong.m_aOrders[i] + 1 > nUsedPatterns)
			nUsedPatterns = rSong.m_aOrders[i] + 1;
	}

	F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::BEGIN, 60 + Header.m_HeaderSize));

	// Allocate instruments
	FArray<XM_Instrument> XMInstruments;
	XMInstruments.SetNum(Header.m_nInstruments);
	rSong.AllocateInstruments<FModuleInstrument_FT2>(Header.m_nInstruments);

	// Versions before 0x0104 store instrument and sample headers before the patterns and sample data after
	const bool bOldLayout = Header.m_Version < 0x0104;

	// Load instrument headers of the old layout
	if (bOldLayout)
	{
		for (int i = 0; i < Header.m_nInstruments; i++)
		{
			if (!XM_LoadInstrument(rStream, XMInstruments[i], GetInstrument<FModuleInstrument_FT2>(rSong, i), rSong.m_Samples, pModuleInfo))
				return false;
		}
	}

	// Load patterns
	{
		rSong.AllocatePatterns(FMax(int(Header.m_nPatterns), nUsedPatterns), Header.m_nPatterns);

		FFlatMap<int, int> InvalidNotes;
		int nTruncatedPatterns = 0;
		for (int i = 0; i < Header.m_nPatterns; i++)
		{
			if (!XM_LoadPattern(rStream, rSong.m_Patterns[i], Header.m_nChannels, Header.m_Version, InvalidNotes, nTruncatedPatterns))
				return false;
		}

		if (nTruncatedPatterns > 0)
			FLog::Warning("XM: Pattern data is truncated (%i patterns)", nTruncatedPatterns);

		for (auto It = InvalidNotes.GetIterator(); It.IsValid(); ++It)
			FLog::Warning("XM: Invalid note number %i (%i times)", It.GetKey(), *It);

		for (int i = Header.m_nPatterns; i < nUsedPatterns; i++)
			rSong.m_Patterns[i].ConstructEmpty(64); // Empty pattern with default length
	}

	// Load instruments
	bool bSampleDataTruncated = false;
	for (int i = 0; i < Header.m_nInstruments; i++)
	{
		if (!bOldLayout && !XM_LoadInstrument(rStream, XMInstruments[i], GetInstrument<FModuleInstrument_FT2>(rSong, i), rSong.m_Samples, pModuleInfo))
			return false;

		XM_LoadSampleData(rStream, XMInstruments[i], *rSong.m_Instruments[i], bSampleDataTruncated);
	}

	if (bSampleDataTruncated)
		FLog::Warning("XM: Sample data is truncated");

	// Non-standard XM: Read the comment and the chunks that tell the tracker
	XM_TrackerHints Hints;
	if (pModuleInfo != nullptr)
		XM_ReadChunks(rStream, Header.m_nInstruments, pModuleInfo->m_Comment, Hints);

	// Set initial panning
	for (int i = 0; i < F_MOD_MAX_CHANNELS; i++)
		rSong.m_aInitialPanning[i] = 128;

	// Initialize
	rSong.m_Flags = (Header.m_Flags & XM_FLAG_LINEAR_FREQUENCY_TABLE) ? FModuleChannel_FT2::FLAG_LINEAR_FREQUENCY_TABLE : 0;
	rSong.m_bLoaded = true;
	rSong.m_nOrders = Header.m_nOrders;
	rSong.m_nChannels = (uint8)Header.m_nChannels;
	rSong.m_InitialTempo = (uint8)Header.m_Tempo;
	rSong.m_InitialSpeed = (uint8)Header.m_Speed;
	rSong.m_InitialGlobalVolume = 64;
	rSong.m_iRestartPosition = Header.m_RestartPosition;

	if (rSong.m_iRestartPosition > rSong.m_nOrders || rSong.m_iRestartPosition >= 256)
		rSong.m_iRestartPosition = 0;

	// Module info
	if (pModuleInfo)
	{
		pModuleInfo->m_Name = FString(Header.m_aSongName, sizeof(Header.m_aSongName));
		pModuleInfo->m_Format = "XM (Fasttracker II)";
		pModuleInfo->m_TrackerName = XM_GetTrackerName(Header, XMInstruments, Hints);

		pModuleInfo->m_Name.Replace('\0', ' ');
		pModuleInfo->m_Name.Trim();
		pModuleInfo->m_Comment.Replace('\0', ' ');
		pModuleInfo->m_Comment.Replace('\r', '\n');
		pModuleInfo->m_Comment.TrimTrailing();
		pModuleInfo->m_TrackerName.Trim();
	}

	return true;
}
