// ----------------------------------------------------------------
// File: unittest_modsections.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/io/memorystream.h>
#include <framework/audio/base/mixer/mixer.h>
#include <framework/audio/base/mixer/submixvoice.h>
#include <framework/audio/mod/replayer/mod_replayer.h>
#include <framework/audio/mod/mod_audioplayer.h>
#include "unittest.h"

// Layout of a 4 channel MOD with 31 samples
inline constexpr int F_MOD_SECTIONS_TEST_ORDERS = 952;
inline constexpr int F_MOD_SECTIONS_TEST_PATTERNS = 1084;
inline constexpr int F_MOD_SECTIONS_TEST_PATTERN_SIZE = 64 * 4 * 4;

// ----------------------------------------------------------------
// Function:	FModSectionsTestSetEffect
// Description:	Sets the effect of a cell in a pattern of a 4 channel MOD
// ----------------------------------------------------------------
static void FModSectionsTestSetEffect(FArray<uint8>& rBytes, int iPattern, int Row, int iChannel, uint8 Effect, uint8 Param)
{
	const int iCell = F_MOD_SECTIONS_TEST_PATTERNS + iPattern * F_MOD_SECTIONS_TEST_PATTERN_SIZE + (Row * 4 + iChannel) * 4;
	rBytes[iCell + 2] = Effect;
	rBytes[iCell + 3] = Param;
}

// ----------------------------------------------------------------
// Function:	FModSectionsTestLoadSong
// Description:	Loads a MOD with the sections 00 01 and 02 01 of three rows each, which share the entry of order 01
// ----------------------------------------------------------------
static FUniquePtr<FModuleSong> FModSectionsTestLoadSong()
{
	FArray<uint8> Bytes;
	Bytes.SetNum(F_MOD_SECTIONS_TEST_PATTERNS + 3 * F_MOD_SECTIONS_TEST_PATTERN_SIZE, 0);

	// Three orders of empty patterns without samples
	Bytes[F_MOD_SECTIONS_TEST_ORDERS - 2] = 3;
	for (int iOrder = 0; iOrder < 3; iOrder++)
		Bytes[F_MOD_SECTIONS_TEST_ORDERS + iOrder] = uint8(iOrder);
	FMemory::Copy(&Bytes[F_MOD_SECTIONS_TEST_PATTERNS - 4], "M.K.", 4);

	FModSectionsTestSetEffect(Bytes, 0, 0, 0, 0x0B, 0x01);
	FModSectionsTestSetEffect(Bytes, 0, 0, 1, 0x0E, 0x61);
	FModSectionsTestSetEffect(Bytes, 1, 1, 0, 0x0B, 0x01);
	FModSectionsTestSetEffect(Bytes, 2, 0, 0, 0x0B, 0x01);

	FMemoryReader Reader(Bytes.GetPtr(), Bytes.GetNum(), "sections.mod");

	return FModuleSong::Load(Reader, FModulePreferences());
}

// ----------------------------------------------------------------
// Function:	FModSectionsTestGetState
// Description:	Returns the state of the last frame the player rendered
// ----------------------------------------------------------------
static FModuleState FModSectionsTestGetState(FModuleAudioPlayer& rPlayer)
{
	FModuleVisFrame Frame;
	rPlayer.UpdateVisualization(0, Frame);

	return Frame.m_State;
}

// ----------------------------------------------------------------
// Function:	FUnitTest_ModSectionsSharedEntry
// Description:	Test that a section that plays an order entry of an earlier section is reported on every frame
// ----------------------------------------------------------------
static int FUnitTest_ModSectionsSharedEntry()
{
	const FUniquePtr<FModuleSong> Song = FModSectionsTestLoadSong();
	if (Song == nullptr)
		return __LINE__;

	FModuleSections Sections;
	if (!Sections.Build(Song.GetPtr()) || Sections.GetNum() != 2 || Sections.GetStartOrder(1) != 2)
		return __LINE__;
	if (Sections.GetLength(0) != FDuration::FromMillisecondsI64(360) || Sections.GetLength(1) != FDuration::FromMillisecondsI64(360))
		return __LINE__;

	FModuleReplayer Replayer;
	Replayer.SetLoopMode(FModuleLoopMode::NEVER);
	if (!Replayer.Load(Song.GetPtr()) || !Replayer.StartSection(Sections, 1, true))
		return __LINE__;

	FModuleFrame Frame;
	FDuration Time;
	while (Replayer.RenderFrame(Frame))
	{
		if (Sections.FindPlaying(Frame.m_State, Time) != 1)
			return __LINE__;
	}

	if (Time != Sections.GetLength(1))
		return __LINE__;

	return 0;
}
F_UNITTEST_REGISTER("ModSections", "SharedEntry", FUnitTest_ModSectionsSharedEntry);

