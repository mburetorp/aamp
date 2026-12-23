// ----------------------------------------------------------------
// File: mod_voice.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/audio/base/audiodrv.h>
#include <framework/audio/base/audioutil.h>
#include <framework/audio/base/mixer/mixer.h>
#include <framework/audio/base/mixer/submixvoice.h>
#include "mod_voice.h"

// Constants
constexpr int64 MOD_VOICE_FRACTION_MASK	= (int64(1) << F_AUDIO_MIXER_FRACTION_BITS) - 1;
constexpr float32 MOD_VOICE_FRACTION_RCP	= 1.0f / float32(1 << F_AUDIO_MIXER_FRACTION_BITS);
constexpr float32 MOD_VOICE_RAMP_SPEED	= 170.0f;
constexpr int MOD_VOICE_RAMP_SENSITIVITY	= 1024;

// Voice flags
enum FModuleVoiceFlags
{
	F_MOD_VOICE_FLAG_PLAYING				= F_BIT(0), // Currently playing
	F_MOD_VOICE_FLAG_STOPPING				= F_BIT(1), // Pending stop (fading out)
	F_MOD_VOICE_FLAG_REVERSE				= F_BIT(2), // Is playing in reverse
	F_MOD_VOICE_FLAG_CAN_RESUME				= F_BIT(3), // Was stopped and can be resumed
	F_MOD_VOICE_FLAG_LOOPED					= F_BIT(4), // Has passed the loop end at least once
	F_MOD_VOICE_FLAG_BACKWARDS				= F_BIT(5), // Plays backwards without a ping-pong loop
	F_MOD_VOICE_FLAG_SWAP_WAVEFORM			= F_BIT(6), // Swap waveform when the current loop or sample ends
};

// Mix flags
enum FModuleVoiceMixFlags
{
	F_MOD_VOICE_MIX_STEREO					= F_BIT(0), // Waveform has a right channel
	F_MOD_VOICE_MIX_CUBIC					= F_BIT(1), // Cubic interpolation
	F_MOD_VOICE_MIX_FILTER					= F_BIT(2), // Resonant filter
	F_MOD_VOICE_MIX_RAMP					= F_BIT(3), // Volume ramp
	F_MOD_VOICE_MIX_END						= F_BIT(4), // End of the flags
};

// ----------------------------------------------------------------
// Function:	InterpolateCubic
// Description:	Interpolate between s1 and s2 with a Hermite polynomial
// ----------------------------------------------------------------
F_INLINE static float32 InterpolateCubic(const int s0, const int s1, const int s2, const int s3, const float32 Fraction)
{
	const float32 a = (3.0f * (s1 - s2) - s0 + s3) * 0.5f;
	const float32 b = 2.0f * s2 + s0 - (5.0f * s1 + s3) * 0.5f;
	const float32 c = (s2 - s0) * 0.5f;

	float32 Interpolated;
	Interpolated = a * Fraction + b;
	Interpolated = Interpolated * Fraction + c;
	Interpolated = Interpolated * Fraction + s1;
	Interpolated *= 1.0f / 0x8000;

	return Interpolated;
}

// ----------------------------------------------------------------
// Function:	GetLoopSampleIndex
// Description:	Returns the sample index from offset and loop parameters
// ----------------------------------------------------------------
F_INLINE static int GetLoopSampleIndex(const int SampleOffset, const uint8 Flags, const int LoopStart, const int LoopEnd, const bool bBidirectional)
{
	if (SampleOffset < LoopEnd && (SampleOffset >= LoopStart || (Flags & F_MOD_VOICE_FLAG_LOOPED) == 0))
		return FMax(0, SampleOffset);

	const int LoopLength = LoopEnd - LoopStart;
	const int Period = bBidirectional ? LoopLength * 2 : LoopLength;
	const int LoopOffset = (SampleOffset - LoopStart + Period) % Period;

	return LoopOffset < LoopLength ? LoopStart + LoopOffset : LoopStart + Period - 1 - LoopOffset;
}

// ----------------------------------------------------------------
// Function:	SampleMonoWaveform
// Description:	Sample a mono waveform
// ----------------------------------------------------------------
F_INLINE static float32 SampleMonoWaveform(const int16* pData, const int64 Position)
{
	return float32(pData[Position >> F_AUDIO_MIXER_FRACTION_BITS]) * (1.0f / 0x8000);
}

