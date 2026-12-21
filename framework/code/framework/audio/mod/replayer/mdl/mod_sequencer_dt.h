// ----------------------------------------------------------------
// File: mod_sequencer_dt.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_sequencer.h>
#include "mod_song_dt.h"

class FModuleChannel_DT;

// ----------------------------------------------------------------
// Class:		FModuleSequencer_DT
// Description:	Digitrakker sequencer
// ----------------------------------------------------------------
class FModuleSequencer_DT : public FModuleSequencer
{
public:
	FModuleSequencer_DT(const FModuleSong* pSong, FModuleState* pState);
	~FModuleSequencer_DT() = default;

	// Create a Digitrakker channel
	virtual FModuleChannel* CreateChannel() override;
	// Collect one virtual channel per song channel in index order
	virtual void CollectVirtualChannels(const FArray<FModuleChannel*>& Channels, FArray<FModuleVirtualChannel*>& rVirtualChannels) override;

	// Set starting order to iOrder
	virtual bool SetStartOrder(int iOrder) override;
	// Advance past the current row
	virtual bool ResetRow() override;
	// Count down the delay and mark repeated rows
	virtual bool StepPatternDelay() override;
	// Move to the next order
	virtual bool SetNextOrder() override;
	// Update envelopes and GUS voices for all channels
	virtual void ProcessVirtualChannels() override;

	// Set speed
	void DoSetSpeed(uint8 Speed);
	// Set BPM and stop the song below 3 BPM
	void DoSetTempo(uint8 Tempo);
	// Jump to an order after the row
	void DoPositionJump(uint8 iOrder);
	// Break to a decimal row in the next order
	void DoPatternBreak(uint8 Param);
	// Jump back to the loop start
	void DoPatternLoop(uint16 LoopRow);
	// Repeat the current row
	void DoPatternDelay(uint8 nRows) { m_PatternDelay = nRows; }
	// Set the main volume, 1 - 255
	void SetMainVolume(uint8 Volume) { m_MainVolume = Volume; }
	// Set the vibrato wave of every channel
	void SetVibratoWave(uint8 Wave) { m_VibratoWave = Wave; }
	// Set the tremolo wave of every channel
	void SetTremoloWave(uint8 Wave) { m_TremoloWave = Wave; }
	// Set channel pan (0 - 127) without changing the mute state
	void SetPan(int iChannel, uint8 Pan) { m_aPans[iChannel] = uint8((m_aPans[iChannel] & FModuleSong_DT::PAN_OFF) | (Pan & 0x7F)); }
	// Set channel pan from the instrument
	void SetInstrumentPan(int iChannel, uint8 Pan) { m_aPans[iChannel] = uint8((m_aPans[iChannel] & FModuleSong_DT::PAN_OFF) | Pan); }

	// Returns true if a row repeats for a pattern delay
	bool IsRepeatingRow() const { return m_bRepeatingRow; }
	// Returns the speed as Digitrakker keeps it, 0 for 256 ticks
	uint8 GetSpeed() const { return m_Speed; }
	// Returns the main volume (0 - 255)
	uint8 GetMainVolume() const { return m_MainVolume; }
	// Returns the vibrato wave, 0 sine, 1 ramp and 2 or 3 square
	uint8 GetVibratoWave() const { return m_VibratoWave; }
	// Returns the tremolo wave
	uint8 GetTremoloWave() const { return m_TremoloWave; }
	// Returns the pan of a channel (0 - 127), with PAN_OFF for a channel that is off
	uint8 GetPan(int iChannel) const { return m_aPans[iChannel]; }
	// Returns the row the next row moves on from
	int GetRowVariable() const { return m_RowVariable; }
	// Returns the song
	const FModuleSong_DT* GetSong() const { return m_pSong; }

private:
	// Set timer tempo from BPM
	void SetTimerTempo(uint8 Tempo);
	// Set playback speed or 0 when stopped
	void ApplySpeed();

private:
	const FModuleSong_DT* m_pSong;
	FArray<FModuleChannel_DT*> m_Channels;			// Channels in the order the driver runs them
	int32 m_RowVariable = 0;						// Row the next row moves on from
	int32 m_iDigitrakkerOrder = 0;					// Order Digitrakker is at, the one before the target after a jump
	uint8 m_BreakRow = 0;							// Row of the next order
	uint8 m_Speed = 6;								// Speed byte, where 0 plays 256 ticks
	uint8 m_MainVolume = 255;
	uint8 m_VibratoWave = 0;
	uint8 m_TremoloWave = 0;
	uint8 m_aPans[FModuleSong_DT::MAX_CHANNELS] = {};
	bool m_bRowRead = false;						// Row was read
	bool m_bRowAdvance = true;						// Next row moves on, else it goes to row 0
	bool m_bStopped = false;						// BPM is below 3 and the timer never ticks
	bool m_bJump = false;							// True if a jump set the order
	bool m_bRepeatingRow = false;					// Row repeats for a pattern delay
};
