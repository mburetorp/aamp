// ----------------------------------------------------------------
// File: mod_sequencer_ft2.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_sequencer.h>
#include "mod_song_ft2.h"

class FModuleChannel_FT2;

// ----------------------------------------------------------------
// Class:		FModuleSequencer_FT2
// Description:	Fast Tracker II song flow
// ----------------------------------------------------------------
class FModuleSequencer_FT2 : public FModuleSequencer
{
public:
	FModuleSequencer_FT2(const FModuleSong* pSong, FModuleState* pState);
	~FModuleSequencer_FT2() = default;

	// Creates a Fast Tracker II channel
	virtual FModuleChannel* CreateChannel() override;
	// Collect one virtual channel per song channel in index order
	virtual void CollectVirtualChannels(const FArray<FModuleChannel*>& Channels, FArray<FModuleVirtualChannel*>& rVirtualChannels) override;

	// Starts a new order at the shared break row and drops a repeat on a row that breaks
	virtual bool ResetRow() override;
	// Starts the next order at the shared break row
	virtual bool SetNextOrder() override;
	// Latches the global volume of each channel that sends the volume to the mixer on this tick
	virtual void ProcessVirtualChannels() override;

	// Set global volume (0 - 64)
	void SetGlobalVolume(int GlobalVolume);
	// Jump to an order after the current row
	void SetPatternJump(int iOrder);
	// Break to a row of the next order after the current row
	void SetPatternBreak(int Row);
	// Jump back to a row of the pattern after the current row
	void SetPatternRepeatPos(int Row);
	// Repeat the current row a number of times after it has played
	void SetPatternDelay(int Delay) { m_PatternDelay = Delay; }

	// Returns the song
	const FModuleSong_FT2* GetSong() const { return m_pSong; }

private:
	// Applies the break, jump or repeat of a pattern delay row after the first pass
	virtual void ResetPatternDelayRow() override;

private:
	const FModuleSong_FT2* m_pSong;
	FArray<FModuleChannel_FT2*> m_Channels;
	int m_BreakPos = 0;						// Row that E6x, Bxx and Dxx share, used and cleared by the next order change
	int m_PatternBreakOrder = -1;			// Order a jump on the current row goes to, -1 for the next order
	int m_PatternRepeatPos = -1;			// Row a pattern loop on the current row jumps back to, -1 for none
	bool m_bPatternBreak = false;			// Used both for break and jump
	bool m_bGlobalVolumeChanged = false;	// Gxx or Hxx set the global volume on this tick
};