// ----------------------------------------------------------------
// Function:	FUnitTest_ModSectionsLoopDetector
// Description:	Test that a row repeats by its played rows and by order without them
// ----------------------------------------------------------------
static int FUnitTest_ModSectionsLoopDetector()
{
	const FUniquePtr<FModuleSong> Song = FModSectionsTestLoadSong();
	if (Song == nullptr)
		return __LINE__;

	// Row repeats without a loop or with the same loop state
	{
		FModuleLoopDetector Detector(Song.GetPtr(), F_MOD_DEFAULT_ROW_LIMIT);
		if (!Detector.IsTracking())
			return __LINE__;
		if (!Detector.Visit(0, 0, true, 0) || !Detector.Visit(0, 1, false, 0) || Detector.Visit(0, 0, false, 0))
			return __LINE__;
		if (!Detector.Visit(1, 5, true, 7) || Detector.Visit(1, 5, false, 7) || !Detector.Visit(1, 5, false, 8))
			return __LINE__;
		if (Detector.FindNextSectionStart() != 2)
			return __LINE__;
	}

	// Without tracked rows a loop back or an order entered again repeats
	{
		FModuleLoopDetector Detector(Song.GetPtr(), 0);
		if (Detector.IsTracking())
			return __LINE__;
		if (!Detector.Visit(0, 0, true, 0) || !Detector.Visit(0, 1, false, 0) || Detector.Visit(0, 0, false, 0))
			return __LINE__;

		Detector.StartSection();
		if (!Detector.Visit(1, 0, true, 0) || Detector.Visit(0, 3, true, 0))
			return __LINE__;
	}

	return 0;
}
F_UNITTEST_REGISTER("ModSections", "LoopDetector", FUnitTest_ModSectionsLoopDetector);

// ----------------------------------------------------------------
// Function:	FUnitTest_ModSectionsSeekEnd
// Description:	Test that seeks at and past the end of a section stay at its last tick
// ----------------------------------------------------------------
static int FUnitTest_ModSectionsSeekEnd()
{
	const FUniquePtr<FModuleSong> Song = FModSectionsTestLoadSong();
	if (Song == nullptr)
		return __LINE__;

	FModuleSections Sections;
	if (!Sections.Build(Song.GetPtr()) || Sections.GetNum() != 2)
		return __LINE__;

	const FDuration Length = Sections.GetLength(0);

	FAudioMixer Mixer;
	Mixer.Initialize(2, 48000);

	// Row down from the last tick of a section does not go into the next section
	{
		FModuleAudioPlayer Player(Mixer.GetMasterSubmixVoice());
		Player.SetLoopMode(FModuleLoopMode::NEVER);
		if (!Player.Load(Song.GetPtr()) || !Player.Play())
			return __LINE__;

		// Mixing before both kinds of seek exercises the callback and seek lock orders under ThreadSanitizer
		alignas(16) float32 aBuffer[1920];
		Mixer.Mix(aBuffer, 960, true);
		Player.SeekRow(Sections, 0, FDuration(), 1);

		FDuration Time;
		Player.Seek(Sections, 0, Length);
		if (Sections.FindPlaying(FModSectionsTestGetState(Player), Time) != 0 || Time != Length)
			return __LINE__;

		Player.SeekRow(Sections, 0, Time, 1);
		if (!Player.IsPlaying() || Sections.FindPlaying(FModSectionsTestGetState(Player), Time) != 0 || Time != Length)
			return __LINE__;
	}

	// Seeking past the end of a section in ALWAYS loop mode, which plays on past it, stops at the end
	{
		FModuleAudioPlayer Player(Mixer.GetMasterSubmixVoice());
		Player.SetLoopMode(FModuleLoopMode::ALWAYS);
		if (!Player.Load(Song.GetPtr()) || !Player.Play())
			return __LINE__;

		FDuration Time;
		Player.Seek(Sections, 0, FDuration::FromMillisecondsI64(Length.ToMillisecondsI64() * 100));
		if (!Player.IsPlaying() || Sections.FindPlaying(FModSectionsTestGetState(Player), Time) != 0 || Time != Length)
			return __LINE__;

		// Invalid section is ignored
		const FModuleSections NoSections;
		Player.Seek(Sections, 2, FDuration());
		Player.Seek(NoSections, 0, FDuration());
		Player.SeekRow(Sections, -1, FDuration(), 1);
		Player.SeekRow(NoSections, 0, FDuration(), 1);
		if (!Player.IsPlaying() || Sections.FindPlaying(FModSectionsTestGetState(Player), Time) != 0 || Time != Length)
			return __LINE__;
	}

	return 0;
}
F_UNITTEST_REGISTER("ModSections", "SeekEnd", FUnitTest_ModSectionsSeekEnd);
