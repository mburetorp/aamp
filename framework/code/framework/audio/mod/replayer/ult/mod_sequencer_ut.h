// ----------------------------------------------------------------
// File: mod_sequencer_ut.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_sequencer.h>
#include "mod_song_ut.h"

class FModuleChannel_UT;

// ----------------------------------------------------------------
// Class:		FModuleSequencer_UT
// Description:	Ultra Tracker sequencer
// ----------------------------------------------------------------
class FModuleSequencer_UT : public FModuleSequencer
{
public:
	static constexpr uint8 NO_BREAK = 0xFF;

public:
	FModuleSequencer_UT(const FModuleSong* pSong, FModuleState* pState);
	~FModuleSequencer_UT() = default;

	// Create an Ultra Tracker channel
	virtual FModuleChannel* CreateChannel() override;
	// Collect one virtual channel per song channel in index order
	virtual void CollectVirtualChannels(const FArray<FModuleChannel*>& Channels, FArray<FModuleVirtualChannel*>& rVirtualChannels) override;

	// Set starting order to iOrder
	virtual bool SetStartOrder(int iOrder) override;
	// Advance to the next order after a pattern break
	virtual bool ResetRow() override;
	// Move to the next order at the break row
	virtual bool SetNextOrder() override;
	// Send frequency, volume and pan to each voice
	virtual void ProcessVirtualChannels() override;

	// Set speed below 30h and BPM from 30h
	void DoSetSpeed(uint8 Param);
	// Break to a decimal row in the next order
	void DoPatternBreak(uint8 Param);
	// Restore defaults at speed 0
	void CheckSpeed();

	// Returns the speed
	uint8 GetSpeed() const { return m_Speed; }
	// Returns the song
	const FModuleSong_UT* GetSong() const { return m_pSong; }

private:
	// Set timer tempo from BPM
	void SetTimerTempo(uint8 Bpm);

private:
	const FModuleSong_UT* m_pSong;
	FArray<FModuleChannel_UT*> m_Channels;
	uint8 m_Speed = 6;
	uint8 m_BreakRow = NO_BREAK;					// Row of the next order after a break
};
