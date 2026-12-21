// ----------------------------------------------------------------
// File: mod_sequencer_st3.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_sequencer.h>
#include "mod_song_st3.h"

// ----------------------------------------------------------------
// Class:		FModuleSequencer_ST3
// Description:	Scream Tracker 3 sequencer
// ----------------------------------------------------------------
class FModuleSequencer_ST3 : public FModuleSequencer
{
public:
	FModuleSequencer_ST3(const FModuleSong* pSong, FModuleState* pState);
	~FModuleSequencer_ST3() = default;

	// Create a Scream Tracker 3 channel
	virtual FModuleChannel* CreateChannel() override;
	// Collect channel indices in process order
	virtual void CollectProcessOrder(int nChannels, FArray<int>& rProcessOrder) override;

	// Set starting order to iOrder
	virtual bool SetStartOrder(int iOrder) override;
	// Reset the pattern loop
	virtual void ResetPattern() override;
	// Drop a break on a row that repeats
	virtual bool ResetRow() override;
	// Move to the next order that plays a pattern
	virtual bool SetNextOrder() override;
	// Returns the global pattern loop and the break it defers in one value
	virtual uint32 GetPatternLoopState() const override;

	// Set global volume without applying it to playing voices
	void SetGlobalVolume(int GlobalVolume);
	// Jump to an order after the current row, keeping the row of a break
	void SetPatternJump(int iOrder);
	// Break to a row of the next order, deferred to the end of a pattern loop
	void SetPatternBreak(int Row);
	// Apply only the first pattern delay on a row
	void SetPatternDelay(int Delay);

	// Apply pattern loop (SBx)
	void DoPatternRepeat(int Count);

	// Returns the global volume (0 - 64)
	int GetGlobalVolume() const;
	// Returns the song
	const FModuleSong_ST3* GetSong() const { return m_pSong; }

private:
	// Mark the row as a pattern delay repeat
	virtual void ResetPatternDelayRow() override;

	// Returns the first order from iOrder that plays a pattern
	int FindOrder(int iOrder, bool bWrap) const;

private:
	const FModuleSong_ST3* m_pSong;
	int32 m_PatternBreakRow = 0;		// Row the next order starts at after a break on the current row
	int32 m_PatternBreakOrder = -1;		// Order a jump on the current row goes to, -1 for the next order
	int32 m_PatternRepeatPos = -1;		// Row a pattern loop on the current row jumps back to, -1 for none
	bool m_bPatternBreak = false;		// Used both for break and jump
	bool m_bPatternBreakWrapped = false;	// True if a break or jump went past the end of the order list

	// Pattern loop is global in ST3
	int32 m_PatternLoopStart = 0;
	int32 m_PatternLoopCount = -1;
	int32 m_DeferredPatternBreak = -1;
	bool m_bPatternDelayRow = false;
};
