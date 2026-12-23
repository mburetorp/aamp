// ----------------------------------------------------------------
// File: mod_audioplayer.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <audio/base/audiodrv.h>
#include <audio/base/audioutil.h>
#include <audio/base/mixer/mixer.h>
#include <audio/base/mixer/submixvoice.h>
#include "mod_audioplayer.h"
#include "mod_voice.h"

F_ASSERT_STATIC(std::is_trivially_destructible_v<FModuleVisFrame>);

// ----------------------------------------------------------------
// Function:	FModuleAudioPlayer
// Description:	N/A
// ----------------------------------------------------------------
FModuleAudioPlayer::FModuleAudioPlayer(FSubmixVoice& rSubmix) : m_pSubmix(&rSubmix)
{
}

// ----------------------------------------------------------------
// Function:	~FModuleAudioPlayer
// Description:	N/A
// ----------------------------------------------------------------
FModuleAudioPlayer::~FModuleAudioPlayer()
{
	Unload();
}

// ----------------------------------------------------------------
// Function:	Load
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleAudioPlayer::Load(const FModuleSong* pModule)
{
	Stop();

	if (!m_Replayer.Load(pModule))
		return false;

	m_SongVolumeDB = FAudioUtil::ConvertLinear2dB(pModule->GetMixGain());
	m_AdlibVolumeDB = FAudioUtil::ConvertLinear2dB(pModule->GetAdlibGain());

	return true;
}

// ----------------------------------------------------------------
// Function:	Unload
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::Unload()
{
	Stop();

	m_Replayer.Unload();
}

// ----------------------------------------------------------------
// Function:	Play
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleAudioPlayer::Play()
{
	Stop();
	ClearVisualizationData();

	const FModuleSong* pSong = m_Replayer.GetSong();
	if (pSong == nullptr)
		return false;

	m_Replayer.Restart();
	Start(pSong);

	return true;
}

// ----------------------------------------------------------------
// Function:	PlaySection
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleAudioPlayer::PlaySection(const FModuleSections& Sections, int iSection)
{
	Stop();
	ClearVisualizationData();

	const FModuleSong* pSong = m_Replayer.GetSong();
	if (pSong == nullptr || !m_Replayer.StartSection(Sections, iSection, true))
		return false;

	Start(pSong);

	return true;
}

// ----------------------------------------------------------------
// Function:	Stop
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::Stop()
{
	m_pSubmix->SetMusicCallback(nullptr);

	m_Mutex.Lock();
	m_Frame = {};
	m_bPlaying = false;
	m_ChannelInfos.Clear();
	m_VirtualChannelInfos.Clear();

	// Destroy voices after releasing mutex and before the waveforms they play
	auto WaveformCopies = FMove(m_WaveformCopies);
	auto VoiceGroup = FMove(m_VoiceGroup);
	auto AdlibVoiceGroup = FMove(m_AdlibVoiceGroup);
	m_Mutex.Unlock();

	m_MutexVisFrames.Lock();
	m_CurrentVisFrame = {};
	m_MutexVisFrames.Unlock();
}

// ----------------------------------------------------------------
// Function:	Seek
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::Seek(const FModuleSections& Sections, int iSection, FDuration Time)
{
	if (Sections.IsValidIndex(iSection) && BeginSeek())
	{
		if (m_AdlibVoiceGroup != nullptr)
			m_AdlibVoiceGroup->GetVoice(0).SetSeek(true);

		Time = FMin(Time, Sections.GetLength(iSection));

		// Playback that loops, plays another section or is past the time starts the section again
		const FModuleState& State = m_Frame.m_State;
		if (!State.IsLoopingDisabled() || State.GetSection() != iSection || State.GetSectionLength() > Time)
		{
			if (!RestartSeekSection(Sections, iSection))
				Stop();
		}

		// Counted here, as the section time restarts with the song or the next section
		FDuration SectionTime = State.GetSectionLength();
		while (m_bPlaying && SectionTime < Time)
		{
			RenderFrame(0, true);
			SectionTime += m_Frame.m_State.GetTickLength();
		}

		// Recreate voices
		if (m_bPlaying)
			ResetVoices();

		if (m_AdlibVoiceGroup != nullptr)
			m_AdlibVoiceGroup->GetVoice(0).SetSeek(false);

		// Discard visualization frames from before the seek
		m_MutexVisFrames.Lock();
		m_VisFrames.Clear();
		m_CurrentVisFrame.m_State = m_Frame.m_State;
		m_MutexVisFrames.Unlock();

		m_pSubmix->SetEnabled(true);
	}
}