// ----------------------------------------------------------------
// Function:	SampleMonoWaveformCubic
// Description:	Sample a mono waveform with cubic interpolation
// ----------------------------------------------------------------
F_INLINE static float32 SampleMonoWaveformCubic(const int16* pData, const int64 Position)
{
	const int iSample = int(Position >> F_AUDIO_MIXER_FRACTION_BITS);
	const float32 Fraction = float32(Position & MOD_VOICE_FRACTION_MASK) * MOD_VOICE_FRACTION_RCP;

	return InterpolateCubic(pData[FMax(0, iSample - 1)], pData[iSample], pData[iSample + 1], pData[iSample + 2], Fraction);
}

// ----------------------------------------------------------------
// Function:	SampleMonoWaveformCubicLoop
// Description:	Sample a looped mono waveform with cubic interpolation
// ----------------------------------------------------------------
F_INLINE static float32 SampleMonoWaveformCubicLoop(const int16* pData, const int64 Position, const uint8 Flags, const int LoopStart, const int LoopEnd, const bool bBidirectional)
{
	const int iSample = int(Position >> F_AUDIO_MIXER_FRACTION_BITS);

	if (bBidirectional && (Flags & F_MOD_VOICE_FLAG_REVERSE))
	{
		// Mirror the samples and the fraction to interpolate in the playing direction
		const float32 Fraction = float32(~Position & MOD_VOICE_FRACTION_MASK) * MOD_VOICE_FRACTION_RCP;

		if (iSample - 2 >= LoopStart && iSample + 1 < LoopEnd) [[likely]]
			return InterpolateCubic(pData[iSample + 1], pData[iSample], pData[iSample - 1], pData[iSample - 2], Fraction);

		const int s0 = pData[GetLoopSampleIndex(iSample + 1, Flags, LoopStart, LoopEnd, true)];
		const int s1 = pData[GetLoopSampleIndex(iSample, Flags, LoopStart, LoopEnd, true)];
		const int s2 = pData[GetLoopSampleIndex(iSample - 1, Flags, LoopStart, LoopEnd, true)];
		const int s3 = pData[GetLoopSampleIndex(iSample - 2, Flags, LoopStart, LoopEnd, true)];

		return InterpolateCubic(s0, s1, s2, s3, Fraction);
	}
	else
	{
		const float32 Fraction = float32(Position & MOD_VOICE_FRACTION_MASK) * MOD_VOICE_FRACTION_RCP;

		if (iSample > LoopStart && iSample + 2 < LoopEnd) [[likely]]
			return InterpolateCubic(pData[iSample - 1], pData[iSample], pData[iSample + 1], pData[iSample + 2], Fraction);

		const int s0 = pData[GetLoopSampleIndex(iSample - 1, Flags, LoopStart, LoopEnd, bBidirectional)];
		const int s1 = pData[GetLoopSampleIndex(iSample, Flags, LoopStart, LoopEnd, bBidirectional)];
		const int s2 = pData[GetLoopSampleIndex(iSample + 1, Flags, LoopStart, LoopEnd, bBidirectional)];
		const int s3 = pData[GetLoopSampleIndex(iSample + 2, Flags, LoopStart, LoopEnd, bBidirectional)];

		return InterpolateCubic(s0, s1, s2, s3, Fraction);
	}
}

// ----------------------------------------------------------------
// Function:	SampleWaveform
// Description:	Sample a mono waveform with the interpolation and loop mode
// ----------------------------------------------------------------
template <bool bCubic, FModuleWaveform::LLoopMode TLoopMode>
F_INLINE static float32 SampleWaveform(const int16* pData, const int64 Position, const uint8 Flags, const int LoopStart, const int LoopEnd)
{
	if constexpr (!bCubic)
		return SampleMonoWaveform(pData, Position);
	else if constexpr (TLoopMode == FModuleWaveform::LLoopMode::NONE)
		return SampleMonoWaveformCubic(pData, Position);
	else
		return SampleMonoWaveformCubicLoop(pData, Position, Flags, LoopStart, LoopEnd, TLoopMode == FModuleWaveform::LLoopMode::BIDIRECTIONAL);
}

// ----------------------------------------------------------------
// Function:	RampVolume
// Description:	N/A
// ----------------------------------------------------------------
F_INLINE static void RampVolume(float32& rCurrent, float32 Target, float32 Speed)
{
	if (Target > rCurrent)
		rCurrent = FMin(Target, rCurrent + Speed);
	else if (Target < rCurrent)
		rCurrent = FMax(Target, rCurrent - Speed);
}

// ----------------------------------------------------------------
// Function:	StepLoopNone
// Description:	N/A
// ----------------------------------------------------------------
F_INLINE static void StepLoopNone(int64& rPosition, uint8& rFlags, const int64 Speed, const int64 WaveformEnd)
{
	if (rFlags & F_MOD_VOICE_FLAG_BACKWARDS) [[unlikely]]
	{
		rPosition -= Speed;
		if (rPosition < 0)
			rFlags &= ~F_MOD_VOICE_FLAG_PLAYING;

		return;
	}

	rPosition += Speed;

	if (rPosition >= WaveformEnd) [[unlikely]]
		rFlags &= ~F_MOD_VOICE_FLAG_PLAYING;
}

