// ----------------------------------------------------------------
// File: mod_sequencer_pt.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_sequencer.h>
#include "mod_song_pt.h"

// ----------------------------------------------------------------
// Class:		FModuleSequencer_PT
// Description:	Protracker sequencer
// ----------------------------------------------------------------
class FModuleSequencer_PT : public FModuleSequencer
{
public:
	FModuleSequencer_PT(const FModuleSong* pSong, FModuleState* pState);
	~FModuleSequencer_PT() = default;

	// Create a Protracker channel
	virtual FModuleChannel* CreateChannel() override;
	// Apply pending breaks or jumps unless a pattern loop takes priority
	virtual bool ResetRow() override;
	// Returns the shared pattern loop state or 0 outside a loop
	virtual uint32 GetPatternLoopState() const override;

	// Jump to an order after the current row
	void SetPatternJump(int iOrder);
	// Break to a row of the next order after the current row
	void SetPatternBreak(int Row);
	// Jump back to a row of the pattern after the current row
	void SetPatternRepeatPos(int Row) { m_PatternRepeatPos = Row; }
	// Set the start of the shared loop or jump back to it after the current row
	void DoSharedPatternLoop(int Count);
	// Repeat the current row a number of times after it has played
	void SetPatternDelay(int Delay) { m_PatternDelay = Delay; m_bPatternDelayRow = Delay > 0; }

	// Returns the song
	const FModuleSong_PT* GetSong() const { return m_pSong; }

private:
	const FModuleSong_PT* m_pSong;
	int32 m_PatternBreakRow = 0;		// Row the next order starts at after a break or jump on the current row
	int32 m_PatternBreakOrder = -1;		// Order a jump on the current row goes to, -1 for the next order
	int32 m_PatternRepeatPos = -1;		// Row a pattern loop on the current row jumps back to, -1 for none
	int32 m_SharedLoopRow = 0;			// First row of the shared loop
	int32 m_SharedLoopOrder = 0;		// Order of the shared loop
	int32 m_SharedLoopCount = 0;		// Remaining repeats of the shared loop, 0 for none
	bool m_bSharedLoopJump = false;		// Shared loop jumps back after the current row
	bool m_bPatternBreak = false;		// Used both for break and jump
	bool m_bPatternDelayRow = false;	// Current row has a pattern delay
};