// ----------------------------------------------------------------
// Function:	SeekRow
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::SeekRow(const FModuleSections& Sections, int iSection, FDuration Time, int RowOffset)
{
	if (Sections.IsValidIndex(iSection) && BeginSeek())
	{
		const int nFrames = FindRowFrames(Sections, iSection, Time, RowOffset);
		if (nFrames > 0)
		{
			if (RestartSeekSection(Sections, iSection))
			{
				if (m_AdlibVoiceGroup != nullptr)
					m_AdlibVoiceGroup->GetVoice(0).SetSeek(true);

				for (int i = 1; m_bPlaying && i < nFrames; i++)
					RenderFrame(0, true);

				// Recreate voices before tick 0 to include notes starting on the row
				if (m_bPlaying)
					ResetVoices();
				if (m_AdlibVoiceGroup != nullptr)
					m_AdlibVoiceGroup->GetVoice(0).SetSeek(false);

				m_MutexVisFrames.Lock();
				m_VisFrames.Clear();
				m_MutexVisFrames.Unlock();

				if (m_bPlaying)
					RenderFrame(0, false);

				m_MutexVisFrames.Lock();
				m_CurrentVisFrame.m_State = m_Frame.m_State;
				m_MutexVisFrames.Unlock();
			}
			else
			{
				Stop();
			}
		}

		m_pSubmix->SetEnabled(true);
	}
}

// ----------------------------------------------------------------
// Function:	UpdateVisualization
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleAudioPlayer::UpdateVisualization(uint64 SampleClock, FModuleVisFrame& rFrame)
{
	F_CRITICAL_SECTION_SCOPE(m_MutexVisFrames);

	FModuleVisFrame* pNextFrame;

	// Consume frames from ring buffer
	while ((pNextFrame = m_VisFrames.Peek()) && pNextFrame->m_SampleClock <= SampleClock)
	{
		m_VisFrames.Pop(m_CurrentVisFrame);
	}

	rFrame = m_CurrentVisFrame;
	return m_CurrentVisFrame.m_bValid;
}

// ----------------------------------------------------------------
// Function:	SetVolumeDB
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::SetVolumeDB(float dB)
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	m_VolumeDB = dB;

	if (m_VoiceGroup != nullptr)
		m_VoiceGroup->SetVolumeDB(dB + m_SongVolumeDB);

	if (m_AdlibVoiceGroup != nullptr)
		m_AdlibVoiceGroup->SetVolumeDB(dB + m_AdlibVolumeDB);
}

// ----------------------------------------------------------------
// Function:	SetMono
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::SetMono(bool bMono)
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	m_bMono = bMono;
}

// ----------------------------------------------------------------
// Function:	SetVisualize
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::SetVisualize(bool bVisualize)
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	m_MutexVisFrames.Lock();

	if (bVisualize)
		m_VisFrames.Alloc(64);
	else
		m_VisFrames.Free();

	m_MutexVisFrames.Unlock();
	m_bVisualize = bVisualize;
}

// ----------------------------------------------------------------
// Function:	SetLoopMode
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::SetLoopMode(FModuleLoopMode LoopMode)
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	m_Replayer.SetLoopMode(LoopMode);
}

// ----------------------------------------------------------------
// Function:	SetChannelMute
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::SetChannelMute(int iChannel, bool bMute)
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	if (m_ChannelInfos.IsValidIndex(iChannel))
		m_ChannelInfos[iChannel].m_bMute = bMute;
}

// ----------------------------------------------------------------
// Function:	SetInterpolation
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::SetInterpolation(bool bInterpolation)
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	m_bInterpolation = bInterpolation;

	if (m_VoiceGroup != nullptr)
	{
		for (int i = 0; i < m_VoiceGroup->GetNumVoices(); i++)
			m_VoiceGroup->GetVoice(i).SetInterpolation(bInterpolation);
	}
}