// ----------------------------------------------------------------
// Function:	StepLoopForward
// Description:	N/A
// ----------------------------------------------------------------
F_INLINE static void StepLoopForward(int64& rPosition, uint8& rFlags, const int64 Speed, const int64& LoopStart, const int64& LoopEnd)
{
	// Backwards the voice wraps from the loop start to the loop end, also from before the loop
	if (rFlags & F_MOD_VOICE_FLAG_BACKWARDS) [[unlikely]]
	{
		rPosition -= Speed;
		if (rPosition < LoopStart)
		{
			rPosition += LoopEnd - LoopStart;
			if (rPosition < LoopStart) [[unlikely]]
				rPosition = LoopEnd - 1 - (LoopEnd - 1 - rPosition) % (LoopEnd - LoopStart);

			rFlags |= F_MOD_VOICE_FLAG_LOOPED;
		}
		return;
	}

	rPosition += Speed;

	if (rPosition >= LoopEnd) [[unlikely]]
	{
		// Stop at the loop end to switch waveform
		if (rFlags & F_MOD_VOICE_FLAG_SWAP_WAVEFORM)
		{
			rFlags &= ~F_MOD_VOICE_FLAG_PLAYING;
			return;
		}

		rPosition -= LoopEnd - LoopStart;
		// Speed above the loop length wraps more than once
		if (rPosition >= LoopEnd) [[unlikely]]
			rPosition = LoopStart + (rPosition - LoopStart) % (LoopEnd - LoopStart);

		rFlags |= F_MOD_VOICE_FLAG_LOOPED;
	}
}

// ----------------------------------------------------------------
// Function:	StepLoopBidirectional
// Description:	N/A
// ----------------------------------------------------------------
F_INLINE static void StepLoopBidirectional(int64& rPosition, uint8& rFlags, const int64 Speed, const int64& LoopStart, const int64& LoopEnd)
{
	int64 UnrolledPosition;
	if (rFlags & F_MOD_VOICE_FLAG_REVERSE)
	{
		rPosition -= Speed;
		if (rPosition >= LoopStart) [[likely]]
			return;

		UnrolledPosition = 2 * LoopEnd - 1 - rPosition;
	}
	else
	{
		rPosition += Speed;
		if (rPosition < LoopEnd) [[likely]]
			return;

		UnrolledPosition = rPosition;
	}

	const int64 LoopLength = LoopEnd - LoopStart;
	int64 Offset = UnrolledPosition - LoopStart;
	if (Offset >= 2 * LoopLength) [[unlikely]]
		Offset %= 2 * LoopLength;

	rFlags |= F_MOD_VOICE_FLAG_LOOPED;

	if (Offset < LoopLength)
	{
		rPosition = LoopStart + Offset;
		rFlags &= ~F_MOD_VOICE_FLAG_REVERSE;
	}
	else
	{
		rPosition = 2 * LoopEnd - 1 - (LoopStart + Offset);
		rFlags |= F_MOD_VOICE_FLAG_REVERSE;
	}
}

// ----------------------------------------------------------------
// Function:	StepWaveform
// Description:	Step the position with the loop mode
// ----------------------------------------------------------------
template <FModuleWaveform::LLoopMode TLoopMode>
F_INLINE static void StepWaveform(int64& rPosition, uint8& rFlags, const int64 Speed, const int64 WaveformEnd, const int64 LoopStart, const int64 LoopEnd)
{
	if constexpr (TLoopMode == FModuleWaveform::LLoopMode::NONE)
		StepLoopNone(rPosition, rFlags, Speed, WaveformEnd);
	else if constexpr (TLoopMode == FModuleWaveform::LLoopMode::FORWARD)
		StepLoopForward(rPosition, rFlags, Speed, LoopStart, LoopEnd);
	else
		StepLoopBidirectional(rPosition, rFlags, Speed, LoopStart, LoopEnd);
}

// ----------------------------------------------------------------
// Function:	GetReleasedLoopFlags
// Description:	Returns the voice flags after leaving the sustain loop for the specified loop
// ----------------------------------------------------------------
F_INLINE static uint8 GetReleasedLoopFlags(uint8 Flags, const int64 Position, const FModuleWaveform::LLoopMode LoopMode, const int64 LoopStart)
{
	// Voice keeps the direction as in IT, where only a ping-pong loop plays in reverse
	if (LoopMode != FModuleWaveform::LLoopMode::BIDIRECTIONAL)
		Flags &= ~F_MOD_VOICE_FLAG_REVERSE;

	// Voice before the loop start has not looped the new loop yet
	if (Position < LoopStart)
		Flags &= ~F_MOD_VOICE_FLAG_LOOPED;

	return Flags;
}

