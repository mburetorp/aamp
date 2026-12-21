// ----------------------------------------------------------------
// File: mod_sequencer_mt.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_sequencer.h>
#include "mod_song_mt.h"

// ----------------------------------------------------------------
// Class:		FModuleSequencer_MT
// Description:	MultiTracker sequencer
// ----------------------------------------------------------------
class FModuleSequencer_MT : public FModuleSequencer
{
public:
	FModuleSequencer_MT(const FModuleSong* pSong, FModuleState* pState);
	~FModuleSequencer_MT() = default;

	// Create a MultiTracker channel
	virtual FModuleChannel* CreateChannel() override;

	// Set starting order to iOrder
	virtual bool SetStartOrder(int iOrder) override;
	// Finish the previous tick before starting a row
	virtual bool ResetRow() override;
	// Mark the last tick as pending
	virtual void ProcessVirtualChannels() override { m_bTickDue = true; }

	// Set speed below 20h and BPM from 20h
	void DoSetTempo(uint8 Param);
	// Jump to row 0 of an order after the row
	void DoPatternJump(int iOrder);
	// Break to a row in the next order
	void DoPatternBreak(int Row);
	// Delay the next row by nRows - 1 rows
	void DoPatternDelay(int nRows);
	// Retune the sample for the rest of the song
	void SetFineTune(int iInstrument, sint8 FineTune) { m_aFineTune[iInstrument] = FineTune; }

	// Returns the finetune of a sample number
	sint8 GetFineTune(int iInstrument) const { return m_aFineTune[iInstrument]; }
	// Returns the tick counter of the tick a row starts with, 0 for none
	uint8 GetRowTickCounter() const { return m_RowTickCounter; }
	// Returns the song
	const FModuleSong_MT* GetSong() const { return m_pSong; }

protected:
	// Restart tick timing for a repeated row
	virtual void ResetPatternDelayRow() override;

private:
	// Match row duration to the GUS timer
	void SetRowTiming();

private:
	const FModuleSong_MT* m_pSong;
	int32 m_PatternBreakRow = 0;							// Row the next order starts at after a break or jump on the row
	int32 m_PatternBreakOrder = -1;							// Order a jump on the row goes to, -1 for the next order
	uint16 m_Tempo = 125;									// GUS timer BPM set to 750 / speed
	uint8 m_Speed = 6;										// Speed of the last F command below 20h
	uint8 m_RowTickCounter = 0;								// Tick counter of the tick the row starts with, 0 for none
	sint8 m_aFineTune[FModuleSong_MT::MAX_SAMPLES + 1];		// Sample finetune set by E5x
	bool m_bSpeedTiming = true;								// Last F command set the row length in ticks
	bool m_bTickDue = false;								// Next row starts with a tick
	bool m_bPatternBreak = false;							// Break or jump on the row moves to another order
};