// ----------------------------------------------------------------
// Function:	GetNumChannels
// Description:	N/A
// ----------------------------------------------------------------
int FModuleAudioPlayer::GetNumChannels() const
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	return m_ChannelInfos.GetNum();
}

// ----------------------------------------------------------------
// Function:	Start
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::Start(const FModuleSong* pModule)
{
	// Initialize channel info
	m_ChannelInfos.SetNum(pModule->GetNumChannels());

	ResetVirtualChannels();
	ResetVoices();

	// Create one voice for all AdLib channels
	for (int i = 0; i < pModule->GetNumChannels(); i++)
	{
		if (pModule->GetAdlibChannel(i) != -1)
		{
			m_AdlibVoiceGroup = m_pSubmix->CreateVoices<FModuleAdlibVoice>(1);
			m_AdlibVoiceGroup->SetVolumeDB(m_VolumeDB + m_AdlibVolumeDB);
			break;
		}
	}

	// Reset states
	m_Frame.m_State = m_Replayer.GetState();
	m_CurrentVisFrame.m_State = m_Frame.m_State;
	m_bPlaying = true;

	// Enable background callback
	m_pSubmix->SetMusicCallback(this);
	m_pSubmix->SetEnabled(true);
}

// ----------------------------------------------------------------
// Function:	StartVoice
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::StartVoice(LVirtualChannelInfo& rVirtualChannelInfo, const FModuleWaveform& Waveform, const uint SampleOffset)
{
	// Toggle voice index
	rVirtualChannelInfo.m_iVoice ^= 1;

	// Get new voice
	FModuleVoice* pNewVoice = &m_VoiceGroup->GetVoice(rVirtualChannelInfo.m_iVoice);

	// Stop previous voice
	if (rVirtualChannelInfo.m_pVoice)
	{
		pNewVoice->CopyRMS(*rVirtualChannelInfo.m_pVoice);
		rVirtualChannelInfo.m_pVoice->Stop();
	}

	// Set parameters and start voice
	pNewVoice->SetVolume(rVirtualChannelInfo.m_aVoiceVolume[0], rVirtualChannelInfo.m_aVoiceVolume[1]);
	pNewVoice->SetDownmix(m_bMono);
	pNewVoice->SetWaveform(&Waveform);
	pNewVoice->SetSampleRate(rVirtualChannelInfo.m_SampleRate);
	pNewVoice->SetResonantFilter(rVirtualChannelInfo.m_FilterCutoff, rVirtualChannelInfo.m_FilterResonance);
	pNewVoice->Start(SampleOffset);

	rVirtualChannelInfo.m_pVoice = pNewVoice;
}

// ----------------------------------------------------------------
// Function:	ResetVirtualChannels
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::ResetVirtualChannels()
{
	const int nVirtualChannels = m_Replayer.GetNumVirtualChannels();

	m_VirtualChannelInfos.Clear();
	m_VirtualChannelInfos.SetNum(nVirtualChannels);

	for (int i = 0; i < nVirtualChannels; i++)
		m_VirtualChannelInfos[i].m_iVoice = 2 * i;
}

// ----------------------------------------------------------------
// Function:	ResetVoices
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::ResetVoices()
{
	// Manage groups outside the player mutex while playback is disabled
	FUniquePtr<FVoiceGroup<FModuleVoice>> VoiceGroup = m_pSubmix->CreateVoices<FModuleVoice>(m_VirtualChannelInfos.GetNum() * 2);
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	for (LVirtualChannelInfo& rVirtualChannelInfo : m_VirtualChannelInfos)
		rVirtualChannelInfo.m_pVoice = nullptr;

	FSwap(m_VoiceGroup, VoiceGroup);
	m_VoiceGroup->SetVolumeDB(m_VolumeDB + m_SongVolumeDB);

	for (int i = 0; i < m_VoiceGroup->GetNumVoices(); i++)
		m_VoiceGroup->GetVoice(i).SetInterpolation(m_bInterpolation);
}

