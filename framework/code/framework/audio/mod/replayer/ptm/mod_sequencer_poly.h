// ----------------------------------------------------------------
// File: mod_sequencer_poly.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_sequencer.h>
#include "mod_song_poly.h"

// ----------------------------------------------------------------
// Class:		FModuleSequencer_Poly
// Description:	PolyTracker sequencer
// ----------------------------------------------------------------
class FModuleSequencer_Poly : public FModuleSequencer
{
public:
	FModuleSequencer_Poly(const FModuleSong* pSong, FModuleState* pState);
	~FModuleSequencer_Poly() = default;

	// Create a PolyTracker channel
	virtual FModuleChannel* CreateChannel() override;

	// Set starting order to iOrder
	virtual bool SetStartOrder(int iOrder) override;
	// Apply the jump of the previous row
	virtual bool ResetRow() override;
	// Count down the delay and mark repeated rows
	virtual bool StepPatternDelay() override;
	// Send global volume to the GUS driver
	virtual void ProcessVirtualChannels() override { m_SentGlobalVolume = m_GlobalVolume; }
	// Returns the pattern loop row, count and whether it loops
	virtual uint32 GetPatternLoopState() const override;

	// Set speed up to 20h and BPM above it
	void DoSetSpeed(uint8 Param);
	// Jump to the start of an order after this row
	void DoPositionJump(uint8 iOrder);
	// Break to the next order unless already on the last row
	void DoPatternBreak(uint8 Row, int PlayingRow);
	// Set the loop start for 0 or repeat the loop
	void DoPatternLoop(uint8 Count, int PlayingRow);
	// Ignore pattern delay on repeated rows
	void DoPatternDelay(uint8 nRows);
	// Set global volume
	void DoGlobalVolume(uint8 Param) { m_GlobalVolume = FMin(Param, uint8(64)); }

	// Returns true if the global volume changed during the tick
	bool IsGlobalVolumeChanged() const { return m_GlobalVolume != m_SentGlobalVolume; }
	// Returns the global volume (0 - 64)
	int GetGlobalVolume() const { return m_GlobalVolume; }
	// Returns the song
	const FModuleSong_Poly* GetSong() const { return m_pSong; }

private:
	// Replace any earlier jump on this row
	void SetJump(int iOrder, int Row, bool bLoop);
	// Returns the order PolyTracker is at during a row, the next order on the last row
	int GetPlayingOrder(int PlayingRow) const;

private:
	const FModuleSong_Poly* m_pSong;
	int32 m_JumpOrder = -1;				// Order the next row jumps to, -1 for none
	int32 m_JumpRow = 0;				// Row the next row jumps to
	int32 m_LoopRow = 0;				// Row a pattern loop goes back to
	uint8 m_LoopCount = 0;				// Loop count retained after the loop
	uint8 m_GlobalVolume = 64;			// 0 - 64
	uint8 m_SentGlobalVolume = 64;		// Global volume of the last tick
	bool m_bJumpLoop = false;			// Jump is a pattern loop
	bool m_bLoop = false;				// Pattern loop counts down
	bool m_bRepeatingRow = false;		// Row repeats for a pattern delay
};
