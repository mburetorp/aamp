// ----------------------------------------------------------------
// File: mod_sequencer_st2.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_sequencer.h>
#include "mod_song_st2.h"

// ----------------------------------------------------------------
// Class:		FModuleSequencer_ST2
// Description:	Scream Tracker 2 sequencer
// ----------------------------------------------------------------
class FModuleSequencer_ST2 : public FModuleSequencer
{
public:
	FModuleSequencer_ST2(const FModuleSong* pSong, FModuleState* pState);
	~FModuleSequencer_ST2() = default;

	// Create a Scream Tracker 2 channel
	virtual FModuleChannel* CreateChannel() override;

	// Set starting order to iOrder
	virtual bool SetStartOrder(int iOrder) override;
	// Enter the next order after a pattern break
	virtual bool ResetRow() override;
	// Enter the next order at pattern end, returns false at song end
	virtual bool SetNextOrder() override;
	// Set the length of the tick
	virtual void ProcessVirtualChannels() override;

	// Set speed and tempo from a tempo byte
	void DoSetTempo(uint8 Tempo);
	// Set the order that plays after the pattern
	void DoPatternJump(int iOrder);
	// End the pattern after the row
	void DoPatternBreak();

	// Set the C2 rate of a sample loaded on the row
	void SetRowC2Frequency(uint16 C2Frequency) { m_RowC2Frequency = C2Frequency; }
	// Returns the C2 rate of the last sample loaded on the row
	uint16 GetRowC2Frequency() const { return m_RowC2Frequency; }
	// Returns the ticks per second of the last tick
	uint8 GetPlayedTickRate() const { return m_PlayedTickRate; }
	// Returns the song
	const FModuleSong_ST2* GetSong() const { return m_pSong; }

	// Returns the ticks per second of a tempo byte, at least 1
	static int GetTickRate(uint8 Tempo);

private:
	// Enter the next order, returns false at section end
	bool EnterNextOrder();

private:
	const FModuleSong_ST2* m_pSong;
	uint16 m_iNextOrder = 0;									// Order index that plays after the pattern
	uint16 m_iFirstOrder = 0;									// Order index a 99 goes back to
	uint16 m_RowC2Frequency = FModuleSong_ST2::C2_FREQUENCY;	// C2 rate of the last sample loaded on the row
	uint8 m_TickRate = 0;										// Ticks per second of the tick
	uint8 m_NextTickRate = 0;									// Ticks per second of the next tick
	uint8 m_PlayedTickRate = 0;									// Ticks per second of the last tick
	bool m_bChangePattern = false;								// Next row enters the next order
	bool m_bEnded = false;										// Song ends
};