// ----------------------------------------------------------------
// Function:	BeginSeek
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleAudioPlayer::BeginSeek()
{
	if (!m_bPlaying)
		return false;

	m_pSubmix->SetEnabled(false);
	if (m_bPlaying)
		return true;

	m_pSubmix->SetEnabled(true);
	return false;
}

// ----------------------------------------------------------------
// Function:	RestartSeekSection
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleAudioPlayer::RestartSeekSection(const FModuleSections& Sections, int iSection)
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);
	if (!m_Replayer.StartSection(Sections, iSection, m_Replayer.GetState().IsPlayingSingleSection()))
		return false;

	ResetVirtualChannels();
	RestoreSampleData();

	m_Frame.m_State = m_Replayer.GetState();

	return true;
}

// ----------------------------------------------------------------
// Function:	FindRowFrames
// Description:	N/A
// ----------------------------------------------------------------
int FModuleAudioPlayer::FindRowFrames(const FModuleSections& Sections, int iSection, FDuration Time, int RowOffset) const
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	// Use a separate replayer
	FModuleReplayer Replayer;
	FModuleFrame Frame;

	Replayer.SetLoopMode(m_Replayer.GetLoopMode());
	if (!Replayer.Load(m_Replayer.GetSong()) || !Replayer.StartSection(Sections, iSection, m_Replayer.GetState().IsPlayingSingleSection()))
		return 0;

	// Number of frames to the first tick of each row in play order
	FArray<int> RowFrames;
	int iPlayingRow = -1;
	int nFrames = 0;
	FDuration SectionTime;

	while (SectionTime < Sections.GetLength(iSection) && Replayer.RenderFrame(Frame))
	{
		nFrames++;
		SectionTime += Frame.m_State.GetTickLength();

		// Pattern delay repeats the row without entering it again
		if (Frame.m_State.GetProcessedRow() >= 0)
			RowFrames.PushBack(nFrames);

		if (iPlayingRow == -1 && SectionTime >= Time)
			iPlayingRow = RowFrames.GetNum() - 1;

		if (iPlayingRow != -1 && iPlayingRow + RowOffset < RowFrames.GetNum())
			break;
	}

	if (iPlayingRow == -1)
		return 0;

	// Up from the first row goes to the start of the section
	const int iTargetRow = FMax(iPlayingRow + RowOffset, 0);

	return RowFrames.IsValidIndex(iTargetRow) ? RowFrames[iTargetRow] : 0;
}

