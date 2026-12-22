// ----------------------------------------------------------------
// File: aamp_tests.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/log/threadlogger.h>
#include <framework/base/time/timer.h>
#include <framework/base/system/system.h>
#include <framework/base/io/filestream.h>
#include <framework/base/io/streamutil.h>
#include <framework/base/container/hashmap.h>
#include "../common/songarchiveloader.h"
#include "aamp.h"

// ----------------------------------------------------------------
// Function:	RunRegressionTests
// Description:	N/A
// ----------------------------------------------------------------
int AModulePlayerConsoleApp::RunRegressionTests()
{
	struct LTestChannel
	{
		bool m_bPlaying = false;
		bool m_bCanResume = false;
		bool m_bBackwards = false;
		int m_Rate = -1;
		int m_VolumeL = -1;
		int m_VolumeR = -1;
		int m_FilterCutoff = -1;
		int m_FilterResonance = 0;
		int m_iInstrument = -1;
		int m_iSample = -1;
		int m_Tick = -1;
	};

	FModuleInfo Info;
	FModuleFrame Frame;
	FModuleReplayer Replayer;
	FArray<LTestChannel> Channels;
	FString Log;
	int nFailed = 0;

	// Start timer
	FTimer Timer;
	Timer.Start();

	for (int i = 0; i < m_Playlist.GetNum(); i++)
	{
		const FPath& Filename = m_Playlist.GetSong(i);
		FString LogFilename = Filename;
		LogFilename += ".log";

		SetCursorColor(FAnsiColor::DWHITE);
		FLog::Print("> [");

		FUniquePtr<FModuleSong> Song;
		FThreadLogger LoadLog(FThreadLogger::SUPPRESS_INFO | FThreadLogger::SUPPRESS_WARNING | FThreadLogger::SUPPRESS_ERROR);
		{
			FScopeLogger ScopeLogger(&LoadLog);
			FBlockFileReader File(Filename);
			Song = FModuleSong::Load(File, m_ModulePreferences, &Info);
		}

		if (Song != nullptr)
		{
			Log.Clear();
			Replayer.SetLoopMode(FModuleLoopMode::NEVER);
			if (Replayer.Load(Song.GetPtr()))
				Replayer.Restart();

			Channels.Clear();
			Channels.SetNum(Replayer.GetNumVirtualChannels());

			const FModuleState& State = Frame.m_State;
			int iSection = 0;

			while (Replayer.RenderFrame(Frame))
			{
				// Section after the first starts with a line of section start order
				if (State.GetSection() != iSection)
				{
					iSection = State.GetSection();
					Log += FStringFormat("SECTION:%.2X\n", State.GetOrder());
				}

				for (const FModuleEvent& Event : Frame.m_Events)
				{
					LTestChannel& rChannel = Channels[Event.m_iVirtualChannel];

					switch (Event.m_Type)
					{
					case FModuleEvent::SAMPLE:
						rChannel.m_iInstrument = Event.m_Parameter0;
						rChannel.m_iSample = Event.m_Parameter1;
						break;
					case FModuleEvent::START:
						rChannel.m_bPlaying = true;
						rChannel.m_bCanResume = false;
						rChannel.m_bBackwards = false;
						rChannel.m_Tick = Event.m_Parameter0;
						break;
					case FModuleEvent::STOP:
						rChannel.m_bPlaying = false;
						rChannel.m_bCanResume = true;
						break;
					case FModuleEvent::RESUME:
						if (rChannel.m_bCanResume)
						{
							rChannel.m_bPlaying = true;
							rChannel.m_bCanResume = false;
						}
						break;
					case FModuleEvent::RELEASE_SUSTAIN_LOOP:
						// Loop state of a voice is not logged
						break;
					case FModuleEvent::RATE:
						rChannel.m_Rate = Event.m_Parameter0;
						break;
					case FModuleEvent::VOLUME:
						rChannel.m_VolumeL = Event.m_Parameter0 >> 5;
						rChannel.m_VolumeR = Event.m_Parameter1 >> 5;
						break;
					case FModuleEvent::RESONANT_FILTER:
						rChannel.m_FilterCutoff = Event.m_Parameter0;
						rChannel.m_FilterResonance = Event.m_Parameter1;
						break;
					case FModuleEvent::DIRECTION:
						rChannel.m_bBackwards = Event.m_Parameter0 != 0;
						break;
					case FModuleEvent::POSITION:
						rChannel.m_Tick = Event.m_Parameter0;
						break;
					case FModuleEvent::SWAP_SAMPLE:
					case FModuleEvent::INVERT_SAMPLE_DATA:
						// Nothing to log for these events
						break;
					default:
						F_BREAKPOINT;
					}
				}

				Log += FStringFormat("ROW:%.2X ORD:%.2X PAT:%.2X SPD:%.2i BPM:%.3i", State.GetLastRow(), State.GetOrder(), State.GetPattern(), State.GetSpeed(), State.GetTempo());

				for (int iVirtualChannel = 0; iVirtualChannel < Channels.GetNum(); iVirtualChannel++)
				{
					LTestChannel& rChannel = Channels[iVirtualChannel];

					if (rChannel.m_bPlaying)
					{
						Log += FStringFormat(" | CH:%.2i I:%i S:%i VL:%.2X VR:%.2X R:%i T:%i",
							iVirtualChannel,
							rChannel.m_iInstrument,
							rChannel.m_iSample,
							rChannel.m_VolumeL,
							rChannel.m_VolumeR,
							rChannel.m_Rate,
							rChannel.m_Tick
						);

						// Only log an active filter to keep logs of trackers without one unchanged
						if (rChannel.m_FilterCutoff >= 0)
							Log += FStringFormat(" F:%i Q:%i", rChannel.m_FilterCutoff, rChannel.m_FilterResonance);
						// Only log a voice that plays backwards for the same reason
						if (rChannel.m_bBackwards)
							Log += " D:1";

						++rChannel.m_Tick;
					}
				}

				Log += '\n';
			}
		}
		else
			Log = LoadLog.GetLog();

		if (!FFileSystem::FileExists(LogFilename))
		{
			// Generate new log file
			FBlockFileWriter LogFile(LogFilename);
			LogFile.Write(Log.GetPtr(), Log.GetLength());

			SetCursorColor(FAnsiColor::YELLOW);
			FLog::Print("NEW ");
		}
		else
		{
			// Compare against old log file
			FString OldLog;
			{
				FFileReader LogFile(LogFilename);
				FStreamUtil::ReadStream(LogFile, OldLog);
			}

			const FString FailLogFilename = LogFilename + ".fail";

			if (Log == OldLog)
			{
				FFileSystem::DeleteFile(FailLogFilename);

				SetCursorColor(FAnsiColor::GREEN);
				FLog::Print("PASS");
			}
			else
			{
				FBlockFileWriter LogFile(FailLogFilename);
				LogFile.Write(Log.GetPtr(), Log.GetLength());

				SetCursorColor(FAnsiColor::RED);
				FLog::Print("FAIL");
				nFailed++;
			}
		}

		SetCursorColor(FAnsiColor::DWHITE);
		FLog::Print("] %s (%s)\n", Filename.GetFilename().GetPtr(), Info.m_TrackerName.GetPtr());

		// Abort if user requested break
		if (FSystem::IsBreakRequested())
		{
			FLog::Print("Interrupted\n");
			return 1;
		}
	}

	// Stop timer
	Timer.Stop();

	// Print summary
	FLog::Print("\n");
	FLog::Print("Regression test finished in %s:\n", FStringTools::FormatDurationAutomatic(Timer.GetElapsed()).GetPtr());
	FLog::Print("  %d passed\n", m_Playlist.GetNum() - nFailed);
	FLog::Print("  %d failed\n", nFailed);

	if (nFailed > 0 && FPlatform::IsDebuggerPresent())
		F_BREAKPOINT;

	return nFailed == 0 ? 0 : 1;
}

