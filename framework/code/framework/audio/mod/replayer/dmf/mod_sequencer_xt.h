// ----------------------------------------------------------------
// File: mod_sequencer_xt.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_sequencer.h>
#include "mod_song_xt.h"

class FModuleChannel_XT;

// ----------------------------------------------------------------
// Class:		FModuleSequencer_XT
// Description:	X-Tracker sequencer
// ----------------------------------------------------------------
class FModuleSequencer_XT : public FModuleSequencer
{
	static constexpr auto MAX_TRACKS	= FModuleSong_XT::MAX_TRACKS;

public:
	// Effects of the global track
	enum
	{
		GLOBAL_TICK_FRAME_SPEED			= 1,
		GLOBAL_BPM						= 2,
		GLOBAL_BEAT						= 3,
		GLOBAL_ROW_DELAY				= 4,
		GLOBAL_FLAG						= 5,
		GLOBAL_SPEED_UP					= 6,
		GLOBAL_SPEED_DOWN				= 7,
	};

	// States of the GUS voices
	enum
	{
		VOICE_FREE,
		VOICE_FADING,
		VOICE_ACTIVE,
	};

public:
	FModuleSequencer_XT(const FModuleSong* pSong, FModuleState* pState);
	~FModuleSequencer_XT() = default;

	// Create an X-Tracker channel
	virtual FModuleChannel* CreateChannel() override;
	// Collect one virtual channel per song channel in index order
	virtual void CollectVirtualChannels(const FArray<FModuleChannel*>& Channels, FArray<FModuleVirtualChannel*>& rVirtualChannels) override;

	// Set starting order to iOrder
	virtual bool SetStartOrder(int iOrder) override;
	// Adjust tempo to the pattern beat
	virtual void ResetPattern() override;
	// Run the global row track
	virtual void ProcessRow() override;
	// Jump to the loop start after the last loop order
	virtual bool SetNextOrder() override;
	// Update the voice for each track
	virtual void ProcessVirtualChannels() override;

	// Returns a GUS voice for a start, the first free one or else the first that fades, -1 for none
	int AllocateVoice();
	// Fade out a GUS voice for release after the tick
	void FreeVoice(int iVoice) { m_aVoiceStates[iVoice] = VOICE_FADING; }
	// Set the frequency control of a GUS voice
	void SetVoiceFrequency(int iVoice, uint16 Frequency) { m_aVoiceFrequencies[iVoice] = Frequency; }
	// Returns the frequency setting of a GUS voice
	uint16 GetVoiceFrequency(int iVoice) const { return m_aVoiceFrequencies[iVoice]; }
	// Set GUS pan (-1 for a track without a voice)
	void SetVoicePan(int iVoice, uint8 Pan);
	// Returns the pan of a GUS voice (0 - 15)
	uint8 GetVoicePan(int iVoice) const { return m_aVoicePans[iVoice]; }

	// Returns the shift of the effect steps, where a row has 1 << shift ticks after the first
	uint8 GetShift() const { return m_Shift; }
	// Returns the tracks of the pattern playing
	int GetNumTracks() const;
	// Returns the song
	const FModuleSong_XT* GetSong() const { return m_pSong; }

private:
	// Set the tick frame speed and clear the BPM
	void SetTickFrameSpeed(int Speed);
	// Set tempo in beats per minute
	void SetBpm(int Bpm);
	// Set row timing from the tick frame speed
	void SetTimer(int Speed);

private:
	const FModuleSong_XT* m_pSong;
	FArray<FModuleChannel_XT*> m_Channels;
	int32 m_TickFrameSpeed = 0;						// Rows play at this / 4 Hz
	int32 m_Bpm = 0;								// 0 when the tick frame speed sets the tempo
	int32 m_nVoices = 0;							// GUS voice for each track and at least 14
	uint16 m_aVoiceFrequencies[MAX_TRACKS] = {};	// Frequency control of each GUS voice
	uint8 m_aVoicePans[MAX_TRACKS] = {};			// Pan of each GUS voice (0 - 15)
	uint8 m_aVoiceStates[MAX_TRACKS] = {};			// VOICE_FREE, VOICE_FADING or VOICE_ACTIVE
	uint8 m_Beat = 0;								// Ticks per beat in the high nibble
	uint8 m_Shift = 0;								// Row has 1 << shift ticks after the first
};
