// ----------------------------------------------------------------
// File: mod_sequencer_it.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_replayer.h>
#include <framework/audio/mod/replayer/mod_sequencer.h>
#include "mod_song_it.h"

class FModuleChannel_IT;
class FModuleVirtualChannel_IT;

// ----------------------------------------------------------------
// Class:		FModuleSequencer_IT
// Description:	Impulse Tracker sequencer
// ----------------------------------------------------------------
class FModuleSequencer_IT : public FModuleSequencer
{
public:
	static constexpr int MAX_PATTERNS				= 200;				// Number of patterns, orders from 200 and up are the separator and the song end 0xFF
	static constexpr int ORDER_SEPARATOR			= 0xFE;				// Skip section separators (+++) during playback
	static constexpr int MIDI_CONFIGURATION_SIZE	= (9+16+128) * 32;	// Size of the MIDI configuration, 9 commands, 16 SFx macros and 128 Zxx macros of 32 characters each
	static constexpr int MIDI_COMMAND_START			= 0x000;			// Offset of the start command in the MIDI configuration, sent when the song starts
	static constexpr int MIDI_COMMAND_TICK			= 0x040;			// Offset of the tick command in the MIDI configuration, sent at the start of every tick
	static constexpr int MIDI_MACRO_SFX				= 0x120;			// Offset of the 16 SFx macros in the MIDI configuration
	static constexpr int MIDI_MACRO_ZXX				= 0x320;			// Offset of the 128 Zxx macros in the MIDI configuration
	static constexpr int MIX_FREQUENCY				= 48000;			// Mix rate that the mix position follows

public:
	FModuleSequencer_IT(const FModuleSong* pSong, FModuleState* pState);
	~FModuleSequencer_IT();

	// Create an Impulse Tracker host channel
	virtual FModuleChannel* CreateChannel() override;
	// Collect the slave channels for mixing
	virtual void CollectVirtualChannels(const FArray<FModuleChannel*>& Channels, FArray<FModuleVirtualChannel*>& rVirtualChannels) override;

	// Set starting order to iOrder
	virtual bool SetStartOrder(int iOrder) override;
	// Advance playback and update note memory after jumps
	virtual bool ResetRow() override;
	// Return false to signal the end of the song
	virtual bool SetNextOrder() override;
	// Advance slave channels by one tick
	virtual void ProcessVirtualChannels() override;

	// Set global volume (0 - 128)
	void SetGlobalVolume(int GlobalVolume);
	// Jump to the requested order after this row
	void SetPatternJump(int iOrder);
	// Break to the next order unless a pattern loop takes priority
	void SetPatternBreak(int Row);
	// Jump back to the loop row after this row
	void SetPatternRepeatPos(int Row);
	// Apply only the first pattern delay on the row
	void SetPatternDelay(int Delay);

	// Add ticks to the current row
	void AddExtraTicks(int nTicks) { m_pState->AddExtraTicks(nTicks); }
	// Process a MIDI filter macro with optional host and slave channels
	void SendMIDIMacro(const FModuleChannel_IT* pHost, FModuleVirtualChannel_IT* pSlave, int Input);
	// Returns the next value of the IT random generator, Random in IT
	uint8 GenerateRandom();

	// Set filter cutoff (0) or resonance (1) from 0 to 127
	void SetFilter(const FModuleChannel_IT* pHost, FModuleVirtualChannel_IT* pSlave, int Type, int Value);
	// Remember the slave for envelope carry
	void SetLastSlave(const FModuleVirtualChannel_IT* pSlave) { m_pLastSlave = pSlave; }
	// Set ticks per row
	void SetSpeed(int Speed) { m_pState->SetSpeed(Speed); }
	// Set tempo (BPM)
	void SetTempo(int Tempo) { m_pState->SetTempo(Tempo); }

	// Returns true if the notes play instruments
	bool IsInstrumentMode() const;
	// Returns the number of slave channels
	int GetNumSlaves() const { return m_Slaves.GetNum(); }
	// Returns the row that plays, also during the repeats of a pattern delay
	uint16 GetCurrentRow() const { return m_CurrentRow; }
	// Returns the global volume (0 - 128)
	uint8 GetGlobalVolume() const { return m_GlobalVolume; }
	// Returns the tempo (BPM)
	int GetTempo() const { return m_pState->GetTempo(); }
	// Returns cutoff for indices 0 - 63 or resonance for 64 - 127
	uint8 GetFilterParameter(int iParameter) const { return m_aFilterParameters[iParameter]; }
	// Returns the song
	const FModuleSong_IT* GetSong() const { return m_pSong; }
	// Returns a slave channel
	FModuleVirtualChannel_IT* GetSlave(int iSlave) const { return m_Slaves[iSlave].GetPtr(); }
	// Returns the slave of the last new note that the envelopes with carry continue from
	const FModuleVirtualChannel_IT* GetLastSlave() const { return m_pLastSlave; }

private:
	// Returns the first playable order from iOrder or -1 if none is found
	int FindOrder(int iOrder, bool bWrap = true) const;
	// Update note memory from earlier rows in the pattern
	void SkipToRow();
	// Process one MIDI byte for filter changes and resets
	void SendMIDIByte(const FModuleChannel_IT* pHost, FModuleVirtualChannel_IT* pSlave, uint8 Data);
	// Disable all host filters
	void ResetFilters();
	// Use the default IT2 MIDI configuration
	void SetDefaultMIDIConfiguration();

private:
	const FModuleSong_IT* m_pSong;
	FArray<FModuleChannel_IT*> m_Hosts;									// Host channels in index order, owned by the replayer
	FArray<FUniquePtr<FModuleVirtualChannel_IT>> m_Slaves;				// Slave channels
	const FModuleVirtualChannel_IT* m_pLastSlave = nullptr;				// Slave of the last new note of the same instrument

	uint16 m_ProcessOrder = 0xFFFF;										// Order of the current row
	uint16 m_ProcessRow = 0xFFFE;										// Current row, 0xFFFE moves to the next order
	uint16 m_CurrentRow = 0;											// Row that plays
	uint16 m_BreakRow = 0;												// Row the next order starts at
	uint16 m_NumberOfRows = 0;											// Rows of the pattern read by the last SkipToRow
	uint16 m_DecodeExpectedPattern = 0xFFFE;							// Pattern of the last row read
	uint16 m_DecodeExpectedRow = 0xFFFE;								// Last row read
	uint16 m_RandomSeed1 = 0x1234;										// First seed of the random generator of IT
	uint16 m_RandomSeed2 = 0x5678;										// Second seed of the random generator of IT
	uint8 m_GlobalVolume;												// Global volume (0 - 128)
	uint8 m_aFilterParameters[2 * F_MOD_MAX_CHANNELS];					// Cutoff and resonance of the host channels
	uint8 m_LastMIDIByte = 0xFF;										// Suppress repeated status bytes
	uint8 m_MIDIInterpretState = 0;										// Bytes of a filter command received
	uint8 m_MIDIInterpretType = 0;										// Type of the filter command, 0 for cutoff and 1 for resonance
	char m_aMIDIConfiguration[MIDI_CONFIGURATION_SIZE];					// Commands and macros of the MIDI configuration as text
	bool m_bPatternLooping = false;										// Pattern loop on the row jumps back
	bool m_bRowDelayOn = false;											// Pattern delay on the row set the repeats
	bool m_bEndOfSong = false;											// Set by ResetRow for SetNextOrder
};
