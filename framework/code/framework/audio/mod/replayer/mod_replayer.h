// ----------------------------------------------------------------
// File: mod_replayer.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/base/time/time.h>
#include <framework/base/types/uniqueptr.h>
#include "mod.h"
#include "mod_loopdetector.h"
#include "mod_sections.h"

class FModuleChannel;
class FModuleVirtualChannel;
class FModuleSequencer;

// ----------------------------------------------------------------
// Struct:		FModuleEvent
// Description:	N/A
// ----------------------------------------------------------------
struct FModuleEvent
{
	enum LType
	{
		SAMPLE,							// Set sample. Parameter0 = Instrument, Parameter1 = Sample
		START,							// Start voice. Parameter0 = Sample offset, Parameter1 = 1 to defer loop
		STOP,							// Stop voice. No parameters
		RESUME,							// Resume voice. No parameters
		RELEASE_SUSTAIN_LOOP,			// Leave the sustain loop of the voice. No parameters
		RATE,							// Sample rate change. Parameter0 = Rate in Hz
		VOLUME,							// Volume change. Parameter0 = Volume Left, Parameter1 = Volume Right
		RESONANT_FILTER,				// Resonant filter change. Parameter0 = Cutoff (0 - 32385) or -1 for off, Parameter1 = Resonance (0 - 127)
		DIRECTION,						// Play direction change of the voice at the current position. Parameter0 = 1 for backwards, 0 for forwards
		POSITION,						// Position change of a playing voice. Parameter0 = Sample offset
		SWAP_SAMPLE,					// Continue in the loop of a sample when the current loop or sample ends. Parameter0 = Instrument or -1 for none, Parameter1 = Sample
		INVERT_SAMPLE_DATA,				// Invert sample value. Parameter0 = Sample index, Parameter1 = Sample data index
	};

	LType m_Type;
	uint8 m_iChannel;					// Pattern channel that owns the virtual channel
	uint16 m_iVirtualChannel;			// Virtual channel the event applies to
	int32 m_Parameter0;
	int32 m_Parameter1;
};

// ----------------------------------------------------------------
// Class:		FModuleState
// Description:	Module replayer state
// ----------------------------------------------------------------
class FModuleState
{
	friend class FModuleReplayer;

public:
	// Reset to the start of the song
	void ResetSong(const FModuleSong*);
	// Return to the first section
	void ResetSections() { m_iSection = 0; }
	// Clear the global mixer changes and the processed row
	void ResetTick();
	// Step to the next tick
	void StepTick();
	// Step to the next row
	void StepRow() { m_LastRow = m_Row++; }

	// Enter an order at a row, returns false on failure
	bool SetOrder(int iOrder, int Row);
	// Wrap to the requested order, returns false on failure
	bool WrapToOrder(int iOrder, int Row);
	// Enter the next order, returns false at song end
	bool SetNextOrder(int Row);
	// Set the next row to process
	void SetRow(int Row) { m_Row = Row; }
	// Returns and clears the reset pattern flag
	bool CheckResetPattern() { return FExchange(m_bResetPattern, false); }

	// Set the tempo in BPM with a fraction in 1/256 BPM
	void SetTempo(int Tempo, int Fraction = 0) { m_Tempo = Tempo << 8 | Fraction; }
	// Set the tempo in BPM from the next tick
	void SetNextTempo(int Tempo) { m_NextTempo = Tempo; }
	// Set the speed in ticks per row
	void SetSpeed(int Speed) { m_Speed = Speed; }
	// Add ticks to the playing row
	void AddExtraTicks(int nTicks) { m_ExtraTicks += nTicks; }
	// Set global volume (0 - 64), returns true on change
	bool SetGlobalVolume(int GlobalVolume);
	// Flag mixer changes for all channels
	void FlagGlobalMixerChange(int Flags) { m_GlobalMixerChanges |= Flags; }

	// Set loop mode
	void SetLoopMode(FModuleLoopMode LoopMode) { m_LoopMode = LoopMode; }
	// Get loop mode
	FModuleLoopMode GetLoopMode() const { return m_LoopMode; }
	// Returns true if the song ends at the end of the section
	bool IsPlayingSingleSection() const { return m_bSingleSection; }
	// Returns true in NEVER loop mode or for a single section
	bool IsLoopingDisabled() const { return m_LoopMode == FModuleLoopMode::NEVER || m_bSingleSection; }

	// Returns the next tick to process
	int GetTick() const { return m_Tick; }
	// Returns the tick of the last frame
	int GetLastTick() const { return m_LastTick; }
	// Returns the next row to process
	int GetRow() const { return m_Row; }
	// Returns the playing row
	int GetLastRow() const { return m_LastRow; }
	// Returns the row the last frame processed or -1 for none
	int GetProcessedRow() const { return m_ProcessedRow; }
	// Returns true if a pattern loop ran on the processed row while looping is disabled
	bool IsProcessedRowLooping() const { return m_bProcessedRowLooping; }
	// Returns the playing order
	int GetOrder() const { return m_iOrder; }
	// Returns the playing pattern
	int GetPattern() const { return m_iPattern; }
	// Returns the order of the order entry
	int GetEntryOrder() const { return m_iEntryOrder; }
	// Returns the first row of the order entry
	int GetEntryRow() const { return m_EntryRow; }
	// Returns the playing section
	int GetSection() const { return m_iSection; }
	// Returns the tempo in whole BPM
	int GetTempo() const { return m_Tempo >> 8; }
	// Returns the fraction of the tempo in 1/256 BPM
	int GetTempoFraction() const { return m_Tempo & 0xFF; }
	// Returns the speed in ticks per row
	int GetSpeed() const { return m_Speed; }
	// Returns the ticks added to the playing row
	int GetExtraTicks() const { return m_ExtraTicks; }
	// Returns the global volume (0 - 64)
	int GetGlobalVolume() const { return m_GlobalVolume; }
	// Returns the state flags
	int GetFlags() const { return m_Flags; }

