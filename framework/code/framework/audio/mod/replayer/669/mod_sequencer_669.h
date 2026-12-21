// ----------------------------------------------------------------
// File: mod_sequencer_669.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_sequencer.h>
#include "mod_song_669.h"

// ----------------------------------------------------------------
// Class:		FModuleSequencer_669
// Description:	Composer 669 sequencer
// ----------------------------------------------------------------
class FModuleSequencer_669 : public FModuleSequencer
{
public:
	FModuleSequencer_669(const FModuleSong* pSong, FModuleState* pState);
	~FModuleSequencer_669() = default;

	// Create a Composer 669 channel
	virtual FModuleChannel* CreateChannel() override;
	// Set starting order to iOrder
	virtual bool SetStartOrder(int iOrder) override;
	// Set speed from the pattern tempo
	virtual void ResetPattern() override;

	// Set speed until the next order
	void DoSetTempo(uint8 Param);

	// Returns the song
	const FModuleSong_669* GetSong() const { return m_pSong; }

private:
	const FModuleSong_669* m_pSong;
};