// ----------------------------------------------------------------
// Function:	RenderFrame
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::RenderFrame(uint64 SampleClock, bool bSeek)
{
	m_Mutex.Lock();

	// Render module tick
	const int iSection = m_Frame.m_State.GetSection();
	const bool bEndOfSong = !m_Replayer.RenderFrame(m_Frame);

	// Restore loaded samples when a new section starts
	if (m_Frame.m_State.GetSection() != iSection)
		RestoreSampleData();

	// Update voices
	const FModuleSong* pSong = m_Replayer.GetSong();
	for (const FModuleEvent& Event : m_Frame.m_Events)
	{
		const int iAdlibChannel = pSong->GetAdlibChannel(Event.m_iChannel);
		if (iAdlibChannel != -1)
		{
			RenderAdlibEvent(iAdlibChannel, Event);
			continue;
		}

		LVirtualChannelInfo& rVirtualChannelInfo = m_VirtualChannelInfos[Event.m_iVirtualChannel];
		rVirtualChannelInfo.m_iChannel = Event.m_iChannel;

		switch (Event.m_Type)
		{
			case FModuleEvent::SAMPLE:
			{
				rVirtualChannelInfo.m_iInstrument = Event.m_Parameter0;
				rVirtualChannelInfo.m_iSample = Event.m_Parameter1;
				break;
			}
			case FModuleEvent::START:
			{
				const FModuleSample& Sample = pSong->GetInstrument(rVirtualChannelInfo.m_iInstrument).GetSample(rVirtualChannelInfo.m_iSample);

				// Reset age
				rVirtualChannelInfo.m_NoteAge = -1;

				StartVoice(rVirtualChannelInfo, GetPlayedWaveform(Sample.m_Waveform), uint(Event.m_Parameter0));

				if (Event.m_Parameter1 != 0)
					rVirtualChannelInfo.m_pVoice->DeferLoop();
				break;
			}
			case FModuleEvent::STOP:
			{
				if (rVirtualChannelInfo.m_pVoice)
					rVirtualChannelInfo.m_pVoice->Stop();
				break;
			}
			case FModuleEvent::RESUME:
			{
				if (rVirtualChannelInfo.m_pVoice)
					rVirtualChannelInfo.m_pVoice->Resume();
				break;
			}
			case FModuleEvent::RELEASE_SUSTAIN_LOOP:
			{
				if (rVirtualChannelInfo.m_pVoice)
					rVirtualChannelInfo.m_pVoice->ReleaseSustainLoop();
				break;
			}
			case FModuleEvent::RATE:
			{
				rVirtualChannelInfo.m_SampleRate = Event.m_Parameter0;
				if (rVirtualChannelInfo.m_pVoice)
					rVirtualChannelInfo.m_pVoice->SetSampleRate(rVirtualChannelInfo.m_SampleRate);
				break;
			}
			case FModuleEvent::VOLUME:
			{
				rVirtualChannelInfo.m_aVolume[0] = Event.m_Parameter0; // 0 - 8192
				rVirtualChannelInfo.m_aVolume[1] = Event.m_Parameter1; // 0 - 8192

				if (m_bMono)
				{
					rVirtualChannelInfo.m_aVoiceVolume[0] =
					rVirtualChannelInfo.m_aVoiceVolume[1] = (rVirtualChannelInfo.m_aVolume[0] + rVirtualChannelInfo.m_aVolume[1]) * (0.5f / 8192.0f);
				}
				else
				{
					rVirtualChannelInfo.m_aVoiceVolume[0] = rVirtualChannelInfo.m_aVolume[0] * (1.0f / 8192.0f);
					rVirtualChannelInfo.m_aVoiceVolume[1] = rVirtualChannelInfo.m_aVolume[1] * (1.0f / 8192.0f);
				}

				if (rVirtualChannelInfo.m_pVoice != nullptr)
				{
					rVirtualChannelInfo.m_pVoice->SetVolume(rVirtualChannelInfo.m_aVoiceVolume[0], rVirtualChannelInfo.m_aVoiceVolume[1]);
					rVirtualChannelInfo.m_pVoice->SetDownmix(m_bMono);
				}
				break;
			}
			case FModuleEvent::RESONANT_FILTER:
			{
				rVirtualChannelInfo.m_FilterCutoff = Event.m_Parameter0;
				rVirtualChannelInfo.m_FilterResonance = Event.m_Parameter1;

				if (rVirtualChannelInfo.m_pVoice)
					rVirtualChannelInfo.m_pVoice->SetResonantFilter(rVirtualChannelInfo.m_FilterCutoff, rVirtualChannelInfo.m_FilterResonance);
				break;
			}
			case FModuleEvent::DIRECTION:
			{
				if (rVirtualChannelInfo.m_pVoice)
					rVirtualChannelInfo.m_pVoice->SetBackwards(Event.m_Parameter0 != 0);
				break;
			}
			case FModuleEvent::POSITION:
			{
				if (rVirtualChannelInfo.m_pVoice)
					rVirtualChannelInfo.m_pVoice->SetPosition(uint(Event.m_Parameter0));
				break;
			}
			case FModuleEvent::SWAP_SAMPLE:
			{
				const FModuleWaveform* pWaveform = nullptr;
				if (Event.m_Parameter0 != -1)
				{
					const FModuleWaveform& Waveform = GetPlayedWaveform(pSong->GetInstrument(Event.m_Parameter0).GetSample(Event.m_Parameter1).m_Waveform);
					if (Waveform.GetLoopMode() != FModuleWaveform::LLoopMode::NONE)
						pWaveform = &Waveform;
				}

				const bool bSwapped = rVirtualChannelInfo.m_pVoice != nullptr && rVirtualChannelInfo.m_pVoice->QueueWaveformLoop(pWaveform);
				if (!bSwapped && pWaveform != nullptr)
					StartVoice(rVirtualChannelInfo, *pWaveform, pWaveform->GetLoopStart());
				break;
			}
			case FModuleEvent::INVERT_SAMPLE_DATA:
			{
				InvertSampleData(Event.m_Parameter0, uint(Event.m_Parameter1));
				break;
			}
			default:
				F_BREAKPOINT;
		}
	}

	if (!bSeek)
	{
		// Update virtual channels
		for (LVirtualChannelInfo& rVirtualChannelInfo : m_VirtualChannelInfos)
		{
			++rVirtualChannelInfo.m_NoteAge;

			if (rVirtualChannelInfo.m_pVoice)
				rVirtualChannelInfo.m_pVoice->SetMute(m_ChannelInfos[rVirtualChannelInfo.m_iChannel].m_bMute);
		}

		if (m_AdlibVoiceGroup != nullptr)
		{
			for (int i = 0; i < m_ChannelInfos.GetNum(); i++)
			{
				const int iAdlibChannel = pSong->GetAdlibChannel(i);
				if (iAdlibChannel != -1)
					m_AdlibVoiceGroup->GetVoice(0).SetMute(iAdlibChannel, m_ChannelInfos[i].m_bMute);
			}
		}

		// Visualize
		if (m_bVisualize)
			ProduceVisualizationData(SampleClock);
	}

	if (!bEndOfSong)
		FMusicCallback::SetTempo(m_Frame.m_State.GetTempo(), m_Frame.m_State.GetTempoFraction());

	m_Mutex.Unlock();

	if (bEndOfSong)
		Stop();
}