	// Returns the time played in the order entry
	FDuration GetOrderLength() const { return m_OrderLength; }
	// Returns the time played since the section or the song started
	FDuration GetSectionLength() const { return m_SectionLength; }
	// Returns the length of a tick, 2.5 / BPM seconds
	FDuration GetTickLength() const { return FDuration::FromMillisecondsI64(2500 << 8) / FMax(m_Tempo, 1); }

private:
	// Enter an order without wrapping, returns false on failure
	bool EnterOrder(int iOrder, int Row);
	// Start an order entry at the row to process
	void StartOrderEntry();

private:
	const FModuleSong* m_pSong = nullptr;

	int m_Tempo = 0;									// BPM with 8 fraction bits
	int m_NextTempo = 0;								// BPM from the next tick, 0 for no change
	int m_Speed = 0;									// Ticks per row
	int m_ExtraTicks = 0;								// Ticks added to the current row (S6x in IT)
	int m_Flags = 0;									// State flags

	int m_Tick = 0;										// Tick counter from 0 to m_Speed + m_ExtraTicks - 1
	int m_LastTick = 0;									// Tick during last RenderFrame()
	int m_Row = 0;										// Next row to process, equals number of rows at pattern end
	int m_LastRow = 0;									// Last processed row in RenderFrame(), i.e. the row currently playing
	int m_iOrder = 0;									// Current order number
	int m_iPattern = 0;									// Current pattern number
	int m_ProcessedRow = -1;							// Row processed in the last frame, -1 for none
	int m_iEntryOrder = 0;								// Order of the order entry
	int m_EntryRow = 0;									// First row of the order entry
	int m_iSection = 0;									// Index of the section
	FDuration m_SectionLength;							// Time played since the section started
	FDuration m_OrderLength;							// Time played since the order entry started

	int m_GlobalVolume = 0;								// 0 - 64
	int m_GlobalMixerChanges = 0;						// Mixer changes affecting all channels

	bool m_bResetPattern = false;						// Reset pattern on next row
	bool m_bProcessedRowLooping = false;				// Pattern loop ran when the processed row played
	bool m_bSectionEnded = false;						// Section has ended
	bool m_bSingleSection = false;						// Play only a single section

	FModuleLoopMode m_LoopMode = FModuleLoopMode::AUTO;	// Loop mode
};

// ----------------------------------------------------------------
// Struct:		FModuleFrame
// Description:	N/A
// ----------------------------------------------------------------
struct FModuleFrame
{
	FArray<FModuleEvent> m_Events;						// Events emitted during frame
	FModuleState m_State;								// State
};

// ----------------------------------------------------------------
// Class:		FModuleReplayer
// Description:	Module replayer main class
// ----------------------------------------------------------------
class FModuleReplayer
{
public:
	FModuleReplayer();
	~FModuleReplayer();

	// Load a song
	bool Load(const FModuleSong*);
	// Release loaded song
	void Unload();

	// Start the loaded song from the start
	void Restart();
	// Start playback at the selected section
	bool StartSection(const FModuleSections& Sections, int iSection, bool bSingleSection);
	// Render module frame. Returns false if song has ended
	bool RenderFrame(FModuleFrame&);

	// Set loop mode
	void SetLoopMode(FModuleLoopMode LoopMode);
	// Limit section duration when looping is disabled (0 for unlimited)
	void SetSectionTimeLimit(FDuration TimeLimit) { m_SectionTimeLimit = TimeLimit; }

	// Returns the tempo (BPM)
	int GetTempo() const { return m_State.GetTempo(); }
	// Returns the number of virtual channels that events are emitted for
	int GetNumVirtualChannels() const { return m_VirtualChannels.GetNum(); }
	// Returns a pointer to the song
	const FModuleSong* GetSong() const { return m_pSong; }
	// Returns the current replay state
	const FModuleState& GetState() const { return m_State; }
	// Get loop mode
	FModuleLoopMode GetLoopMode() const { return m_State.GetLoopMode(); }

private:
	// Allocate module channels
	void AllocateChannels();
	// Free module channels
	void FreeChannels();

	// Reset the song state, sequencer and channels and start at an order
	void Start(int iStartOrder);
	// Start the next section or returns false and ends the song if there is none
	bool StartNextSection(FModuleFrame& rFrame);
	// Create a new loop detector while looping is disabled, else free it
	void ResetLoopDetector();

	// Returns a hash of the position and the pattern loop states or 0 if no pattern loop runs
	uint64 GetPatternLoopHash() const;
	// Returns true if a jump on a pattern delay row entered a played row
	bool IsPatternDelayJumpRepeated() const;
	// Process row (on tick == 0)
	bool ProcessRow();
	// Process effects (on tick > 0)
	void ProcessEffects();

private:
	FModuleSong const* m_pSong = nullptr;				// Current module
	FModuleState m_State;								// Current state
	FUniquePtr<FModuleSequencer> m_pSequencer;			// Shared by all channels
	FArray<FModuleChannel*> m_Channels;					// All channels
	FArray<FModuleVirtualChannel*> m_VirtualChannels;	// Mixed channels, owned by the channels or the sequencer
	FArray<int> m_ProcessOrder;							// Order to process rows and effects
	FDuration m_SectionTimeLimit;						// Section time limit, zero for none
	FUniquePtr<FModuleLoopDetector> m_LoopDetector;		// Only while looping is disabled
	bool m_bEndOfSong = false;							// True if end of song has been reached
};
