// ----------------------------------------------------------------
// File: mod_channel.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include "mod_virtualchannel.h"

// ----------------------------------------------------------------
// Class:		FModuleChannel
// Description:	Base class for tracker channels
// ----------------------------------------------------------------
class FModuleChannel : public FModuleVirtualChannel
{
public:
	// Initialize channel
	void Initialize(const FModuleSong* pModule, int iChannel);

	// Called every time a new pattern is played
	virtual void ResetPattern(FModuleState*) pure;
	// Called every time tick is == 0
	virtual void ProcessRow(FModuleState*, const FModuleNote&) pure;
	// Called every time tick is > 0
	virtual void ProcessEffects(FModuleState*) pure;
	// Returns the pattern loop start and count of the channel in one value, 0 when no loop runs
	virtual uint32 GetPatternLoopState() const { return 0; }

	// Returns true if the specified note is valid for the specified instrument
	F_INLINE bool IsValidNote(int iInstrument, int Note) const { return GetSong() != nullptr && GetSong()->IsValidNote(iInstrument, Note); }
	// Returns true if the specified index is a valid instrument
	F_INLINE bool IsValidInstrument(int iInstrument) const { return GetSong() != nullptr && GetSong()->IsValidInstrument(iInstrument); }
	// Returns true if the specified instrument and sample index is valid
	F_INLINE bool IsValidInstrumentSample(int iInstrument, int iSample) const { return GetSong() != nullptr && GetSong()->IsValidInstrumentSample(iInstrument, iSample); }

protected:
	FModuleNote m_Note;						// Current note
	int16 m_iLastInstrument = -1;			// Last instrument number
};
