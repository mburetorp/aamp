// ----------------------------------------------------------------
// File: mod_audioplayer.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <atomic>
#include <framework/base/container/flatmap.h>
#include <framework/base/container/ringbuffer.h>
#include <framework/base/concurrency/mutex.h>
#include <framework/audio/base/mixer/voicegroup.h>
#include <framework/audio/base/mixer/submixvoice.h>
#include "replayer/mod_replayer.h"
#include "mod_voice.h"
#include "mod_adlibvoice.h"

class FModuleSong;

// ----------------------------------------------------------------
// Struct:		FModuleVisFrame
// Description:	N/A
// ----------------------------------------------------------------
struct FModuleVisFrame
{
	bool m_bValid = false;
	uint64 m_SampleClock = 0;
	FModuleState m_State;

	struct
	{
		int m_NoteAge = 0;
		bool m_bMuted = false;
		bool m_bPlaying = false;
		float32 m_aOutput[2] = {};
	} m_aChannels[F_MOD_MAX_CHANNELS];
};

// ----------------------------------------------------------------
// Class:		FModuleAudioPlayer
// Description:	N/A
// ----------------------------------------------------------------
class FModuleAudioPlayer : protected FMusicCallback
{
	struct LVirtualChannelInfo
	{
		int m_iChannel = 0;
		int m_iVoice = 0;
		int m_iSample = -1;
		int m_iInstrument = -1;
		int m_SampleRate = 0;
		int m_NoteAge = 0;
		int m_FilterCutoff = -1;
		int m_FilterResonance = 0;
		int m_aVolume[2] = { };
		float32 m_aVoiceVolume[2] = { };
		FModuleVoice* m_pVoice = nullptr;
	};

	struct LChannelInfo
	{
		bool m_bMute = false;
	};

public:
	FModuleAudioPlayer(FSubmixVoice& rSubmix);
	~FModuleAudioPlayer();

	// Load a song for playback, returns false on failure
	bool Load(const FModuleSong*);
	// Release the song before the owner frees it
	void Unload();
	// Play entire loaded module
	bool Play();
	// Play only one section of the loaded module
	bool PlaySection(const FModuleSections& Sections, int iSection);
	// Stop module
	void Stop();
	// Seek to a specified time in a section, at most the section end
	void Seek(const FModuleSections& Sections, int iSection, FDuration Time);
	// Seek to a row relative to the row at the specified time
	void SeekRow(const FModuleSections& Sections, int iSection, FDuration Time, int RowOffset);
	// Read visualization data for the given sample clock or return false if not playing (thread-safe)
	bool UpdateVisualization(uint64 SampleClock, FModuleVisFrame& rData);

	// Set volume in dB (thread-safe)
	void SetVolumeDB(float dB);
	// Set mono enabled/disabled (thread-safe)
	void SetMono(bool bMono);
	// Set visualization enabled/disabled (thread-safe)
	void SetVisualize(bool bVisualize);
	// Set loop mode (thread-safe)
	void SetLoopMode(FModuleLoopMode LoopMode);
	// Set channel mute on/off (thread-safe)
	void SetChannelMute(int iChannel, bool bMute);
	// Set resample interpolation (thread-safe)
	void SetInterpolation(bool bInterpolation);

	// Returns true if module is playing
	bool IsPlaying() const { return m_bPlaying; }
	// Returns the volume in dB set with SetVolumeDB
	float GetVolumeDB() const { return m_VolumeDB; }
	// Returns the number of channels in the current module
	int GetNumChannels() const;
	// Returns a pointer to the song
	const FModuleSong* GetSong() const { return m_Replayer.GetSong(); }

private:
	// Override from FMusicCallback
	virtual void RenderBeat(uint64 SampleClock) override final { RenderFrame(SampleClock, false); }

	// Start module
	void Start(const FModuleSong*);
	// Start a waveform on the next voice of a virtual channel
	void StartVoice(LVirtualChannelInfo&, const FModuleWaveform&, uint SampleOffset);
	// Initialize virtual channels
	void ResetVirtualChannels();
	// Initialize voices and voice group
	void ResetVoices();
	// Suspend mixing for a seek if the song is still playing
	bool BeginSeek();
	// Restart the replayer and virtual channels for a seek
	bool RestartSeekSection(const FModuleSections&, int iSection);
	// Returns the first frame of the target row or 0 if not found
	int FindRowFrames(const FModuleSections& Sections, int iSection, FDuration Time, int RowOffset) const;
	// Render module frame
	void RenderFrame(uint64 SampleClock, bool bSeek);
	// Play an event of an AdLib channel (0 - 8) on the OPL2
	void RenderAdlibEvent(int iAdlibChannel, const FModuleEvent&);
	// Clear visualization data
	void ClearVisualizationData();
	// Produce visualization data for this frame
	void ProduceVisualizationData(uint64 SampleClock);

	// Invert sample data (EFx in Protracker)
	void InvertSampleData(int iSample, uint iSampleData);
	// Restore written waveforms from song
	void RestoreSampleData();
	// Returns the played waveform from a song waveform (copy or itself)
	const FModuleWaveform& GetPlayedWaveform(const FModuleWaveform&) const;

private:
	FArray<LChannelInfo> m_ChannelInfos;
	FArray<LVirtualChannelInfo> m_VirtualChannelInfos;
	FFlatMap<const FModuleWaveform*, FUniquePtr<FModuleWaveform>> m_WaveformCopies;
	FRingBufferHeap<FModuleVisFrame> m_VisFrames;
	FModuleVisFrame m_CurrentVisFrame;
	FModuleReplayer m_Replayer;
	FModuleFrame m_Frame;
	FSubmixVoice* m_pSubmix;
	FUniquePtr<FVoiceGroup<FModuleVoice>> m_VoiceGroup;
	FUniquePtr<FVoiceGroup<FModuleAdlibVoice>> m_AdlibVoiceGroup;
	FMutex m_Mutex;
	FMutex m_MutexVisFrames;
	float32 m_VolumeDB = 0.0f;
	float32 m_SongVolumeDB = 0.0f;
	float32 m_AdlibVolumeDB = 0.0f;
	bool m_bVisualize = false;
	bool m_bMono = false;
	bool m_bInterpolation = true;
	std::atomic<bool> m_bPlaying = false;
};