// ----------------------------------------------------------------
// Function:	RunLoadTests
// Description:	N/A
// ----------------------------------------------------------------
int AModulePlayerConsoleApp::RunLoadTests(bool bPrintSections)
{
	FModuleSections Sections;

	ASongArchiveLoader SongArchiveLoader;
	FHashMap<FString, int> FormatToCount;

	int nFailed = 0;
	int nLoadedWithErrors = 0;
	int nWarnings = 0;
	int nErrors = 0;
	int nWithSections = 0;

	// Start timer
	FTimer Timer;
	Timer.Start();

	for (int i = 0; i < m_Playlist.GetNum(); i++)
	{
		const int Progress = 100 * (i + 1) / m_Playlist.GetNum();
		const FPath& Filename = m_Playlist.GetSong(i);

		SetCursorColor(FAnsiColor::DWHITE);
		FLog::Print("> %3d%% [", Progress);

		// Load
		FModuleInfo Info;
		FUniquePtr<FModuleSong> Song;
		FThreadLogger LoadLog(FThreadLogger::SUPPRESS_INFO | FThreadLogger::SUPPRESS_WARNING | FThreadLogger::SUPPRESS_ERROR);
		{
			FScopeLogger ScopeLogger(&LoadLog);
			FUniquePtr<FReader> Reader = SongArchiveLoader.Open(Filename);
			if (Reader != nullptr)
				Song = FModuleSong::Load(*Reader, m_ModulePreferences, &Info);
			else
				FLog::Error("Failed to open file");
		}

		const bool bLoaded = Song != nullptr;

		const bool bAnyErrors = LoadLog.GetNumErrors() > 0;
		const bool bAnyWarnings = LoadLog.GetNumWarnings() > 0;

		nWarnings += LoadLog.GetNumWarnings();
		nErrors += LoadLog.GetNumErrors();

		if (bLoaded)
		{
			if (!F_VERIFY_MSG(!bAnyErrors, "Loader returned true but with errors"))
			{
				SetCursorColor(FAnsiColor::RED);
				nLoadedWithErrors++;

				FLog::Print("ERROR");
			}
			else
			{
				if (bAnyWarnings)
					SetCursorColor(FAnsiColor::DYELLOW);
				else
					SetCursorColor(FAnsiColor::GREEN);

				FLog::Print("PASS");
			}

			FormatToCount[Info.m_Format]++;
		}
		else
		{
			SetCursorColor(FAnsiColor::RED);
			FLog::Print("FAIL");
			nFailed++;
		}

		SetCursorColor(FAnsiColor::DWHITE);
		if (Info.m_TrackerName.IsEmpty())
			FLog::Print("] %s\n (<missing>)", Filename.GetPtr());
		else
			FLog::Print("] %s (%s)\n", Filename.GetPtr(), Info.m_TrackerName.GetPtr());

		// Print load log if any errors or warnings, line by line since a print is truncated at 4096 chars
		if (bAnyErrors || bAnyWarnings)
		{
			const FString& Log = LoadLog.GetLog();
			FString Line;
			int iStart = 0;

			while (Log.GetSubstringBySeparator(iStart, '\n', Line))
				FLog::Print("%s\n", Line.GetPtr());
		}

		// Print start order, number of orders, length and orders in play order of each section of a song with more than one
		if (bLoaded && bPrintSections)
			Sections.Build(Song.GetPtr());

		if (bLoaded && bPrintSections && Sections.GetNum() > 1)
		{
			nWithSections++;

			for (int iSection = 0; iSection < Sections.GetNum(); iSection++)
			{
				const int nOrders = Sections.GetNumOrders(iSection);
				const int Seconds = int(Sections.GetLength(iSection).ToSecondsI64());

				FLog::Print("  Section %d: order %.2X, %d orders, %d:%.2d (", iSection, Sections.GetStartOrder(iSection), nOrders, Seconds / 60, Seconds % 60);

				for (int j = 0; j < nOrders; j++)
					FLog::Print(j > 0 ? " %.2X" : "%.2X", Sections.GetOrder(iSection, j));

				FLog::Print(")\n");
			}
		}

		// Abort if user requested break
		if (FSystem::IsBreakRequested())
		{
			FLog::Print("Interrupted\n");
			return 1;
		}
	}

	// Stop timer
	Timer.Stop();

	// Print summary
	FLog::Print("\n");
	FLog::Print("Load test finished in %s:\n", FStringTools::FormatDurationAutomatic(Timer.GetElapsed()).GetPtr());

	for (auto It = FormatToCount.GetIterator(); It.IsValid(); ++It)
		FLog::Print("  %s: %d loaded\n", It.GetKey().GetPtr(), *It);

	FLog::Print("  %d failed\n", nFailed);
	FLog::Print("  %d loaded with errors\n", nLoadedWithErrors);
	FLog::Print("  %d warnings logged\n", nWarnings);
	FLog::Print("  %d errors logged\n", nErrors);
	if (bPrintSections)
		FLog::Print("  %d with song sections\n", nWithSections);

	if (nLoadedWithErrors > 0)
		return 2;
	if (nFailed > 0)
		return 1;

	return 0;
}
