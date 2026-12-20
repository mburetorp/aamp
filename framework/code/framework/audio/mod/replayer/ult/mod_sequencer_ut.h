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
// Description:	Following the replayer of Ultra Tracker 1.6
// ----------------------------------------------------------------
class FModuleSequencer_UT : public FModuleSequencer
{
public:
	static constexpr uint8 NO_BREAK = 0xFF;

public:
	FModuleSequencer_UT(const FModuleSong* pSong, FModuleState* pState);
	~FModuleSequencer_UT() = default;

	// Creates an Ultra Tracker channel
	virtual FModuleChannel* CreateChannel() override;
	// Collect one virtual channel per song channel in index order
	virtual void CollectVirtualChannels(const FArray<FModuleChannel*>& Channels, FArray<FModuleVirtualChannel*>& rVirtualChannels) override;

	// Starts the song at speed 6 and 125 BPM
	virtual bool SetStartOrder(int iOrder) override;
	// Moves to the next order after a row with a break
	virtual bool ResetRow() override;
	// Moves to the next order at the break row
	virtual bool SetNextOrder() override;
	// Sends the frequency, the volume and the pan of every channel to the voice of the channel
	virtual void ProcessVirtualChannels() override;

	// Effect: Sets the speed below 30h and the BPM from 30h
	void DoSetSpeed(uint8 Param);
	// Effect: Breaks to a row given in decimal of the next order after the row
	void DoPatternBreak(uint8 Param);
	// Speed 0 sets speed 6 and 125 BPM
	void CheckSpeed();

	// Returns the speed
	uint8 GetSpeed() const { return m_Speed; }
	// Returns the song
	const FModuleSong_UT* GetSong() const { return m_pSong; }

private:
	// Sets the tempo of the GUS timer for a BPM
	void SetTimerTempo(uint8 Bpm);

private:
	const FModuleSong_UT* m_pSong;
	FArray<FModuleChannel_UT*> m_Channels;
	uint8 m_Speed = 6;
	uint8 m_BreakRow = NO_BREAK;					// Row of the next order after a break
};