// ----------------------------------------------------------------
// Function:	ComputeResonantFilter
// Description:	Compute the coefficients of the IT resonant filter
// ----------------------------------------------------------------
F_INLINE static void ComputeResonantFilter(const int Cutoff, const int Resonance, const uint32 SampleRate, float32& rGain, float32& rFeedback0, float32& rFeedback1)
{
	// Limit the envelope-scaled cutoff to SampleRate / PI to keep r >= 0.5 and the filter stable
	const float32 Frequency = FMin(110.0f * FMath::Exp2(0.25f + float32(Cutoff) * (1.0f / (24.0f * 256.0f))), float32(SampleRate) / FMath::Numbers<float32>::PI);
	const float32 Damping = FMath::Pow(10.0f, float32(Resonance) * (-24.0f / (128.0f * 20.0f)));
	const float32 r = float32(SampleRate) / (2.0f * FMath::Numbers<float32>::PI * Frequency);
	const float32 d = Damping * r + Damping - 1.0f;
	const float32 e = r * r;
	const float32 Rcp = 1.0f / (1.0f + d + e);

	rGain = Rcp;
	rFeedback0 = (d + e + e) * Rcp;
	rFeedback1 = 1.0f - Rcp - rFeedback0;
}

// ----------------------------------------------------------------
// Function:	CompressFilterOutput
// Description:	Compress a filter output past full scale logarithmically like IT
// ----------------------------------------------------------------
F_INLINE static float32 CompressFilterOutput(const float32 Sample)
{
	// IT2 maps 32768 + 22713 * log2(|x| / 32768) to 1 + ln(|x|) at unit scale
	if (Sample > 1.0f) [[unlikely]]
		return 1.0f + FMath::Log(Sample);
	if (Sample < -1.0f) [[unlikely]]
		return -1.0f - FMath::Log(-Sample);

	return Sample;
}

