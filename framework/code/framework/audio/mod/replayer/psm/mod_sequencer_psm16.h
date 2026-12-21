// ----------------------------------------------------------------
// File: mod_sequencer_psm16.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_sequencer.h>
#include "mod_song_psm16.h"

// ----------------------------------------------------------------
// Class:		FModuleSequencer_PSM16
// Description:	MASI LPR sequencer
// ----------------------------------------------------------------
class FModuleSequencer_PSM16 : public FModuleSequencer
{
	// Row flow change after the row
	enum
	{
		BREAK_NONE,
		BREAK_LOOP,						// Pattern loop jump
		BREAK_NEXT_ORDER,				// Pattern break or jump
		BREAK_LOAD_ORDER,				// Song start
	};

public:
	FModuleSequencer_PSM16(const FModuleSong* pSong, FModuleState* pState);
	~FModuleSequencer_PSM16() = default;

	// Create a MASI PSM16 channel
	virtual FModuleChannel* CreateChannel() override;
	// Apply song panning to each channel
	virtual void CollectVirtualChannels(const FArray<FModuleChannel*>& Channels, FArray<FModuleVirtualChannel*>& rVirtualChannels) override;

	// Set starting order to iOrder
	virtual bool SetStartOrder(int iOrder) override;
	// Read the first section row without advancing
	virtual bool ResetRow() override;
	// Advance the delay, returns true if the row repeats
	virtual bool StepPatternDelay() override;
	// Returns false when the song has ended, else the row past the pattern end is read as an empty row
	virtual bool SetNextOrder() override;
	// Returns the global pattern loop in one value
	virtual uint32 GetPatternLoopState() const override;

	// Set speed if nonzero
	void DoSetSpeed(int Speed);
	// Set tempo (BPM)
	void DoSetTempo(int Tempo);
	// Jump to an order after the row
	void DoPatternJump(int iOrder);
	// Break to a row in the next order
	void DoPatternBreak(int Row);
	// Set the loop row or jump back to it
	void DoPatternLoop(int Count);
	// Repeat the effects of the row
	void DoPatternDelay(int Delay);

	// Returns the song
	const FModuleSong_PSM16* GetSong() const { return m_pSong; }

private:
	// Load the pattern at the break row, returns false at section end
	bool EnterOrder();

private:
	const FModuleSong_PSM16* m_pSong;
	uint16 m_iOrder = 0;				// Order index
	uint16 m_CurLine = 0;				// Row
	uint16 m_NumLines = 0;				// Rows of the pattern
	uint16 m_BreakRow = 0;				// Row the next order starts at
	uint16 m_LoopLine = 0;				// Row a pattern loop jumps to, global
	uint8 m_LoopCount = 0;				// Pattern loop jumps left, global
	uint8 m_PatternDelay = 0;			// Rows the pattern delay repeats
	uint8 m_PatternDelaySet = 0;		// Pattern delay set on the row
	uint8 m_BreakFlag = BREAK_NONE;
	bool m_bFirstRow = false;			// Row of the first order is read next
	bool m_bOrderWrapped = false;		// True if the order index went back to 0 at the wrap order
	bool m_bEnded = false;				// Song ends
};
