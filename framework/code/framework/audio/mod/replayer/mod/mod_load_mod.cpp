// ----------------------------------------------------------------
// File: mod_load_mod.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/container/flatmap.h>
#include <framework/base/io/stream.h>
#include <framework/audio/mod/replayer/xm/mod_channel_ft2.h>
#include <framework/audio/mod/replayer/xm/mod_song_ft2.h>
#include <framework/audio/mod/replayer/mod/mod_channel_pt.h>
#include <framework/audio/mod/replayer/mod/mod_song_pt.h>
#include <framework/audio/mod/replayer/mod_load.h>
#include <framework/audio/mod/replayer/mod_util.h>

constexpr int MOD_MAX_ORDERS		= 256;
constexpr int MOD_SYNC_CUE_LIMIT	= 0x30;		// 8xx are sync cues when every value is below this

// FT2 maps MOD periods to XM notes across 8 octaves at finetune 0
constexpr int16 FT2_PERIOD_TABLE[96] = {
	6848, 6464, 6096, 5760, 5424, 5120, 4832, 4560, 4304, 4064, 3840, 3624,
	3424, 3232, 3048, 2880, 2712, 2560, 2416, 2280, 2152, 2032, 1920, 1812,
	1712, 1616, 1524, 1440, 1356, 1280, 1208, 1140, 1076, 1016,  960,  906,
	 856,  808,  762,  720,  678,  640,  604,  570,  538,  508,  480,  453,
	 428,  404,  381,  360,  339,  320,  302,  285,  269,  254,  240,  226,
	 214,  202,  190,  180,  170,  160,  151,  143,  135,  127,  120,  113,
	 107,  101,   95,   90,   85,   80,   75,   71,   67,   63,   60,   56,
	  53,   50,   47,   45,   42,   40,   37,   35,   33,   31,   30,   28
};

constexpr const char* MOD_TRACKER_NAMES[] = {
	"The Ultimate Soundtracker",
	"SoundTracker",
	"NoiseTracker",
	"His Master's NoiseTracker",
	"StarTrekker",
	"StarTrekker",
	"Protracker",
	"Soundtracker 2.6",
	"IceTracker",
	"ChipTracker",
	"Octalyser",
	"Digital Tracker",
	"FastTracker",
	"TakeTracker",
	"Unknown"
};

F_ASSERT_STATIC(F_ARRAY_LENGTH(MOD_TRACKER_NAMES) == int(FModuleSong_PT::LTracker::COUNT));

// ----------------------------------------------------------------
// Struct:		MOD_Sample
// Description:	N/A
// ----------------------------------------------------------------
struct MOD_Sample
{
	char m_aName[22];
	uint16 m_Length;
	uint8 m_FineTune;
	uint8 m_Volume;
	uint16 m_LoopStart;
	uint16 m_LoopLength;
};

// ----------------------------------------------------------------
// Function:	MOD_ReadSampleHeader
// Description:	N/A
// ----------------------------------------------------------------
static bool MOD_ReadSampleHeader(FReader& rStream, MOD_Sample& rSample)
{
	return rStream.ReadNE(rSample.m_aName) &&
		rStream.ReadBE(rSample.m_Length) &&
		rStream.ReadBE(rSample.m_FineTune) &&
		rStream.ReadBE(rSample.m_Volume) &&
		rStream.ReadBE(rSample.m_LoopStart) &&
		rStream.ReadBE(rSample.m_LoopLength);
}