// ----------------------------------------------------------------
// Function:	RenderAdlibEvent
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::RenderAdlibEvent(int iAdlibChannel, const FModuleEvent& Event)
{
	FModuleAdlibVoice& rVoice = m_AdlibVoiceGroup->GetVoice(0);

	switch (Event.m_Type)
	{
		case FModuleEvent::SAMPLE:
		{
			const FModuleAdlibInstrument* pAdlib = m_Replayer.GetSong()->GetAdlibInstrument(Event.m_Parameter0);
			F_ASSERT(pAdlib != nullptr);
			rVoice.SetInstrument(iAdlibChannel, pAdlib);
			break;
		}
		case FModuleEvent::START:
			rVoice.KeyOn(iAdlibChannel, true);
			break;
		case FModuleEvent::STOP:
			rVoice.KeyOff(iAdlibChannel);
			break;
		case FModuleEvent::RESUME:
			rVoice.KeyOn(iAdlibChannel, false);
			break;
		case FModuleEvent::RATE:
			rVoice.SetFrequency(iAdlibChannel, Event.m_Parameter0);
			break;
		case FModuleEvent::VOLUME:
			rVoice.SetVolume(iAdlibChannel, Event.m_Parameter0 >> 7);
			break;
		default:
			break;
	}
}

// ----------------------------------------------------------------
// Function:	ClearVisualizationData
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::ClearVisualizationData()
{
	F_ASSERT(!m_bPlaying);
	F_CRITICAL_SECTION_SCOPE(m_MutexVisFrames);

	m_VisFrames.Clear();
	m_CurrentVisFrame = {};
}