// ----------------------------------------------------------------
// Function:	RunResonantFilter
// Description:	Run a sample through the resonant filter and compress the output
// ----------------------------------------------------------------
F_INLINE static float32 RunResonantFilter(float32 Sample, const float32 Gain, const float32 Feedback0, const float32 Feedback1, float32& rHistory0, float32& rHistory1)
{
	Sample = Sample * Gain + rHistory0 * Feedback0 + rHistory1 * Feedback1;
	rHistory1 = rHistory0;
	rHistory0 = Sample;

	return CompressFilterOutput(Sample);
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------
// Function:	Start
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleVoice::Start(uint SampleOffset)
{
	if (m_pWaveform == nullptr || SampleOffset >= m_pWaveform->GetNumSamples())
		return false;

	m_Position = int64(SampleOffset) << F_AUDIO_MIXER_FRACTION_BITS;
	m_Flags = F_MOD_VOICE_FLAG_PLAYING;

	FMemory::Zero(m_aFilterHistory);

	SetStartLoop();

	bool bVolumeRamp = SampleOffset > 0 || FMath::Abs(m_pWaveform->GetPCM(0)[SampleOffset]) > MOD_VOICE_RAMP_SENSITIVITY;
	if (m_pWaveform->IsStereo() && !bVolumeRamp)
		bVolumeRamp = FMath::Abs(m_pWaveform->GetPCM(1)[SampleOffset]) > MOD_VOICE_RAMP_SENSITIVITY;

	if (bVolumeRamp)
	{
		// Start with volume ramping
		FMemory::Zero(m_aCurrentVolume);
	}
	else
	{
		// Start with full volume
		FMemory::Copy(m_aCurrentVolume, m_aVolume);
	}

	return true;
}

// ----------------------------------------------------------------
// Function:	Stop
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleVoice::Stop()
{
	// Drop the queued waveform on stop
	m_Flags &= ~F_MOD_VOICE_FLAG_SWAP_WAVEFORM;

	if (m_Flags & F_MOD_VOICE_FLAG_PLAYING)
	{
		m_ResumeFlags = m_Flags;
		m_ResumePosition = m_Position;
		m_MeanSquareEnvelope = 0.0f;

		if (m_aCurrentVolume[0] < FAudioUtil::SILENCE_LINEAR && m_aCurrentVolume[1] < FAudioUtil::SILENCE_LINEAR)
			m_Flags &= ~(F_MOD_VOICE_FLAG_PLAYING | F_MOD_VOICE_FLAG_STOPPING);
		else
			m_Flags |= F_MOD_VOICE_FLAG_STOPPING;

		m_Flags |= F_MOD_VOICE_FLAG_CAN_RESUME;

		return true;
	}

	return false;
}

// ----------------------------------------------------------------
// Function:	Resume
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleVoice::Resume()
{
	if (m_Flags & F_MOD_VOICE_FLAG_CAN_RESUME)
	{
		F_ASSERT(m_ResumePosition != -1);

		m_Flags = m_ResumeFlags & ~F_MOD_VOICE_FLAG_CAN_RESUME;
		m_Position = m_ResumePosition;
		m_ResumePosition = -1;

		return true;
	}

	return false;
}

// ----------------------------------------------------------------
// Function:	ReleaseSustainLoop
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVoice::ReleaseSustainLoop()
{
	if (m_pWaveform == nullptr || m_pWaveform->GetSustainLoopMode() == FModuleWaveform::LLoopMode::NONE)
		return;

	// Voice keeps the position as in IT and a stopped voice resumes on the new loop
	SetLoop(m_pWaveform->GetLoopMode(), m_pWaveform->GetLoopStart(), m_pWaveform->GetLoopEnd());

	m_Flags = GetReleasedLoopFlags(m_Flags, m_Position, m_LoopMode, m_LoopStart);
	m_ResumeFlags = GetReleasedLoopFlags(m_ResumeFlags, m_ResumePosition, m_LoopMode, m_LoopStart);
}

// ----------------------------------------------------------------
// Function:	SetBackwards
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVoice::SetBackwards(const bool bBackwards)
{
	// Ping-pong direction is independent
	if (bBackwards)
		m_Flags |= F_MOD_VOICE_FLAG_BACKWARDS;
	else
		m_Flags &= ~F_MOD_VOICE_FLAG_BACKWARDS;
}

// ----------------------------------------------------------------
// Function:	SetPosition
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVoice::SetPosition(const uint SampleOffset)
{
	if ((m_Flags & F_MOD_VOICE_FLAG_PLAYING) == 0 || (m_Flags & F_MOD_VOICE_FLAG_STOPPING) != 0)
		return;

	m_Position = int64(SampleOffset) << F_AUDIO_MIXER_FRACTION_BITS;

	// Stop playback past the end of an unlooped sample
	if (m_LoopMode == FModuleWaveform::LLoopMode::NONE && m_Position >= m_WaveformEnd)
		m_Flags &= ~F_MOD_VOICE_FLAG_PLAYING;
}

// ----------------------------------------------------------------
// Function:	SetWaveform
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVoice::SetWaveform(const FModuleWaveform* pWaveform)
{
	m_Flags = 0;
	m_pWaveform = pWaveform;
	m_WaveformEnd = int64(pWaveform->GetNumSamples()) << F_AUDIO_MIXER_FRACTION_BITS;

	SetStartLoop();
}

// ----------------------------------------------------------------
// Function:	SetInterpolation
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVoice::SetInterpolation(bool bInterpolation)
{
	m_bInterpolation.store(bInterpolation, std::memory_order_relaxed);
}

// ----------------------------------------------------------------
// Function:	QueueWaveformLoop
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleVoice::QueueWaveformLoop(const FModuleWaveform* pWaveform)
{
	F_ASSERT(pWaveform == nullptr || pWaveform->GetLoopMode() != FModuleWaveform::LLoopMode::NONE);

	if ((m_Flags & F_MOD_VOICE_FLAG_PLAYING) == 0 || (m_Flags & F_MOD_VOICE_FLAG_STOPPING) != 0)
		return false;

	F_ASSERT((m_Flags & F_MOD_VOICE_FLAG_BACKWARDS) == 0 && m_LoopMode != FModuleWaveform::LLoopMode::BIDIRECTIONAL);

	m_pSwapWaveform = pWaveform;
	m_Flags |= F_MOD_VOICE_FLAG_SWAP_WAVEFORM;

	return true;
}

// ----------------------------------------------------------------
// Function:	DeferLoop
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVoice::DeferLoop()
{
	if (m_LoopMode == FModuleWaveform::LLoopMode::FORWARD && m_LoopEnd < m_WaveformEnd && QueueWaveformLoop(m_pWaveform))
		SetLoop(FModuleWaveform::LLoopMode::NONE, 0, 0);
}

// ----------------------------------------------------------------
// Function:	ReplaceWaveform
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVoice::ReplaceWaveform(const FModuleWaveform* pOld, const FModuleWaveform* pNew)
{
	F_ASSERT(pNew->GetNumSamples() == pOld->GetNumSamples());

	if (m_pWaveform == pOld)
		m_pWaveform = pNew;
	if (m_pSwapWaveform == pOld)
		m_pSwapWaveform = pNew;
}

// ----------------------------------------------------------------
// Function:	IsPlaying
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleVoice::IsPlaying() const
{
	return (m_Flags & F_MOD_VOICE_FLAG_PLAYING) != 0;
}

// ----------------------------------------------------------------
// Function:	Reset
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVoice::Reset(const FAudioMixInfo&)
{
}

// ----------------------------------------------------------------
// Function:	Mix
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVoice::Mix(const FAudioMixInfo& MixInfo, float32 OuterVolume)
{
	F_ASSERT(MixInfo.m_nChannels == 2);

	if ((m_Flags & F_MOD_VOICE_FLAG_PLAYING) == 0)
		return;

	const bool bStopping = (m_Flags & F_MOD_VOICE_FLAG_STOPPING) != 0;
	if (bStopping && m_aCurrentVolume[0] < FAudioUtil::SILENCE_LINEAR && m_aCurrentVolume[1] < FAudioUtil::SILENCE_LINEAR)
	{
		m_Flags &= ~(F_MOD_VOICE_FLAG_PLAYING | F_MOD_VOICE_FLAG_STOPPING);
		return;
	}

	// Update step speed using 128-bit math to avoid overflow
	F_ASSERT_STATIC(F_AUDIO_MIXER_SAMPLE_RATE_RCP_BITS <= 32);
	const uint64 RcpHigh = MixInfo.m_SampleRateRcpI64 >> F_AUDIO_MIXER_SAMPLE_RATE_RCP_BITS;
	const uint64 RcpLow = MixInfo.m_SampleRateRcpI64 & ((uint64(1) << F_AUDIO_MIXER_SAMPLE_RATE_RCP_BITS) - 1);
	m_Speed = int64(m_SampleRate * RcpHigh + (m_SampleRate * RcpLow >> F_AUDIO_MIXER_SAMPLE_RATE_RCP_BITS));

	if (m_bMute)
		OuterVolume = 0.0f;

	const float32 TargetVolumeL = bStopping ? 0.0f : m_aVolume[0];
	const float32 TargetVolumeR = bStopping ? 0.0f : m_aVolume[1];

	const uint32 nFramesLeft = MixSelect<0, F_MOD_VOICE_MIX_STEREO>(ComputeMixFlags(TargetVolumeL, TargetVolumeR), MixInfo, OuterVolume, TargetVolumeL, TargetVolumeR);

	// Mix the rest of the buffer from the queued waveform
	if ((m_Flags & (F_MOD_VOICE_FLAG_PLAYING | F_MOD_VOICE_FLAG_SWAP_WAVEFORM)) == F_MOD_VOICE_FLAG_SWAP_WAVEFORM)
	{
		ApplyWaveformSwap();

		if ((m_Flags & F_MOD_VOICE_FLAG_PLAYING) != 0 && nFramesLeft > 0)
		{
			FAudioMixInfo SwapMixInfo = MixInfo;
			SwapMixInfo.m_pBuffer += (MixInfo.m_nFrames - nFramesLeft) * MixInfo.m_nChannels;
			SwapMixInfo.m_nFrames = nFramesLeft;
			SwapMixInfo.m_nSamples = nFramesLeft * MixInfo.m_nChannels;

			MixSelect<0, F_MOD_VOICE_MIX_STEREO>(ComputeMixFlags(TargetVolumeL, TargetVolumeR), SwapMixInfo, OuterVolume, TargetVolumeL, TargetVolumeR);
		}
	}
}

// ----------------------------------------------------------------
// Function:	SetStartLoop
// Description:	Select the sustain loop or fall back to the sample loop
// ----------------------------------------------------------------
void FModuleVoice::SetStartLoop()
{
	if (m_pWaveform->GetSustainLoopMode() != FModuleWaveform::LLoopMode::NONE)
		SetLoop(m_pWaveform->GetSustainLoopMode(), m_pWaveform->GetSustainLoopStart(), m_pWaveform->GetSustainLoopEnd());
	else
		SetLoop(m_pWaveform->GetLoopMode(), m_pWaveform->GetLoopStart(), m_pWaveform->GetLoopEnd());
}

// ----------------------------------------------------------------
// Function:	SetLoop
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVoice::SetLoop(FModuleWaveform::LLoopMode LoopMode, uint LoopStart, uint LoopEnd)
{
	m_LoopStart = int64(LoopStart) << F_AUDIO_MIXER_FRACTION_BITS;
	m_LoopEnd = int64(LoopEnd) << F_AUDIO_MIXER_FRACTION_BITS;
	m_LoopMode = LoopMode;
}

// ----------------------------------------------------------------
// Function:	ApplyWaveformSwap
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVoice::ApplyWaveformSwap()
{
	m_Flags &= ~F_MOD_VOICE_FLAG_SWAP_WAVEFORM;

	if (m_pSwapWaveform != nullptr)
	{
		const int64 PlayEnd = m_LoopMode == FModuleWaveform::LLoopMode::NONE ? m_WaveformEnd : m_LoopEnd;
		const int64 Overshoot = FMax(m_Position - PlayEnd, int64(0));

		m_pWaveform = m_pSwapWaveform;
		m_pSwapWaveform = nullptr;
		m_WaveformEnd = int64(m_pWaveform->GetNumSamples()) << F_AUDIO_MIXER_FRACTION_BITS;

		SetLoop(m_pWaveform->GetLoopMode(), m_pWaveform->GetLoopStart(), m_pWaveform->GetLoopEnd());

		// Speed above the loop length wraps more than once
		m_Position = m_LoopStart + Overshoot % (m_LoopEnd - m_LoopStart);
		m_Flags |= F_MOD_VOICE_FLAG_PLAYING | F_MOD_VOICE_FLAG_LOOPED;
	}
}

// ----------------------------------------------------------------
// Function:	ComputeMixFlags
// Description:	N/A
// ----------------------------------------------------------------
uint32 FModuleVoice::ComputeMixFlags(const float32 TargetVolumeL, const float32 TargetVolumeR) const
{
	uint32 MixFlags = 0;
	if (m_pWaveform->IsStereo())
		MixFlags |= F_MOD_VOICE_MIX_STEREO;
	if (m_bInterpolation.load(std::memory_order_relaxed))
		MixFlags |= F_MOD_VOICE_MIX_CUBIC;
	if (m_FilterCutoff >= 0)
		MixFlags |= F_MOD_VOICE_MIX_FILTER;
	if (m_aCurrentVolume[0] != TargetVolumeL || m_aCurrentVolume[1] != TargetVolumeR)
		MixFlags |= F_MOD_VOICE_MIX_RAMP;

	return MixFlags;
}

// ----------------------------------------------------------------
// Function:	MixSelect
// Description:	Select the mixer for the active flags and loop mode
// ----------------------------------------------------------------
template <uint32 TMixFlags, uint32 TFlag>
F_INLINE uint32 FModuleVoice::MixSelect(const uint32 MixFlags, const FAudioMixInfo& MixInfo, const float32 OuterVolume, const float32 TargetVolumeL, const float32 TargetVolumeR)
{
	if constexpr (TFlag == F_MOD_VOICE_MIX_END)
	{
		switch (m_LoopMode)
		{
			case FModuleWaveform::LLoopMode::NONE:
				return MixFrames<TMixFlags, FModuleWaveform::LLoopMode::NONE>(MixInfo, OuterVolume, TargetVolumeL, TargetVolumeR);
			case FModuleWaveform::LLoopMode::FORWARD:
				return MixFrames<TMixFlags, FModuleWaveform::LLoopMode::FORWARD>(MixInfo, OuterVolume, TargetVolumeL, TargetVolumeR);
			case FModuleWaveform::LLoopMode::BIDIRECTIONAL:
				return MixFrames<TMixFlags, FModuleWaveform::LLoopMode::BIDIRECTIONAL>(MixInfo, OuterVolume, TargetVolumeL, TargetVolumeR);
		}

		return 0;
	}
	else if (MixFlags & TFlag)
	{
		return MixSelect<TMixFlags | TFlag, TFlag << 1>(MixFlags, MixInfo, OuterVolume, TargetVolumeL, TargetVolumeR);
	}
	else
	{
		return MixSelect<TMixFlags, TFlag << 1>(MixFlags, MixInfo, OuterVolume, TargetVolumeL, TargetVolumeR);
	}
}

// ----------------------------------------------------------------
// Function:	MixFrames
// Description:	N/A
// ----------------------------------------------------------------
template <uint32 TMixFlags, FModuleWaveform::LLoopMode TLoopMode>
uint32 FModuleVoice::MixFrames(const FAudioMixInfo& MixInfo, const float32 OuterVolume, const float32 TargetVolumeL, const float32 TargetVolumeR)
{
	constexpr bool bStereo = (TMixFlags & F_MOD_VOICE_MIX_STEREO) != 0;
	constexpr bool bCubic = (TMixFlags & F_MOD_VOICE_MIX_CUBIC) != 0;
	constexpr bool bFilter = (TMixFlags & F_MOD_VOICE_MIX_FILTER) != 0;
	constexpr bool bRamp = (TMixFlags & F_MOD_VOICE_MIX_RAMP) != 0;

	const int16* pWaveformData = m_pWaveform->GetPCM(0);
	const int16* pWaveformDataR = m_pWaveform->GetPCM(1);
	const int64 WaveformEnd = m_WaveformEnd;
	const int64 LoopStart = m_LoopStart;
	const int64 LoopEnd = m_LoopEnd;
	const int64 Speed = m_Speed;
	const int iLoopStart = int(m_LoopStart >> F_AUDIO_MIXER_FRACTION_BITS);
	const int iLoopEnd = int(m_LoopEnd >> F_AUDIO_MIXER_FRACTION_BITS);
	const float32 RampSpeed = MOD_VOICE_RAMP_SPEED * MixInfo.m_SampleRateRcp;
	const float32 StereoDirect = m_bDownmix ? 0.5f : 1.0f;
	const float32 StereoCross = m_bDownmix ? 0.5f : 0.0f;

	float32 FilterGain = 1.0f;
	float32 FilterFeedback0 = 0.0f;
	float32 FilterFeedback1 = 0.0f;
	if constexpr (bFilter)
		ComputeResonantFilter(m_FilterCutoff, m_FilterResonance, MixInfo.m_SampleRate, FilterGain, FilterFeedback0, FilterFeedback1);

	uint32 nFrames = MixInfo.m_nFrames;
	auto pBuffer = MixInfo.m_pBuffer;
	float32 CurrentVolumeL = m_aCurrentVolume[0];
	float32 CurrentVolumeR = m_aCurrentVolume[1];
	float32 MeanSquareEnvelope = m_MeanSquareEnvelope;
	float32 FilterHistory0 = m_aFilterHistory[0];
	float32 FilterHistory1 = m_aFilterHistory[1];
	float32 FilterHistory2 = m_aFilterHistory[2];
	float32 FilterHistory3 = m_aFilterHistory[3];
	int64 Position = m_Position;
	uint8 Flags = m_Flags;

	for (; (Flags & F_MOD_VOICE_FLAG_PLAYING) && nFrames > 0; nFrames--)
	{
		float32 Sample = SampleWaveform<bCubic, TLoopMode>(pWaveformData, Position, Flags, iLoopStart, iLoopEnd);
		float32 SampleR = 0.0f;
		if constexpr (bStereo)
			SampleR = SampleWaveform<bCubic, TLoopMode>(pWaveformDataR, Position, Flags, iLoopStart, iLoopEnd);

		if constexpr (bFilter)
		{
			Sample = RunResonantFilter(Sample, FilterGain, FilterFeedback0, FilterFeedback1, FilterHistory0, FilterHistory1);
			if constexpr (bStereo)
				SampleR = RunResonantFilter(SampleR, FilterGain, FilterFeedback0, FilterFeedback1, FilterHistory2, FilterHistory3);
		}

		if constexpr (bStereo)
			MixInfo.m_MeanSquareFollower.Run((Sample*Sample + SampleR*SampleR) * 0.5f, MeanSquareEnvelope);
		else
			MixInfo.m_MeanSquareFollower.Run(Sample*Sample, MeanSquareEnvelope);

		if constexpr (bRamp)
		{
			RampVolume(CurrentVolumeL, TargetVolumeL, RampSpeed);
			RampVolume(CurrentVolumeR, TargetVolumeR, RampSpeed);
		}

		if constexpr (bStereo)
		{
			*pBuffer++ += (Sample * StereoDirect + SampleR * StereoCross) * CurrentVolumeL * OuterVolume;
			*pBuffer++ += (SampleR * StereoDirect + Sample * StereoCross) * CurrentVolumeR * OuterVolume;
		}
		else
		{
			*pBuffer++ += Sample * CurrentVolumeL * OuterVolume;
			*pBuffer++ += Sample * CurrentVolumeR * OuterVolume;
		}

		StepWaveform<TLoopMode>(Position, Flags, Speed, WaveformEnd, LoopStart, LoopEnd);
	}

	m_MeanSquareEnvelope = MeanSquareEnvelope;
	m_aCurrentVolume[0] = CurrentVolumeL;
	m_aCurrentVolume[1] = CurrentVolumeR;
	m_aFilterHistory[0] = FilterHistory0;
	m_aFilterHistory[1] = FilterHistory1;
	m_aFilterHistory[2] = FilterHistory2;
	m_aFilterHistory[3] = FilterHistory3;
	m_Position = Position;
	m_Flags = Flags;

	return nFrames;
}
