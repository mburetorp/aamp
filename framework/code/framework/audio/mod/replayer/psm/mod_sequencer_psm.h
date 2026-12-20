// ----------------------------------------------------------------
// File: mod_sequencer_psm.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_sequencer.h>
#include "mod_song_psm.h"

class FModuleChannel_PSM;

// ----------------------------------------------------------------
// Class:		FModuleSequencer_PSM
// Description:	Following MASI Line Processing Routines v3.50 (MLPR)
// ----------------------------------------------------------------
class FModuleSequencer_PSM : public FModuleSequencer
{
	// Row flow change after the row
	enum
	{
		BREAK_NONE,
		BREAK_LOOP,											// Pattern loop jump
		BREAK_PATTERN,										// Pattern break
	};

public:
	static constexpr auto MAX_CHANNELS		= FModuleSong_PSM::MAX_CHANNELS;
	static constexpr int MAX_VOICES			= 32;
	static constexpr int MAX_SCRIPT_OPS		= 65536;
	static constexpr uint8 NO_VOICE			= 0xFF;
	static constexpr uint8 NO_VOLUME		= 0xFF;
	static constexpr uint8 MASTER_VOLUME	= 0xFF;

	// Channel flags set by the script
	enum
	{
		CHANNEL_FLAG_NO_VOLUME				= F_BIT(0),		// Volume is never sent
		CHANNEL_FLAG_SURROUND				= F_BIT(1),
		CHANNEL_FLAG_CENTRE					= F_BIT(2),
	};

	// Voice flags of the Sound Blaster driver
	enum
	{
		VOICE_FLAG_PLAYING					= F_BIT(0),
		VOICE_FLAG_SURROUND					= F_BIT(2),
		VOICE_FLAG_CENTRE					= F_BIT(3),
	};

	// Sound Blaster driver voice
	struct LVoice
	{
		uint32 m_Rate = 0;									// Hz
		uint32 m_Position = 0;								// Sample position the voice started at
		uint32 m_nStarts = 0;								// Counts the starts and restarts
		uint16 m_iSample = 0;
		uint8 m_Volume = 0;									// 0 - 127
		uint8 m_MasterVolume = 0;
		uint8 m_Panning = 0;
		uint8 m_Flags = 0;
		bool m_bInUse = false;
	};

	// Channel fields that the script sets
	struct LChannelSetup
	{
		uint8 m_Flags = 0;
		uint8 m_Panning = 0;								// Signed, 81h is left, 0 is the centre and 7Fh is right
		uint8 m_Volume = 0xFF;
	};

public:
	FModuleSequencer_PSM(const FModuleSong* pSong, FModuleState* pState);
	~FModuleSequencer_PSM() = default;

	// Creates a MASI channel
	virtual FModuleChannel* CreateChannel() override;
	// Collect one virtual channel per song channel in index order
	virtual void CollectVirtualChannels(const FArray<FModuleChannel*>& Channels, FArray<FModuleVirtualChannel*>& rVirtualChannels) override;

	// Runs the script of the sub song of the order up to the first play op and goes on at the order from there
	virtual bool SetStartOrder(int iOrder) override;
	// First row of a section is read without a step
	virtual bool ResetRow() override;
	// Steps the row on tick 0 the way MLPR does. Returns true if the row is not read, which is a repeated row or the end of the section
	virtual bool StepPatternDelay() override;
	// Returns false when the script has ended, else the clamped row past the pattern end is read as an empty row
	virtual bool SetNextOrder() override;
	// Updates the channels from their voices
	virtual void ProcessVirtualChannels() override;
	// Returns the global pattern loop in one value
	virtual uint32 GetPatternLoopState() const override;

	// Driver: Allocates the first free voice, else the preferred voice. Returns NO_VOICE if there is none
	int AllocateVoice(int iPreferredVoice);
	// Driver: Starts a sample at a position on a new voice. Returns the voice or NO_VOICE if the sample has no data
	int StartVoice(int iSample, uint32 Position, int iPreferredVoice, uint8 Type2, uint8 Panning);
	// Driver: Restarts a voice at a position
	void RestartVoice(int iVoice, uint32 Position);
	// Driver: Stops and frees a voice
	void FreeVoice(int iVoice);
	// Driver: Sets the volume of a voice, NO_VOLUME leaves it
	void SetVoiceVolume(int iVoice, uint8 Volume);
	// Driver: Sets the rate of a voice
	void SetVoiceRate(int iVoice, uint32 Rate);

	// Effect: Sets the speed, 0 is ignored
	void DoSetSpeed(int Speed);
	// Effect: Sets the tempo (BPM)
	void DoSetTempo(int Tempo);
	// Effect: Breaks to the next pattern of the script after the row
	void DoPatternBreak();
	// Effect: Sets the loop row or jumps back to it
	void DoPatternLoop(int Count);
	// Effect: Repeats the effects of the row
	void DoPatternDelay(int Delay);

	// Returns the sample number an instrument maps to
	int GetMappedSample(int iInstrument) const { return m_aSampleMap[iInstrument] & 0xFF; }
	// Returns the number of channels the playing sub song has
	int32 GetNumSongChannels() const { return m_nSongChannels; }
	// Returns a voice
	const LVoice& GetVoice(int iVoice) const { return m_aVoices[iVoice]; }
	// Returns the setup of a channel
	LChannelSetup& GetChannelSetup(int iChannel) { return m_aChannelSetup[iChannel]; }
	// Returns the song
	const FModuleSong_PSM* GetSong() const { return m_pSong; }

	// Returns the left and right level (0 - 127) of a voice
	static void GetVoiceLevels(const LVoice& Voice, int& rLevelL, int& rLevelR);

private:
	// Sets the current row, clamped to the rows of the pattern
	void SetLine(int Line);
	// Runs script lines up to the next play op. Returns false if the script ended
	bool RunScript();
	// Runs a play op. Returns false if it could not enter the order
	bool RunPlayOp(const FModuleSong_PSM::LLine& Line);

private:
	const FModuleSong_PSM* m_pSong;
	FModuleChannel_PSM* m_apChannels[MAX_CHANNELS] = {};
	LChannelSetup m_aChannelSetup[MAX_CHANNELS];
	LVoice m_aVoices[MAX_VOICES];

	uint16 m_aSampleMap[FModuleSong_PSM::MAX_SAMPLES] = {};	// Instrument -> Sample number
	int32 m_nChannels = 0;									// Number of channels in m_apChannels
	int32 m_iSubSong = 0;									// Sub song that plays
	int32 m_iLine = 0;										// Next script line
	int32 m_iSeekLine = -1;									// Line the first play op of the sub song skips to or -1
	int32 m_nSongChannels = 0;								// Number of channels of the sub song
	uint16 m_CurLine = 0;									// Row
	uint16 m_NumLines = 0;									// Rows of the pattern
	uint16 m_EndLine = 0;									// Row the pattern ends before
	uint16 m_LoopLine = 0;									// Row a pattern loop jumps to, global
	uint8 m_LoopCount = 0;									// Pattern loop jumps left, global
	uint8 m_PatternDelay = 0;								// Rows the pattern delay repeats
	uint8 m_PatternDelaySet = 0;							// Pattern delay set on the row
	uint8 m_BreakFlag = BREAK_NONE;							// 1 for a pattern loop jump and 2 for a break
	bool m_bFirstRow = false;								// Row of the first play op is read next
	bool m_bScriptEnded = false;							// Section ends
};