// ----------------------------------------------------------------
// Function:	ProduceVisualizationData
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::ProduceVisualizationData(uint64 SampleClock)
{
	const FModuleSong* pSong = m_Replayer.GetSong();
	const float32 MixGain = pSong->GetMixGain();

	bool bChannelsWithVoice[F_MOD_MAX_CHANNELS] = { };

	FModuleVisFrame Vis;
	Vis.m_bValid = true;
	Vis.m_State = m_Frame.m_State;
	Vis.m_SampleClock = SampleClock;

	// Compute output of each channel
	for (const LVirtualChannelInfo& VirtualChannelInfo : m_VirtualChannelInfos)
	{
		if (VirtualChannelInfo.m_pVoice == nullptr)
			continue;

		const int iChannel = VirtualChannelInfo.m_iChannel;
		auto& rVisChannel = Vis.m_aChannels[iChannel];
		rVisChannel.m_bPlaying = rVisChannel.m_bPlaying || VirtualChannelInfo.m_pVoice->IsPlaying();

		// Use age of the youngest virtual note
		if (!bChannelsWithVoice[iChannel] || VirtualChannelInfo.m_NoteAge < rVisChannel.m_NoteAge)
			rVisChannel.m_NoteAge = VirtualChannelInfo.m_NoteAge;

		// Add as powers and sqrt later
		if (m_ChannelInfos[iChannel].m_bMute == false)
		{
			const float32 RMS = VirtualChannelInfo.m_pVoice->GetRMS();
			const float32 OutputL = RMS * VirtualChannelInfo.m_aVoiceVolume[0];
			const float32 OutputR = RMS * VirtualChannelInfo.m_aVoiceVolume[1];
			rVisChannel.m_aOutput[0] += OutputL * OutputL;
			rVisChannel.m_aOutput[1] += OutputR * OutputR;
		}

		bChannelsWithVoice[iChannel] = true;
	}

	for (int i = 0; i < m_ChannelInfos.GetNum(); i++)
	{
		auto& rVisChannel = Vis.m_aChannels[i];
		rVisChannel.m_bMuted = m_ChannelInfos[i].m_bMute;
		rVisChannel.m_aOutput[0] = FMath::Sqrt(rVisChannel.m_aOutput[0]) * MixGain;
		rVisChannel.m_aOutput[1] = FMath::Sqrt(rVisChannel.m_aOutput[1]) * MixGain;
	}

	// Handle AdLib channels separately
	if (m_AdlibVoiceGroup != nullptr)
	{
		const FModuleAdlibVoice& AdlibVoice = m_AdlibVoiceGroup->GetVoice(0);
		const float32 AdlibGain = pSong->GetAdlibGain();

		for (int i = 0; i < m_ChannelInfos.GetNum(); i++)
		{
			const int iAdlibChannel = pSong->GetAdlibChannel(i);
			if (iAdlibChannel == -1)
				continue;

			const float32 RMS = AdlibVoice.GetRMS(iAdlibChannel);
			auto& rVisChannel = Vis.m_aChannels[i];
			rVisChannel.m_bPlaying = RMS > 0.0f;

			if (m_ChannelInfos[i].m_bMute == false)
				rVisChannel.m_aOutput[0] = rVisChannel.m_aOutput[1] = RMS * AdlibGain;
		}
	}

	m_MutexVisFrames.Lock();

	if (m_VisFrames.GetNumFree() > 0)
		m_VisFrames.Push(Vis);
#ifndef F_RELEASE
	else
		FLog::Warning("[FModuleAudioPlayer] Visualization buffer is full");
#endif

	m_MutexVisFrames.Unlock();
}

// ----------------------------------------------------------------
// Function:	InvertSampleData
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::InvertSampleData(const int iSample, const uint iSampleData)
{
	const FModuleSong* pSong = m_Replayer.GetSong();
	const FModuleWaveform* pWaveform = iSample >= 0 && iSample < pSong->GetNumSamples() ? &pSong->GetSample(iSample).m_Waveform : nullptr;

	if (pWaveform != nullptr && iSampleData < pWaveform->GetNumSamples())
	{
		FUniquePtr<FModuleWaveform>& rCopy = m_WaveformCopies[pWaveform];

		if (!rCopy.IsValid())
		{
			rCopy.Reset(new FModuleWaveform(*pWaveform));

			for (int i = 0; i < m_VoiceGroup->GetNumVoices(); i++)
				m_VoiceGroup->GetVoice(i).ReplaceWaveform(pWaveform, rCopy.GetPtr());
		}

		rCopy->InvertSample(iSampleData);
	}
}

// ----------------------------------------------------------------
// Function:	RestoreSampleData
// Description:	N/A
// ----------------------------------------------------------------
void FModuleAudioPlayer::RestoreSampleData()
{
	for (auto It = m_WaveformCopies.GetIterator(); It.IsValid(); ++It)
		**It = *It.GetKey();
}

// ----------------------------------------------------------------
// Function:	GetPlayedWaveform
// Description:	N/A
// ----------------------------------------------------------------
const FModuleWaveform& FModuleAudioPlayer::GetPlayedWaveform(const FModuleWaveform& Waveform) const
{
	const auto It = m_WaveformCopies.Find(&Waveform);
	return It.IsValid() ? **It : Waveform;
}