// ----------------------------------------------------------------
// Function:	MOD_Identify
// Description:	N/A
// ----------------------------------------------------------------
static bool MOD_Identify(const char aSignature[4], int& rnSamples, int& rnChannels, FModuleSong_PT::LTracker& rTracker)
{
	using LTracker = FModuleSong_PT::LTracker;

	/*
	"M.K."  Protracker v1.x 4 channel
	"M!K!"  Protracker v2.x (if >64 patterns) 4 channel
	"PATT"  Protracker v3.6 4 channel
	"N.T."	NoiseTracker 1.0 4 channel
	"M&K!"  His Master's NoiseTracker 4 channel
	"FEST"  His Master's NoiseTracker 4 channel
	"FLT4"  StarTrekker 4 channel
	"EXO4"  StarTrekker 4 channel
	"FLT8"  StarTrekker 8 channel
	"EXO8"  StarTrekker 8 channel
	"xCHN"  Fasttracker 1-9 channel
	"xxCH"  Fasttracker 10-32 channel
	"xxCN"  Taketracker 10-32 channel
	"TDZx"  Taketracker 1-3 channel
	"CD61"  Atari Octalyser 6 channel
	"CD81"  Atari Octalyser 8 channel
	"OKTA"  Atari Oktalyzer 8 channel
	"OCTA"  Atari Octalyser 8 channel
	"FA0x"  Atari Digital Tracker 4-8 channel
	"    "  The Ultimate Soundtracker 15 instrument 4 channel
	*/

	rnSamples = 31;
	rnChannels = 4;

	if (!FStringTools::Compare(aSignature, "M.K.", 4) ||
		!FStringTools::Compare(aSignature, "M!K!", 4) ||
		!FStringTools::Compare(aSignature, "PATT", 4))
	{
		rTracker = LTracker::PROTRACKER;
	}
	else if (!FStringTools::Compare(aSignature, "N.T.", 4))
	{
		rTracker = LTracker::NOISETRACKER;
	}
	else if (!FStringTools::Compare(aSignature, "M&K!", 4) || !FStringTools::Compare(aSignature, "FEST", 4))
	{
		rTracker = LTracker::HIS_MASTERS_NOISETRACKER;
	}
	else if (!FStringTools::Compare(aSignature, "FLT4", 4) || !FStringTools::Compare(aSignature, "EXO4", 4))
	{
		rTracker = LTracker::STARTREKKER;
	}
	else if (aSignature[0] >= '1' && aSignature[0] <= '9' && !FStringTools::Compare(aSignature + 1, "CHN", 3))
	{
		// 1CHN - 9CHN
		rnChannels = aSignature[0] - '0';
		rTracker = LTracker::FASTTRACKER;
	}
	else if (!FStringTools::Compare(aSignature, "TDZ", 3) && aSignature[3] >= '1' && aSignature[3] <= '3')
	{
		// TDZ1 - TDZ3
		rnChannels = aSignature[3] - '0';
		rTracker = LTracker::TAKETRACKER;
	}
	else if (!FStringTools::Compare(aSignature, "CD61", 4))
	{
		rnChannels = 6;
		rTracker = LTracker::OCTALYSER;
	}
	else if (!FStringTools::Compare(aSignature, "CD81", 4) ||
		!FStringTools::Compare(aSignature, "OKTA", 4) ||
		!FStringTools::Compare(aSignature, "OCTA", 4))
	{
		rnChannels = 8;
		rTracker = LTracker::OCTALYSER;
	}
	else if (!FStringTools::Compare(aSignature, "FA0", 3) && aSignature[3] >= '4' && aSignature[3] <= '8')
	{
		// FA04 - FA08
		rnChannels = aSignature[3] - '0';
		rTracker = LTracker::DIGITAL_TRACKER;
	}
	else if (!FStringTools::Compare(aSignature, "FLT8", 4) || !FStringTools::Compare(aSignature, "EXO8", 4))
	{
		rnChannels = 8;
		rTracker = LTracker::STARTREKKER_8;
	}
	else if (!FStringTools::Compare(aSignature + 2, "CH", 2) || !FStringTools::Compare(aSignature + 2, "CN", 2))
	{
		// 10CH - 32CH and 10CN - 32CN
		const int nSignChannels = FString(aSignature, 2).ParseInt32();

		if (nSignChannels < 10 || nSignChannels > 32)
		{
			FLog::Error("MOD: Could not identify module");
			return false;
		}

		rnChannels = nSignChannels;
		rTracker = aSignature[3] == 'H' ? LTracker::FASTTRACKER : LTracker::TAKETRACKER;
	}
	else
	{
		// 15 instruments
		rnSamples = 15;
		rTracker = LTracker::SOUNDTRACKER;
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	MOD_IdentifyTracks
// Description:	Identifies the modules that store tracks instead of patterns
// ----------------------------------------------------------------
static bool MOD_IdentifyTracks(FReader& rStream, char aSignature[4], FModuleSong_PT::LTracker& rTracker)
{
	if (rStream.Seek(FSeekOrigin::BEGIN, 952) && rStream.ReadArrayNE(aSignature, 4) && !FStringTools::Compare(aSignature, "KRIS", 4))
	{
		rTracker = FModuleSong_PT::LTracker::CHIPTRACKER;
		return true;
	}

	if (rStream.Seek(FSeekOrigin::BEGIN, 1464) && rStream.ReadArrayNE(aSignature, 4))
	{
		if (!FStringTools::Compare(aSignature, "MTN\0", 4))
		{
			rTracker = FModuleSong_PT::LTracker::SOUNDTRACKER_26;
			return true;
		}

		if (!FStringTools::Compare(aSignature, "IT10", 4))
		{
			rTracker = FModuleSong_PT::LTracker::ICETRACKER;
			return true;
		}
	}

	return false;
}

// ----------------------------------------------------------------
// Function:	MOD_IsPollyTracker
// Description:	Identifies unsupported Polly Tracker modules
// ----------------------------------------------------------------
static bool MOD_IsPollyTracker(FReader& rStream)
{
	uint8 First;
	uint8 aLast[2];

	return rStream.Seek(FSeekOrigin::BEGIN, 0) && rStream.ReadNE(First) && First == 0xAE &&
		rStream.Seek(FSeekOrigin::BEGIN, rStream.GetSize() - 2) && rStream.ReadNE(aLast) && aLast[0] == 0xAE && aLast[1] == 0x00;
}

// ----------------------------------------------------------------
// Function:	MOD_IsPattern
// Description:	N/A
// ----------------------------------------------------------------
static bool MOD_IsPattern(FReader& rStream, fint Offset, int nChannels)
{
	if (!rStream.Seek(FSeekOrigin::BEGIN, Offset))
		return false;

	for (int i = 0; i < 64 * nChannels; i++)
	{
		uint8 aData[4];
		if (!rStream.ReadNE(aData))
			return false;

		// Pattern cells use instrument numbers up to 31
		if ((aData[0] & 0xE0) != 0)
			return false;
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	MOD_CountPatterns
// Description:	Counts the stored patterns from the orders and the file size
// ----------------------------------------------------------------
static bool MOD_CountPatterns(FReader& rStream, int nSamples, int nChannels, FModuleSong_PT::LTracker SavedBy, int& rnPatterns)
{
	// 8 channel StarTrekker order counts 4 channel patterns and an 8 channel pattern is two of them
	const int OrderDivisor = SavedBy == FModuleSong_PT::LTracker::STARTREKKER_8 ? 2 : 1;

	if (!rStream.Seek(FSeekOrigin::BEGIN, 20))
		return false;

	int SampleSize = 0;
	for (int i = 0; i < nSamples; i++)
	{
		MOD_Sample Sample;
		if (!MOD_ReadSampleHeader(rStream, Sample))
			return false;

		SampleSize += Sample.m_Length * 2;
	}

	uint8 nOrders;
	uint8 aOrders[128];
	if (!rStream.Seek(FSeekOrigin::BEGIN, 20 + 30 * nSamples) || !rStream.ReadNE(nOrders) || !rStream.Seek(FSeekOrigin::CURRENT, 1) || !rStream.ReadNE(aOrders))
		return false;

	int nPatterns = 0;
	int nSongPatterns = 0;
	for (int i = 0; i < 128; i++)
	{
		const int iPattern = aOrders[i] / OrderDivisor;
		nPatterns = FMax(nPatterns, iPattern + 1);
		if (i < nOrders)
			nSongPatterns = FMax(nSongPatterns, iPattern + 1);
	}

	// Ignore unused orders if all song patterns fit and the next block contains no pattern
	int PatternStart = 20 + 30 * nSamples + 130;
	if (nSamples != 15)
		PatternStart += 4;
	if (SavedBy == FModuleSong_PT::LTracker::DIGITAL_TRACKER)
		PatternStart += 4;

	const int PatternSize = 64 * 4 * nChannels;
	const fint PatternDataSize = rStream.GetSize() - PatternStart - SampleSize;
	if (PatternDataSize > 0 && PatternDataSize % PatternSize == 0)
	{
		const fint nFilePatterns = PatternDataSize / PatternSize;
		if (nFilePatterns < nPatterns && nFilePatterns >= nSongPatterns && !MOD_IsPattern(rStream, PatternStart + nFilePatterns * PatternSize, nChannels))
			nPatterns = int(nFilePatterns);
	}

	rnPatterns = nPatterns;

	return true;
}

// ----------------------------------------------------------------
// Function:	MOD_IsUltimateSoundTracker
// Description:	Identify Ultimate Soundtracker modules by sample sizes and effects
// ----------------------------------------------------------------
static bool MOD_IsUltimateSoundTracker(FReader& rStream, int nPatterns)
{
	if (!rStream.Seek(FSeekOrigin::BEGIN, 20))
		return false;

	// Samples are at most 9999 bytes
	for (int i = 0; i < 15; i++)
	{
		MOD_Sample Sample;
		if (!MOD_ReadSampleHeader(rStream, Sample))
			return false;

		if (Sample.m_Length > 0x1387 || Sample.m_LoopStart > 9999 || Sample.m_LoopLength > 0x1387)
			return false;
	}

	if (!rStream.Seek(FSeekOrigin::BEGIN, 600))
		return false;

	// Only arpeggio (1xy) and pitchbend (2x0 or 20y) exist
	for (int i = 0; i < nPatterns * 64 * 4; i++)
	{
		uint8 aData[4];
		if (!rStream.ReadNE(aData))
			return false;

		const int Effect = aData[2] & 0xF;
		const int EffectParam = aData[3];
		if (Effect == 0 && EffectParam != 0)
			return false;
		if (Effect == 1 && EffectParam == 0)
			return false;
		if (Effect == 2 && (EffectParam & 0xF0) != 0 && (EffectParam & 0x0F) != 0)
			return false;
		if (Effect > 2)
			return false;
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	MOD_IsDxxVolumeSlide
// Description:	Distinguish Dxx volume slides from pattern breaks
// ----------------------------------------------------------------
static bool MOD_IsDxxVolumeSlide(FReader& rStream, int nPatterns)
{
	uint8 nOrders;
	uint8 aOrders[128];

	if (!rStream.Seek(FSeekOrigin::BEGIN, 470) || !rStream.ReadNE(nOrders) || !rStream.Seek(FSeekOrigin::CURRENT, 1) || !rStream.ReadNE(aOrders))
		return false;

	bool aPlayed[256] = {};
	for (int i = 0; i < nOrders && i < 128; i++)
		aPlayed[aOrders[i]] = true;

	// Count notes and Dxx commands a break would skip after the first Dxx row
	int nNotes = 0;
	int nSkippedNotes = 0;
	int nBreaks = 0;
	int nSkippedBreaks = 0;
	for (int i = 0; i < nPatterns; i++)
	{
		bool bSkipped = false;
		for (int iRow = 0; iRow < 64; iRow++)
		{
			bool bBreak = false;
			for (int iChannel = 0; iChannel < 4; iChannel++)
			{
				uint8 aData[4];
				if (!rStream.ReadNE(aData))
					return false;

				if (!aPlayed[i])
					continue;

				if ((aData[0] & 0xF) != 0 || aData[1] != 0)
				{
					nNotes++;
					nSkippedNotes += bSkipped;
				}

				if ((aData[2] & 0xF) == 0xD)
				{
					nBreaks++;
					nSkippedBreaks += bSkipped;
					bBreak = true;
				}
			}

			bSkipped = bSkipped || bBreak;
		}
	}

	if (nBreaks == 0)
		return false;

	// Treat Dxx as a slide if a break would skip a fifth of the notes or most Dxx commands
	return nSkippedNotes * 5 >= nNotes || nSkippedBreaks * 10 >= nBreaks * 7;
}

// ----------------------------------------------------------------
// Function:	MOD_HasNonPTPeriods
// Description:	Detect periods outside the Protracker and NoiseTracker range
// ----------------------------------------------------------------
static bool MOD_HasNonPTPeriods(FReader& rStream, int nPatterns)
{
	const int MinPeriod = FModuleUtil::MOD_PERIOD_TABLE[7][FModuleChannel_PT::NOTE_PT_MAX];
	const int MaxPeriod = FModuleUtil::MOD_PERIOD_TABLE[8][FModuleChannel_PT::NOTE_PT_MIN];

	if (!rStream.Seek(FSeekOrigin::BEGIN, 1084))
		return false;

	for (int i = 0; i < nPatterns * 64 * 4; i++)
	{
		uint8 aData[4];
		if (!rStream.ReadNE(aData))
			return false;

		// Period 0xFFF is skipped like OpenMPT does
		const int Period = ((aData[0] & 0xF) << 8) + aData[1];
		if (Period != 0 && Period != 0xFFF && (Period < MinPeriod || Period > MaxPeriod))
			return true;
	}

	return false;
}

// ----------------------------------------------------------------
// Function:	MOD_GetPanningFlags
// Description:	Returns panning flags controlling 8xx
// ----------------------------------------------------------------
static uint32 MOD_GetPanningFlags(FReader& rStream, FModuleSong_PT::LTracker SavedBy, int nSamples, int nChannels, int nPatterns)
{
	// Digital Tracker has 4 extra bytes before the patterns
	const int HeaderSize = SavedBy == FModuleSong_PT::LTracker::DIGITAL_TRACKER ? 1088 : 1084;

	if (!rStream.Seek(FSeekOrigin::BEGIN, nSamples == 15 ? 600 : HeaderSize))
		return 0;

	int MaxPanning = -1;
	bool bLeft = false;
	bool bExtended = false;
	uint32 Flags = 0;

	for (int i = 0; i < nPatterns * 64 * nChannels; i++)
	{
		uint8 aData[4];
		if (!rStream.ReadNE(aData))
			break;

		if ((aData[2] & 0xF) == FModuleChannel_PT::EFFECT_SET_PANNING)
		{
			const int Param = aData[3];

			MaxPanning = FMax(MaxPanning, Param);
			bLeft = bLeft || Param < 0x80;

			// Values only slightly above 80 still count as non-extended
			bExtended = bExtended || (Param > 0x8F && Param != FModuleChannel_PT::PANNING_SURROUND);
		}
	}

	// Small 8xx values are sync cues and not panning
	const bool bUnknownBehavior = SavedBy == FModuleSong_PT::LTracker::DIGITAL_TRACKER || SavedBy == FModuleSong_PT::LTracker::UNKNOWN;
	if (bUnknownBehavior || (MaxPanning >= MOD_SYNC_CUE_LIMIT && SavedBy != FModuleSong_PT::LTracker::OCTALYSER))
		Flags |= FModuleChannel_PT::FLAG_ENABLE_PANNING;
	if (!bLeft || bExtended)
		Flags |= FModuleChannel_PT::FLAG_FULL_PANNING;

	return Flags;
}

// ----------------------------------------------------------------
// Function:	MOD_IsLoopLength0Saved
// Description:	N/A
// ----------------------------------------------------------------
static bool MOD_IsLoopLength0Saved(FReader& rStream, int nSamples)
{
	if (!rStream.Seek(FSeekOrigin::BEGIN, 20))
		return false;

	bool bLoopLength0 = false;
	for (int i = 0; i < nSamples; i++)
	{
		MOD_Sample Sample;
		if (!MOD_ReadSampleHeader(rStream, Sample))
			return false;

		if (Sample.m_Length > 0 && Sample.m_LoopLength == 1)
			return false;

		bLoopLength0 = bLoopLength0 || (Sample.m_Length > 0 && Sample.m_LoopLength == 0);
	}

	return bLoopLength0;
}

// ----------------------------------------------------------------
// Function:	MOD_IsAmigaSampleData
// Description:	Returns true if an Amiga tracker likely saved this module
// ----------------------------------------------------------------
static bool MOD_IsAmigaSampleData(FReader& rStream, int nPatterns)
{
	// NoiseTracker saves 120 as the restart byte
	uint8 Restart;
	if (!rStream.Seek(FSeekOrigin::BEGIN, 951) || !rStream.ReadNE(Restart))
		return false;

	if (Restart == 120)
		return true;

	// Amiga trackers clear the first word of a sample without a loop
	bool bCleared = false;
	fint Position = 1084 + fint(nPatterns) * 64 * 4 * 4;
	for (int i = 0; i < 31; i++)
	{
		MOD_Sample Sample;
		if (!rStream.Seek(FSeekOrigin::BEGIN, 20 + 30 * i) || !MOD_ReadSampleHeader(rStream, Sample))
			return false;

		if (Sample.m_Length > 2 && Sample.m_LoopLength == 0)
		{
			uint16 FirstWord;
			if (!rStream.Seek(FSeekOrigin::BEGIN, Position) || !rStream.ReadBE(FirstWord) || FirstWord != 0)
				return false;

			bCleared = true;
		}

		Position += Sample.m_Length * 2;
	}

	return bCleared;
}

// ----------------------------------------------------------------
// Function:	MOD_GetMinLoopLength
// Description:	Returns the minimum loop length in words
// ----------------------------------------------------------------
static int MOD_GetMinLoopLength(FModuleSong_PT::LTracker SavedBy, int nChannels, int LoopStart, int Length)
{
	using LTracker = FModuleSong_PT::LTracker;

	// 1 word loop at word 1 is likely a one shot from another tracker
	const bool bOneShot = LoopStart == 1 && Length > 2;
	const int PaulaMinLoopLength = LoopStart > 0 && LoopStart < Length && !bOneShot ? 1 : 2;

	switch (SavedBy)
	{
		case LTracker::PROTRACKER:
		case LTracker::NOISETRACKER:
		case LTracker::HIS_MASTERS_NOISETRACKER:
		case LTracker::SOUNDTRACKER_26:
		case LTracker::ICETRACKER:
		case LTracker::STARTREKKER:
			return PaulaMinLoopLength;
		// Soundtracker would play only the short loop
		case LTracker::ULTIMATE_SOUNDTRACKER:
		case LTracker::SOUNDTRACKER:
			return 3;
		default:
			break;
	}

	return LoopStart > 0 || nChannels > 4 ? 2 : 3;
}

// ----------------------------------------------------------------
// Function:	MOD_GetLoopStart
// Description:	Returns the loop start in samples and corrects for
//				loop start stored as bytes rather than words
// ----------------------------------------------------------------
static int MOD_GetLoopStart(const MOD_Sample& Sample, bool bLoopStartInBytes)
{
	const int Length = Sample.m_Length * 2;
	const int LoopStart = Sample.m_LoopStart * 2;
	const int LoopLength = Sample.m_LoopLength * 2;

	// Loop only fits in the sample if the loop start is in bytes
	const bool bStoredAsBytes = LoopLength > 2 && LoopStart + LoopLength > Length && LoopStart / 2 + LoopLength <= Length;

	return bLoopStartInBytes || bStoredAsBytes ? LoopStart / 2 : LoopStart;
}

// ----------------------------------------------------------------
// Function:	MOD_LoadSample
// Description:	N/A
// ----------------------------------------------------------------
static bool MOD_LoadSample(FReader& rStream, FModuleInstrument& rInstrument, FArray<FUniquePtr<FModuleSample>>& rSamples, const FModuleSong_PT::LTracker SavedBy, const int nChannels, FModuleInfo* pInfo)
{
	using LTracker = FModuleSong_PT::LTracker;

	// Soundtracker has no finetune and stores the loop start in bytes
	const bool bSoundTracker = SavedBy == LTracker::ULTIMATE_SOUNDTRACKER || SavedBy == LTracker::SOUNDTRACKER;

	// ChipTracker stores the loop start in bytes too
	const bool bLoopStartInBytes = bSoundTracker || SavedBy == LTracker::CHIPTRACKER;

	// Read sample
	MOD_Sample MODSample;
	F_MOD_HANDLE_IO(MOD_ReadSampleHeader(rStream, MODSample));

	// ChipTracker marks a synth sound with a name that starts with 0 and an empty sample with 1
	if (SavedBy == LTracker::CHIPTRACKER && MODSample.m_aName[0] == 0)
	{
		FLog::Error("MOD: ChipTracker synth sounds are not supported");
		return false;
	}

	// His Masters NoiseTracker stores synth waves in a pattern and prefixes synth names with Mupp
	if (SavedBy == LTracker::HIS_MASTERS_NOISETRACKER && !FStringTools::Compare(MODSample.m_aName, "Mupp", 4))
	{
		FLog::Error("MOD: His Master's NoiseTracker synth sounds are not supported");
		return false;
	}

	// Add instrument info
	if (pInfo != nullptr)
	{
		FString Name(MODSample.m_aName, sizeof(MODSample.m_aName));
		Name.TrimTrailing();
		if (SavedBy == LTracker::CHIPTRACKER && MODSample.m_aName[0] == 1)
			Name.Clear();
		pInfo->m_InstrumentNames.PushBack(Name);
	}

	// Allocate sample
	rInstrument.AllocateSamples(rSamples, 1);

	// Initialize sample
	FModuleSample& rSample	= rInstrument.GetSample(0);
	rSample.m_bValid		= true;
	rSample.m_FineTune		= bSoundTracker ? 0 : MODSample.m_FineTune & 0xF;
	rSample.m_Volume		= MODSample.m_Volume;
	rSample.m_Panning		= 128;
	rSample.m_LoopStart		= MOD_GetLoopStart(MODSample, bLoopStartInBytes);
	rSample.m_LoopEnd		= rSample.m_LoopStart + MODSample.m_LoopLength * 2;
	rSample.m_nSamples		= MODSample.m_Length * 2;
	rSample.m_RelativeNote	= 0;

	// His Masters NoiseTracker adds signed finetune / 256 of the period (about -2 per PT finetune step)
	if (SavedBy == LTracker::HIS_MASTERS_NOISETRACKER)
		rSample.m_FineTune = (-MODSample.m_FineTune & 0x1F) / 2;

	if (rSample.m_nSamples == 0)
		rSample.m_bValid = false;

	if (rSample.m_LoopEnd > rSample.m_nSamples)
		rSample.m_LoopEnd = rSample.m_nSamples;

	if (MODSample.m_LoopLength >= MOD_GetMinLoopLength(SavedBy, nChannels, MODSample.m_LoopStart, MODSample.m_Length))
		rSample.m_LoopMode = FModuleWaveform::LLoopMode::FORWARD;
	else
		rSample.m_LoopMode = FModuleWaveform::LLoopMode::NONE;

	// 8 channel StarTrekker plays no loop that starts at 0
	if (SavedBy == LTracker::STARTREKKER_8 && rSample.m_LoopStart == 0)
		rSample.m_LoopMode = FModuleWaveform::LLoopMode::NONE;

	return true;
}

// ----------------------------------------------------------------
// Function:	MOD_ConvertEffect
// Description:	Convert effects to the Protracker equivalent
// ----------------------------------------------------------------
static void MOD_ConvertEffect(FModuleNote& rNote, const FModuleTracker TrackerEmulation, const FModuleSong_PT::LTracker SavedBy, const bool bDxxVolumeSlide)
{
	using LTracker = FModuleSong_PT::LTracker;

	if (SavedBy == LTracker::ULTIMATE_SOUNDTRACKER)
	{
		// 1xy is arpeggio
		if (rNote.m_Effect == 1)
		{
			rNote.m_Effect = 0;
		}
		// 2xy slides the pitch down by x or up by y when x is 0
		else if (rNote.m_Effect == 2)
		{
			if (rNote.GetEffectParamX() != 0)
				rNote.m_EffectParam = rNote.GetEffectParamX();
			else
				rNote.m_Effect = 1;
		}
	}
	else if (SavedBy == LTracker::SOUNDTRACKER)
	{
		// Exx sets an auto volume slide or the filter, never a Protracker extended effect
		if (rNote.m_Effect == 0xE)
		{
			rNote.m_Effect = 0;
			rNote.m_EffectParam = 0;
		}
		// Fxx sets the speed to the low nibble
		else if (rNote.m_Effect == 0xF)
		{
			rNote.m_EffectParam &= 0x0F;
		}
		// Dxx slides the volume as Axy does in Soundtracker II and III
		else if (rNote.m_Effect == 0xD && bDxxVolumeSlide)
		{
			rNote.m_Effect = 0xA;
		}
		// Dxx breaks to the first row of the next pattern in D.O.C SoundTracker
		else if (rNote.m_Effect == 0xD)
		{
			rNote.m_EffectParam = 0;
		}
	}
	else if (SavedBy == LTracker::NOISETRACKER || SavedBy == LTracker::HIS_MASTERS_NOISETRACKER)
	{
		// Dxx breaks to the first row of the next pattern
		if (rNote.m_Effect == 0xD)
		{
			rNote.m_EffectParam = 0;
		}
		// Fxx sets the speed and never the tempo
		else if (rNote.m_Effect == 0xF && rNote.m_EffectParam > 0x1F)
		{
			rNote.m_EffectParam = 0x1F;
		}
	}
	else if (SavedBy == LTracker::SOUNDTRACKER_26 || SavedBy == LTracker::ICETRACKER)
	{
		// Dxx breaks to the first row of the next pattern
		if (rNote.m_Effect == 0xD)
		{
			rNote.m_EffectParam = 0;
		}
		// Exy sets only the filter
		else if (rNote.m_Effect == 0xE)
		{
			rNote.m_EffectParam &= 0x01;
		}
		// Use y as the speed for Fxy or x if y is zero, ignoring F00
		else if (rNote.m_Effect == 0xF)
		{
			if (rNote.m_EffectParam == 0)
				rNote.m_Effect = 0;
			else if (rNote.GetEffectParamY() != 0)
				rNote.m_EffectParam = rNote.GetEffectParamY();
			else
				rNote.m_EffectParam = rNote.GetEffectParamX();
		}
	}
	else if (TrackerEmulation == FModuleTracker::FASTTRACKER_2)
	{
		// Drop slides without a speed
		const int Param = rNote.m_EffectParam;
		if (rNote.m_Effect == 0x5 && Param == 0)
		{
			rNote.m_Effect = 0x3;
		}
		else if (rNote.m_Effect == 0x6 && Param == 0)
		{
			rNote.m_Effect = 0x4;
		}
		else if ((rNote.m_Effect == 0x1 || rNote.m_Effect == 0x2 || rNote.m_Effect == 0xA) && Param == 0)
		{
			rNote.m_Effect = 0;
		}
		else if (rNote.m_Effect == 0xE && (Param == 0x10 || Param == 0x20 || Param == 0xA0 || Param == 0xB0))
		{
			rNote.m_Effect = 0;
			rNote.m_EffectParam = 0;
		}
	}
}

// ----------------------------------------------------------------
// Function:	MOD_ConvertNote
// Description:	Converts a 4 byte pattern cell to a note
// ----------------------------------------------------------------
static FModuleNote MOD_ConvertNote(const uint8 aData[4], uint16 Index, const FModuleTracker TrackerEmulation, FModuleSong_PT::LTracker SavedBy, bool bDxxVolumeSlide, FFlatMap<int, int>& rUnmatchedPeriods)
{
	FModuleNote Note;

	// FT2 ignores the top 3 bits of the instrument
	const int InstrumentMask = TrackerEmulation == FModuleTracker::FASTTRACKER_2 ? 0x10 : 0xF0;
	const int Period = ((aData[0] & 0xF) << 8) + aData[1];
	Note.m_iInstrument = (aData[0] & InstrumentMask) + (aData[2] >> 4) - 1;
	Note.m_Effect = aData[2] & 0xF;
	Note.m_EffectParam = aData[3];
	Note.m_VolumeColumn = 0; // Volume column not used in mod
	Note.m_Index = Index;

	MOD_ConvertEffect(Note, TrackerEmulation, SavedBy, bDxxVolumeSlide);

	// Convert Amiga periods to notes
	if (TrackerEmulation == FModuleTracker::PROTRACKER)
	{
		// Protracker
		if (Period > 0)
		{
			int8 NoteNumber = -1;

			// PT plays a period between two notes as the higher note
			if (SavedBy == FModuleSong_PT::LTracker::PROTRACKER)
			{
				for (int8 k = 0; NoteNumber == -1 && k <= FModuleChannel_PT::NOTE_PT_MAX; k++)
				{
					if (Period >= FModuleUtil::MOD_PERIOD_TABLE[0][k])
						NoteNumber = k;
				}
			}

			// Find nearest note
			for (int8 k = 0; NoteNumber == -1 && k < FModuleUtil::MOD_PERIOD_NOTES; k++)
			{
				if (Period >= FModuleUtil::MOD_PERIOD_TABLE[3][k] && Period < FModuleUtil::MOD_PERIOD_TABLE[15 - 4][k])
				{
					NoteNumber = k;
					break;
				}
			}

			if (NoteNumber == -1)
				++rUnmatchedPeriods[Period];

			Note.m_NoteNumber = NoteNumber;
		}
		else
			Note.m_NoteNumber = -1;
	}
	else
	{
		// FT2 selects the first note at or above the pitch and drops pitches above the highest note
		Note.m_NoteNumber = -1;
		if (Period > 0)
		{
			for (int8 k = 0; k < 96; k++)
			{
				if (Period >= FT2_PERIOD_TABLE[k])
				{
					Note.m_NoteNumber = k;
					break;
				}
			}

			if (Note.m_NoteNumber == -1)
				++rUnmatchedPeriods[Period];
		}
	}

	return Note;
}

// ----------------------------------------------------------------
// Function:	MOD_ConvertChipTrackerNote
// Description:	Convert a 4-byte ChipTracker cell
// ----------------------------------------------------------------
static bool MOD_ConvertChipTrackerNote(const uint8 aData[4], uint16 Index, int Transpose, FModuleNote& rNote)
{
	// Note byte is twice the note index or 0xA8 for no note
	const bool bNote = aData[0] != 0xA8;
	if ((bNote && (aData[0] < 0x18 || aData[0] > 0x9E || (aData[0] & 1) != 0)) || aData[1] > 31 || (aData[2] & 0xF0) != 0)
	{
		FLog::Error("MOD: Invalid ChipTracker track data");
		return false;
	}

	// Calculate note number where 0x48 is C-1
	const int NoteNumber = (aData[0] - 0x48) / 2 + Transpose + FModuleChannel_PT::NOTE_PT_MIN;

	// Notes after B-3 play period 0
	const int MaxNoteNumber = FModuleChannel_PT::NOTE_PT_MAX + 3;
	rNote.m_NoteNumber = bNote ? int8(FClamp(NoteNumber, 0, MaxNoteNumber)) : int8(-1);
	rNote.m_iInstrument = aData[1] - 1;
	rNote.m_Effect = aData[2];
	rNote.m_EffectParam = aData[3];
	rNote.m_VolumeColumn = 0;
	rNote.m_Index = Index;

	// ChipTracker has no effects 5 to 9
	if (rNote.m_Effect >= 0x5 && rNote.m_Effect <= 0x9)
	{
		rNote.m_Effect = 0;
		rNote.m_EffectParam = 0;
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	MOD_LoadPattern
// Description:	N/A
// ----------------------------------------------------------------
static bool MOD_LoadPattern(FReader& rStream, FModulePattern& rPattern, int NumChannels, const FModuleTracker TrackerEmulation, const FModuleSong_PT::LTracker SavedBy, const bool bDxxVolumeSlide, FFlatMap<int, int>& rUnmatchedPeriods)
{
	const int PatternLength = 64;
	const uint16 nNotes = uint16(PatternLength * NumChannels);

	uint8 aData[4];
	FArray<FModuleNote> Notes;

	for (uint16 i = 0; i < nNotes; i++)
	{
		F_MOD_HANDLE_IO(rStream.ReadNE(aData));

		const FModuleNote Note = MOD_ConvertNote(aData, i, TrackerEmulation, SavedBy, bDxxVolumeSlide, rUnmatchedPeriods);

		// Only add non-empty nodes
		if (!Note.IsEmpty())
			Notes.PushBack(Note);
	}

	rPattern.Construct(Notes, PatternLength);

	return true;
}

// ----------------------------------------------------------------
// Function:	MOD_LoadStarTrekkerPattern
// Description:	Load 8 StarTrekker channels from consecutive 4-channel patterns
// ----------------------------------------------------------------
static bool MOD_LoadStarTrekkerPattern(FReader& rStream, FModulePattern& rPattern, const FModuleTracker TrackerEmulation, FModuleSong_PT::LTracker SavedBy, bool bDxxVolumeSlide, FFlatMap<int, int>& rUnmatchedPeriods)
{
	const int PatternLength = 64;

	uint8 aaaData[2][PatternLength * 4][4];
	F_MOD_HANDLE_IO(rStream.ReadNE(aaaData));

	FArray<FModuleNote> Notes;

	for (uint16 i = 0; i < PatternLength * 8; i++)
	{
		const int iRow = i / 8;
		const int iChannel = i % 8;
		const FModuleNote Note = MOD_ConvertNote(aaaData[iChannel / 4][iRow * 4 + iChannel % 4], i, TrackerEmulation, SavedBy, bDxxVolumeSlide, rUnmatchedPeriods);

		// Only add non-empty nodes
		if (!Note.IsEmpty())
			Notes.PushBack(Note);
	}

	rPattern.Construct(Notes, PatternLength);

	return true;
}

// ----------------------------------------------------------------
// Function:	MOD_LoadPatterns
// Description:	N/A
// ----------------------------------------------------------------
static bool MOD_LoadPatterns(FReader& rStream, FArray<FModulePattern>& rPatterns, int nChannels, const FModuleTracker TrackerEmulation, const FModuleSong_PT::LTracker SavedBy, const bool bDxxVolumeSlide)
{
	const bool bStarTrekker8 = SavedBy == FModuleSong_PT::LTracker::STARTREKKER_8;

	FFlatMap<int, int> UnmatchedPeriods;
	for (int i = 0; i < rPatterns.GetNum(); i++)
	{
		if (bStarTrekker8)
		{
			if (!MOD_LoadStarTrekkerPattern(rStream, rPatterns[i], TrackerEmulation, SavedBy, bDxxVolumeSlide, UnmatchedPeriods))
				return false;
		}
		else if (!MOD_LoadPattern(rStream, rPatterns[i], nChannels, TrackerEmulation, SavedBy, bDxxVolumeSlide, UnmatchedPeriods))
		{
			return false;
		}
	}

	for (auto It = UnmatchedPeriods.GetIterator(); It.IsValid(); ++It)
		FLog::Warning("MOD: No matching note found for period '%d' (%i times)", It.GetKey(), *It);

	return true;
}

// ----------------------------------------------------------------
// Function:	MOD_HasSampleSwaps
// Description:	Returns true if the module is considered to use sample swaps
// ----------------------------------------------------------------
static bool MOD_HasSampleSwaps(const FArray<FModulePattern>& Patterns, const int nChannels)
{
	constexpr int MIN_SWAP_COUNT = 4;

	for (const FModulePattern& Pattern : Patterns)
	{
		uint8 aSwapCount[F_MOD_MAX_CHANNELS] = {};
		int16 aLastInstrument[F_MOD_MAX_CHANNELS];
		for (int16& rLastInstrument : aLastInstrument)
			rLastInstrument = -1;

		for (const FModuleNote& Note : Pattern.GetNotes())
		{
			const int iChannel = Note.m_Index % nChannels;
			if (Note.m_NoteNumber == -1 && Note.m_iInstrument != -1)
			{
				if (aLastInstrument[iChannel] != -1 && aLastInstrument[iChannel] != Note.m_iInstrument && ++aSwapCount[iChannel] >= MIN_SWAP_COUNT)
					return true;
			}
			else if (Note.m_NoteNumber != -1)
			{
				aSwapCount[iChannel] = 0;
			}

			if (Note.m_iInstrument != -1)
				aLastInstrument[iChannel] = Note.m_iInstrument;
		}
	}

	return false;
}

// ----------------------------------------------------------------
// Function:	MOD_LoadTrackPatterns
// Description:	Assemble patterns from the tracks and transpositions in each order
// ----------------------------------------------------------------
static bool MOD_LoadTrackPatterns(FReader& rStream, FArray<FModulePattern>& rPatterns, const uint8 aaaTracks[128][4][2], int TrackStart, FModuleSong_PT::LTracker SavedBy)
{
	const int PatternLength = 64;

	FFlatMap<int, int> UnmatchedPeriods;
	FArray<FModuleNote> Notes;
	bool bAlternatingSpeed = false;

	for (int i = 0; i < rPatterns.GetNum(); i++)
	{
		uint8 aaaData[4][PatternLength][4];
		for (int iChannel = 0; iChannel < 4; iChannel++)
			F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::BEGIN, TrackStart + aaaTracks[i][iChannel][0] * PatternLength * 4) && rStream.ReadNE(aaaData[iChannel]));

		Notes.Clear();
		for (uint16 j = 0; j < PatternLength * 4; j++)
		{
			const int iChannel = j % 4;
			const uint8* aData = aaaData[iChannel][j / 4];

			FModuleNote Note;
			if (SavedBy == FModuleSong_PT::LTracker::CHIPTRACKER)
			{
				if (!MOD_ConvertChipTrackerNote(aData, j, int8(aaaTracks[i][iChannel][1]), Note))
					return false;
			}
			else
			{
				Note = MOD_ConvertNote(aData, j, FModuleTracker::PROTRACKER, SavedBy, false, UnmatchedPeriods);
				bAlternatingSpeed = bAlternatingSpeed || ((aData[2] & 0xF) == 0xF && (aData[3] >> 4) != 0 && (aData[3] & 0xF) != 0 && (aData[3] >> 4) != (aData[3] & 0xF));
			}

			// Only add non-empty nodes
			if (!Note.IsEmpty())
				Notes.PushBack(Note);
		}

		rPatterns[i].Construct(Notes, PatternLength);
	}

	for (auto It = UnmatchedPeriods.GetIterator(); It.IsValid(); ++It)
		FLog::Warning("MOD: No matching note found for period '%d' (%i times)", It.GetKey(), *It);

	if (bAlternatingSpeed)
		FLog::Warning("MOD: Alternating row speeds are not supported, odd rows play at the even row speed");

	return true;
}

// ----------------------------------------------------------------
// Function:	MOD_LoadSampleData
// Description:	N/A
// ----------------------------------------------------------------
static bool MOD_LoadSampleData(FReader& rStream, FArray<FUniquePtr<FModuleInstrument>>& rInstruments, const FModuleTracker TrackerEmulation, const FModuleSong_PT::LTracker SavedBy)
{
	// Soundtracker plays only the loop of a looped sample
	const bool bSoundTracker = SavedBy == FModuleSong_PT::LTracker::ULTIMATE_SOUNDTRACKER || SavedBy == FModuleSong_PT::LTracker::SOUNDTRACKER;

	FArray<int8> SampleData;
	bool bTruncated = false;

	for (int i = 0; i < rInstruments.GetNum(); i++)
	{
		FModuleSample& rSample = rInstruments[i]->GetSample(0);

		if (!rSample.m_bValid)
			continue;

		// Convert fine tune if in FastTracker mode
		if (TrackerEmulation == FModuleTracker::FASTTRACKER_2)
		{
			if (rSample.m_FineTune > 7)
				rSample.m_FineTune = (rSample.m_FineTune - 16) * 256 / 16; // Negative
			else
				rSample.m_FineTune = rSample.m_FineTune * 256 / 16; // Positive
		}

		SampleData.SetNum(rSample.m_nSamples);
		SampleData.SetMemoryZero();

		// Read sample data and pad missing bytes with silence
		if (rStream.Read(SampleData.GetPtr(), rSample.m_nSamples) != rSample.m_nSamples)
			bTruncated = true;

		// Allocate waveform
		if (bSoundTracker && rSample.m_LoopMode != FModuleWaveform::LLoopMode::NONE && rSample.m_LoopStart < rSample.m_LoopEnd)
		{
			// Soundtracker starts a looped sample at the loop start and plays only the loop
			rSample.m_nSamples = rSample.m_LoopEnd - rSample.m_LoopStart;
			rSample.m_Waveform.Allocate(SampleData.GetPtr() + rSample.m_LoopStart, rSample.m_nSamples);
			rSample.m_LoopStart = 0;
			rSample.m_LoopEnd = rSample.m_nSamples;
		}
		else
		{
			rSample.m_Waveform.Allocate(SampleData.GetPtr(), rSample.m_nSamples);
		}
	}

	if (bTruncated)
		FLog::Warning("MOD: Sample data is truncated");

	return true;
}

// ----------------------------------------------------------------
// Function:	LoadMOD
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSongLoader::LoadMOD(FUniquePtr<FModuleSong>& rResult, FReader& rStream, const FModulePreferences& Preferences, FModuleInfo* pModuleInfo)
{
	using LTracker = FModuleSong_PT::LTracker;

	int nSamples;
	int nChannels;
	FModuleSong_PT::LTracker SavedBy;

	// Read signature
	char aSignature[4];
	const bool bTracks = MOD_IdentifyTracks(rStream, aSignature, SavedBy);
	if (bTracks)
	{
		nSamples = 31;
		nChannels = 4;
	}
	else
	{
		F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::BEGIN, 1080));
		F_MOD_HANDLE_IO(rStream.ReadNE(aSignature));

		if (!MOD_Identify(aSignature, nSamples, nChannels, SavedBy))
			return false;

		// Polly Tracker modules have no signature and are otherwise identified as 15 sample modules
		if (SavedBy == LTracker::SOUNDTRACKER && MOD_IsPollyTracker(rStream))
		{
			FLog::Error("MOD: Polly Tracker modules are not supported");
			return false;
		}
	}

	// Module of tracks has a pattern for each order
	int nPatterns = 0;
	if (!bTracks)
		F_MOD_HANDLE_IO(MOD_CountPatterns(rStream, nSamples, nChannels, SavedBy, nPatterns));

	if (SavedBy == LTracker::SOUNDTRACKER && MOD_IsUltimateSoundTracker(rStream, nPatterns))
		SavedBy = LTracker::ULTIMATE_SOUNDTRACKER;

	// Module with a note PT and NT cannot enter comes from a PC tracker
	if ((SavedBy == LTracker::PROTRACKER || SavedBy == LTracker::NOISETRACKER) && MOD_HasNonPTPeriods(rStream, nPatterns))
		SavedBy = LTracker::FASTTRACKER;

	// Mark as unknown because PT does not save loop length 0
	if (SavedBy == LTracker::PROTRACKER && MOD_IsLoopLength0Saved(rStream, nSamples) && !MOD_IsAmigaSampleData(rStream, nPatterns))
		SavedBy = LTracker::UNKNOWN;

	const bool bDxxVolumeSlide = SavedBy == LTracker::SOUNDTRACKER && MOD_IsDxxVolumeSlide(rStream, nPatterns);
	const FModuleTracker TrackerEmulation = SavedBy == LTracker::FASTTRACKER || SavedBy == LTracker::TAKETRACKER ? FModuleTracker::FASTTRACKER_2 : FModuleTracker::PROTRACKER;

	// Create the song of the replayer that plays the module
	if (TrackerEmulation == FModuleTracker::FASTTRACKER_2)
	{
		FModuleSong_FT2& rSongFT2 = Create<FModuleSong_FT2>(rResult);
		rSongFT2.m_Flags = FModuleChannel_FT2::FLAG_NO_PANNING_RESET;
	}
	else
	{
		FModuleSong_PT& rSongPT = Create<FModuleSong_PT>(rResult);
		rSongPT.m_SavedBy = SavedBy;
		rSongPT.m_Flags = FModuleChannel_PT::GetReplayerFlags(SavedBy);

		if (!bTracks)
			rSongPT.m_Flags |= MOD_GetPanningFlags(rStream, SavedBy, nSamples, nChannels, nPatterns);
		if (Preferences.m_bNTSC)
			rSongPT.m_Flags |= FModuleChannel_PT::FLAG_NTSC_FREQUENCY;
	}

	FModuleSong& rSong = *rResult;

	// Read the song name (22 characters in ChipTracker)
	char aSongName[22];
	const int SongNameLength = SavedBy == LTracker::CHIPTRACKER ? 22 : 20;
	F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::BEGIN, 0));
	F_MOD_HANDLE_IO(rStream.ReadArrayNE(aSongName, SongNameLength));

	// Load samples
	{
		// FT2 replayer plays FT2 instruments, whose auto vibrato MOD has none of
		if (TrackerEmulation == FModuleTracker::FASTTRACKER_2)
			rSong.AllocateInstruments<FModuleInstrument_FT2>(nSamples);
		else
			rSong.AllocateInstruments<FModuleInstrument>(nSamples);

		for (int i = 0; i < rSong.m_Instruments.GetNum(); i++)
		{
			if (!MOD_LoadSample(rStream, *rSong.m_Instruments[i], rSong.m_Samples, SavedBy, nChannels, pModuleInfo))
				return false;

			rSong.m_Instruments[i]->m_bValid = rSong.m_Instruments[i]->GetSample(0).m_bValid;
		}

		// Replayer uses the instrument index as sample index
		F_ASSERT(rSong.GetNumSamples() == rSong.GetNumInstruments());
	}

	// ChipTracker writes the signature before the song length
	if (SavedBy == LTracker::CHIPTRACKER)
		F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::CURRENT, 4));

	// Byte after song length gives the NT or ChipTracker restart, Ultimate Soundtracker tempo or Soundtracker 2.6 track count
	uint8 nOrders;
	uint8 RestartOrTempo;
	F_MOD_HANDLE_IO(rStream.ReadBE<uint8>(nOrders));
	F_MOD_HANDLE_IO(rStream.ReadBE<uint8>(RestartOrTempo));

	rSong.m_nOrders = nOrders;
	rSong.m_iRestartPosition = 0;

	// NoiseTracker continues from the restart position when the song ends
	if ((SavedBy == LTracker::NOISETRACKER || SavedBy == LTracker::HIS_MASTERS_NOISETRACKER || SavedBy == LTracker::CHIPTRACKER) && RestartOrTempo < nOrders)
		rSong.m_iRestartPosition = RestartOrTempo;

	if (rSong.m_nOrders > MOD_MAX_ORDERS)
	{
		FLog::Error("MOD: %i orders, max is %i", rSong.m_nOrders, MOD_MAX_ORDERS);
		return false;
	}

	if (bTracks)
	{
		if (nOrders > 128)
		{
			FLog::Error("MOD: %i orders, max is 128", nOrders);
			return false;
		}

		// ChipTracker adds a transpose value after each channel track in the order
		uint8 aaaTracks[128][4][2] = {};
		if (SavedBy == LTracker::CHIPTRACKER)
		{
			F_MOD_HANDLE_IO(rStream.ReadNE(aaaTracks));
		}
		else
		{
			uint8 aaTracks[128][4];
			F_MOD_HANDLE_IO(rStream.ReadNE(aaTracks));
			for (int i = 0; i < 128; i++)
			{
				for (int iChannel = 0; iChannel < 4; iChannel++)
					aaaTracks[i][iChannel][0] = aaTracks[i][iChannel];
			}
		}

		// ChipTracker stores the tracks that the song uses and Soundtracker 2.6 stores the track count
		int nTracks = SavedBy == LTracker::CHIPTRACKER ? 0 : RestartOrTempo;
		for (int i = 0; i < nOrders; i++)
		{
			rSong.m_aOrders[i] = uint8(i);

			for (int iChannel = 0; iChannel < 4; iChannel++)
			{
				const int iTrack = aaaTracks[i][iChannel][0];
				if (SavedBy == LTracker::CHIPTRACKER)
				{
					nTracks = FMax(nTracks, iTrack + 1);
				}
				else if (iTrack >= nTracks)
				{
					FLog::Error("MOD: Order %i uses track %i of %i", i, iTrack, nTracks);
					return false;
				}
			}
		}

		// Tracks follow the track lists and the signature
		const int TrackStart = SavedBy == LTracker::CHIPTRACKER ? 1984 : 1468;

		rSong.AllocatePatterns(nOrders);

		if (!MOD_LoadTrackPatterns(rStream, rSong.m_Patterns, aaaTracks, TrackStart, SavedBy))
			return false;

		// Sample data follows the tracks
		F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::BEGIN, TrackStart + nTracks * 64 * 4));
	}
	else
	{
		// Read pattern orders
		uint8 aOrders[128];
		F_MOD_HANDLE_IO(rStream.ReadArrayNE(aOrders, 128));
		for (int i = 0; i < 128; i++)
			rSong.m_aOrders[i] = aOrders[i];

		// 8 channel StarTrekker order counts 4 channel patterns and an 8 channel pattern is two of them
		if (SavedBy == LTracker::STARTREKKER_8)
		{
			for (int i = 0; i < 128; i++)
				rSong.m_aOrders[i] /= 2;
		}

		rSong.AllocatePatterns(nPatterns);

		// Old mod format has no signature bytes
		if (nSamples != 15)
			F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::CURRENT, 4));

		// Digital Tracker writes 4 more bytes after the signature
		if (SavedBy == LTracker::DIGITAL_TRACKER)
			F_MOD_HANDLE_IO(rStream.Seek(FSeekOrigin::CURRENT, 4));

		// File must hold every pattern the orders use
		const fint nFilePatterns = (rStream.GetSize() - rStream.GetPosition()) / (64 * 4 * nChannels);
		if (nFilePatterns < nPatterns)
		{
			FLog::Error("MOD: File holds %i of %i patterns", int(nFilePatterns), nPatterns);
			return false;
		}

		// Load patterns
		if (!MOD_LoadPatterns(rStream, rSong.m_Patterns, nChannels, TrackerEmulation, SavedBy, bDxxVolumeSlide))
			return false;

		// Detect sample swaps when the tracker behavior is unknown
		if ((SavedBy == LTracker::DIGITAL_TRACKER || SavedBy == LTracker::UNKNOWN) && MOD_HasSampleSwaps(rSong.m_Patterns, nChannels))
			static_cast<FModuleSong_PT&>(rSong).m_Flags |= FModuleChannel_PT::FLAG_SAMPLE_SWAP;
	}

	// Load sample data
	if (!MOD_LoadSampleData(rStream, rSong.m_Instruments, TrackerEmulation, SavedBy))
		return false;

	// Set initial panning
	for (int i = 0; i < nChannels; i++)
	{
		int Panning = 128 - Preferences.m_StereoSeparation * 128 / 100;
		if ((i & 3) == 1 || (i & 3) == 2)
			Panning = 256 - Panning;
		rSong.m_aInitialPanning[i] = uint8(FClamp(Panning, 0, 255));
	}

	// Initialize
	rSong.m_bLoaded = true;
	rSong.m_nChannels = uint8(nChannels);
	rSong.m_InitialTempo = 125;
	rSong.m_InitialSpeed = 6;
	rSong.m_InitialGlobalVolume = 64;

	// Ultimate Soundtracker V27 special case
	if (SavedBy == LTracker::ULTIMATE_SOUNDTRACKER && RestartOrTempo != 0 && RestartOrTempo != 0x78)
	{
		const int Timer = uint8(240 - RestartOrTempo) * 122;
		if (Timer != 0)
			rSong.m_InitialTempo = uint16(709379 * 125 / 50 / Timer);
	}

	// Module info
	if (pModuleInfo != nullptr)
	{
		pModuleInfo->m_Name = FString(aSongName, SongNameLength);
		pModuleInfo->m_Format = FStringFormat("MOD (%s)", nSamples == 15 ? "15 samples" : FString(aSignature, aSignature[3] == 0 ? 3 : 4).GetPtr());
		pModuleInfo->m_Comment = "";
		pModuleInfo->m_TrackerName = MOD_TRACKER_NAMES[int(SavedBy)];
		pModuleInfo->m_bVolumeColumn = false;
		pModuleInfo->m_Name.Replace('\0', ' ');
		pModuleInfo->m_Name.Trim();
	}

	return true;
}
