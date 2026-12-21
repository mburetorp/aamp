// ----------------------------------------------------------------
// File: mod_sequencer.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/base/types/uniqueptr.h>
#include "mod.h"

class FModuleChannel;
class FModuleVirtualChannel;
class FModuleState;

// ----------------------------------------------------------------
// Class:		FModuleSequencer
// Description:	Base class for tracker sequencers
// ----------------------------------------------------------------
class FModuleSequencer
{
	F_DELETE_COPY_MOVE_ASSIGN(FModuleSequencer);

public:
	explicit FModuleSequencer(FModuleState* pState);
	virtual ~FModuleSequencer() = default;

	// Create the tracker sequencer
	static FUniquePtr<FModuleSequencer> Create(const FModuleSong* pSong, FModuleState* pState);

	// Create a channel of the emulated tracker
	virtual FModuleChannel* CreateChannel() pure;
	// Collect virtual channels in index order
	virtual void CollectVirtualChannels(const FArray<FModuleChannel*>& Channels, FArray<FModuleVirtualChannel*>& rVirtualChannels);
	// Collect channel indices in playback order
	virtual void CollectProcessOrder(int nChannels, FArray<int>& rProcessOrder);

	// Set starting order to iOrder
	virtual bool SetStartOrder(int iOrder);
	// Prepare for a new pattern
	virtual void ResetPattern() { }
	// Process tick 0 before channels read the row
	virtual void ProcessRow() { }
	// Apply pending jumps, returns true if the position changed
	virtual bool ResetRow() { return false; }
	// Advance the delay, returns true if the row repeats
	virtual bool StepPatternDelay();
	// Advance at pattern end, returns false at song end
	virtual bool SetNextOrder();
	// Update virtual channels before applying mixer changes
	virtual void ProcessVirtualChannels() { }
	// Returns the shared pattern loop state or 0 outside a loop
	virtual uint32 GetPatternLoopState() const { return 0; }

protected:
	// Handle tick 0 when a pattern delay repeats the current row
	virtual void ResetPatternDelayRow() { }

protected:
	FModuleState* m_pState;
	int32 m_PatternDelay = 0;			// Remaining row repeats for pattern delay
};
