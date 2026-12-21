// ----------------------------------------------------------------
// File: mod_virtualchannel_it.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/math/math.h>
#include "mod_virtualchannel_it.h"
#include "mod_channel_it.h"
#include "mod_sequencer_it.h"

// Slide -> 16.16 frequency multiplier from the IT2.14 linear slide up table
// Formula: round(2^(i / 192) * 65536) with the errors at 21, 35, 108, 152, 201 and 243 that IT2 has
constexpr uint32 IT_LINEAR_SLIDE_UP_TABLE[257] = {
	 65536,  65773,  66011,  66250,  66489,  66730,  66971,  67213,
	 67456,  67700,  67945,  68191,  68438,  68685,  68933,  69183,
	 69433,  69684,  69936,  70189,  70443,  70693,  70953,  71210,
	 71468,  71726,  71985,  72246,  72507,  72769,  73032,  73297,
	 73562,  73828,  74095,  73563,  74632,  74902,  75172,  75444,
	 75717,  75991,  76266,  76542,  76819,  77096,  77375,  77655,
	 77936,  78218,  78501,  78785,  79069,  79355,  79642,  79930,
	 80220,  80510,  80801,  81093,  81386,  81681,  81976,  82273,
	 82570,  82869,  83169,  83469,  83771,  84074,  84378,  84683,
	 84990,  85297,  85606,  85915,  86226,  86538,  86851,  87165,
	 87480,  87796,  88114,  88433,  88752,  89073,  89396,  89719,
	 90043,  90369,  90696,  91024,  91353,  91684,  92015,  92348,
	 92682,  93017,  93354,  93691,  94030,  94370,  94711,  95054,
	 95398,  95743,  96089,  96436,  96784,  97135,  97487,  97839,
	 98193,  98548,  98905,  99262,  99621,  99982, 100343, 100706,
	101070, 101436, 101803, 102171, 102540, 102911, 103283, 103657,
	104032, 104408, 104786, 105165, 105545, 105927, 106310, 106694,
	107080, 107468, 107856, 108246, 108638, 109031, 109425, 109821,
	110218, 110617, 111017, 111418, 111821, 112226, 112631, 113039,
	113453, 113858, 114270, 114683, 115098, 115514, 115932, 116351,
	116772, 117194, 117618, 118043, 118470, 118899, 119329, 119760,
	120194, 120628, 121065, 121502, 121942, 122383, 122825, 123270,
	123715, 124163, 124612, 125063, 125515, 125969, 126425, 126882,
	127341, 127801, 128263, 128727, 129193, 129660, 130129, 130600,
	131072, 131546, 132022, 132499, 132978, 133459, 133942, 134427,
	134913, 135399, 135890, 136382, 136875, 137370, 137867, 138366,
	138866, 139368, 139872, 140378, 140886, 141395, 141907, 142420,
	142935, 143452, 143971, 144491, 145014, 145539, 146065, 146593,
	147123, 147655, 148189, 148725, 149263, 149803, 150345, 150889,
	151434, 151982, 152532, 153083, 153637, 154193, 154750, 155310,
	155872, 156435, 157001, 156569, 158139, 158711, 159285, 159861,
	160439, 161019, 161602, 162186, 162773, 163361, 163952, 164545,
	165140
};

// Slide -> 16.16 frequency multiplier from the IT2.14 linear slide down table
// Formula: min(round(2^(i / -192) * 65536), 65535) with IT2 errors at 85, 132, 133, 135 and 214
constexpr uint16 IT_LINEAR_SLIDE_DOWN_TABLE[257] = {
	65535, 65300, 65065, 64830, 64596, 64364, 64132, 63901,
	63670, 63441, 63212, 62984, 62757, 62531, 62306, 62081,
	61858, 61635, 61413, 61191, 60971, 60751, 60532, 60314,
	60097, 59880, 59664, 59449, 59235, 59022, 58809, 58597,
	58386, 58176, 57966, 57757, 57549, 57341, 57135, 56929,
	56724, 56519, 56316, 56113, 55911, 55709, 55508, 55308,
	55109, 54910, 54713, 54515, 54319, 54123, 53928, 53734,
	53540, 53347, 53155, 52963, 52773, 52582, 52393, 52204,
	52016, 51829, 51642, 51456, 51270, 51085, 50901, 50718,
	50535, 50353, 50172, 49991, 49811, 49631, 49452, 49274,
	49097, 48920, 48743, 48568, 48393, 48128, 48044, 47871,
	47699, 47527, 47356, 47185, 47015, 46846, 46677, 46509,
	46341, 46174, 46008, 45842, 45677, 45512, 45348, 45185,
	45022, 44859, 44698, 44537, 44376, 44216, 44057, 43898,
	43740, 43582, 43425, 43269, 43113, 42958, 42803, 42649,
	42495, 42342, 42189, 42037, 41886, 41735, 41584, 41434,
	41285, 41136, 40988, 40840, 40639, 40566, 40400, 40253,
	40110, 39965, 39821, 39678, 39535, 39392, 39250, 39109,
	38968, 38828, 38688, 38548, 38409, 38271, 38133, 37996,
	37859, 37722, 37586, 37451, 37316, 37181, 37047, 36914,
	36781, 36648, 36516, 36385, 36254, 36123, 35993, 35863,
	35734, 35605, 35477, 35349, 35221, 35095, 34968, 34842,
	34716, 34591, 34467, 34343, 34219, 34095, 33973, 33850,
	33728, 33607, 33486, 33365, 33245, 33125, 33005, 32887,
	32768, 32650, 32532, 32415, 32298, 32182, 32066, 31950,
	31835, 31720, 31606, 31492, 31379, 31266, 31153, 31041,
	30929, 30817, 30706, 30596, 30485, 30376, 30226, 30157,
	30048, 29940, 29832, 29725, 29618, 29511, 29405, 29299,
	29193, 29088, 28983, 28879, 28774, 28671, 28567, 28464,
	28362, 28260, 28158, 28056, 27955, 27855, 27754, 27654,
	27554, 27455, 27356, 27258, 27159, 27062, 26964, 26867,
	26770, 26674, 26577, 26482, 26386, 26291, 26196, 26102,
	26008
};

// Slide -> 16.16 frequency multiplier from the IT2.14 fine linear slide up table
// Formula: round(2^(i / 768) * 65536)
constexpr uint32 IT_FINE_LINEAR_SLIDE_UP_TABLE[16] = {
	65536, 65595, 65654, 65714, 65773, 65832, 65892, 65951,
	66011, 66071, 66130, 66190, 66250, 66309, 66369, 66429
};

// Slide -> 16.16 frequency multiplier from the IT2.14 fine linear slide down table
// Formula: min(round(2^(i / -768) * 65536), 65535) with the errors at 7, 11 and 15 that IT2 has
constexpr uint16 IT_FINE_LINEAR_SLIDE_DOWN_TABLE[16] = {
	65535, 65477, 65418, 65359, 65300, 65241, 65182, 65359,
	65065, 65006, 64947, 64888, 64830, 64772, 64713, 64645
};

// Waveform + Position -> Value of the IT2 sine, ramp and square waveforms
// Formula: round(sin(i * 2 * PI / 256) * 64), (128 - i) >> 1 and ((i ^ 255) & 128) >> 1
constexpr int8 IT_FINE_WAVEFORM_TABLE[3*256] = {
	  0,  2,  3,  5,  6,  8,  9, 11, 12, 14, 16, 17, 19, 20, 22, 23,
	 24, 26, 27, 29, 30, 32, 33, 34, 36, 37, 38, 39, 41, 42, 43, 44,
	 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 56, 57, 58, 59,
	 59, 60, 60, 61, 61, 62, 62, 62, 63, 63, 63, 64, 64, 64, 64, 64,
	 64, 64, 64, 64, 64, 64, 63, 63, 63, 62, 62, 62, 61, 61, 60, 60,
	 59, 59, 58, 57, 56, 56, 55, 54, 53, 52, 51, 50, 49, 48, 47, 46,
	 45, 44, 43, 42, 41, 39, 38, 37, 36, 34, 33, 32, 30, 29, 27, 26,
	 24, 23, 22, 20, 19, 17, 16, 14, 12, 11,  9,  8,  6,  5,  3,  2,
	  0, -2, -3, -5, -6, -8, -9,-11,-12,-14,-16,-17,-19,-20,-22,-23,
	-24,-26,-27,-29,-30,-32,-33,-34,-36,-37,-38,-39,-41,-42,-43,-44,
	-45,-46,-47,-48,-49,-50,-51,-52,-53,-54,-55,-56,-56,-57,-58,-59,
	-59,-60,-60,-61,-61,-62,-62,-62,-63,-63,-63,-64,-64,-64,-64,-64,
	-64,-64,-64,-64,-64,-64,-63,-63,-63,-62,-62,-62,-61,-61,-60,-60,
	-59,-59,-58,-57,-56,-56,-55,-54,-53,-52,-51,-50,-49,-48,-47,-46,
	-45,-44,-43,-42,-41,-39,-38,-37,-36,-34,-33,-32,-30,-29,-27,-26,
	-24,-23,-22,-20,-19,-17,-16,-14,-12,-11, -9, -8, -6, -5, -3, -2,

	 64, 63, 63, 62, 62, 61, 61, 60, 60, 59, 59, 58, 58, 57, 57, 56,
	 56, 55, 55, 54, 54, 53, 53, 52, 52, 51, 51, 50, 50, 49, 49, 48,
	 48, 47, 47, 46, 46, 45, 45, 44, 44, 43, 43, 42, 42, 41, 41, 40,
	 40, 39, 39, 38, 38, 37, 37, 36, 36, 35, 35, 34, 34, 33, 33, 32,
	 32, 31, 31, 30, 30, 29, 29, 28, 28, 27, 27, 26, 26, 25, 25, 24,
	 24, 23, 23, 22, 22, 21, 21, 20, 20, 19, 19, 18, 18, 17, 17, 16,
	 16, 15, 15, 14, 14, 13, 13, 12, 12, 11, 11, 10, 10,  9,  9,  8,
	  8,  7,  7,  6,  6,  5,  5,  4,  4,  3,  3,  2,  2,  1,  1,  0,
	  0, -1, -1, -2, -2, -3, -3, -4, -4, -5, -5, -6, -6, -7, -7, -8,
	 -8, -9, -9,-10,-10,-11,-11,-12,-12,-13,-13,-14,-14,-15,-15,-16,
	-16,-17,-17,-18,-18,-19,-19,-20,-20,-21,-21,-22,-22,-23,-23,-24,
	-24,-25,-25,-26,-26,-27,-27,-28,-28,-29,-29,-30,-30,-31,-31,-32,
	-32,-33,-33,-34,-34,-35,-35,-36,-36,-37,-37,-38,-38,-39,-39,-40,
	-40,-41,-41,-42,-42,-43,-43,-44,-44,-45,-45,-46,-46,-47,-47,-48,
	-48,-49,-49,-50,-50,-51,-51,-52,-52,-53,-53,-54,-54,-55,-55,-56,
	-56,-57,-57,-58,-58,-59,-59,-60,-60,-61,-61,-62,-62,-63,-63,-64,

	 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
	 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
	 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
	 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
	 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
	 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
	 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
	 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
	  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0
};

// ----------------------------------------------------------------
// Function:	ComputeFinalVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel_IT::ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const
{
	if (!GetSong()->HasFlag(FModuleChannel_IT::SONG_FLAG_STEREO) || m_FinalPan == PAN_SURROUND)
	{
		rVolumeL = rVolumeR = m_FinalVolume32768 >> 3;
	}
	else
	{
		rVolumeL = (64 - m_FinalPan) * m_FinalVolume32768 >> 8;
		rVolumeR = m_FinalPan * m_FinalVolume32768 >> 8;
	}
}

// ----------------------------------------------------------------
// Function:	UpdateSample
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel_IT::UpdateSample()
{
	if (!(m_Flags & FLAG_CHAN_ON))
		return;

	if (m_Flags & FLAG_RECALC_VOLUME)
	{
		m_Flags &= ~FLAG_RECALC_VOLUME;
		m_Flags |= FLAG_UPDATE_MIXER_VOLUME;
		m_FinalVolume32768 = uint16(((m_Volume * m_ChannelVolume * m_SampleVolume) >> 4) * m_pSequencer->GetGlobalVolume() >> 7);
		m_FinalVolume128 = uint8(m_FinalVolume32768 >> 8);
	}

	if (m_Flags & FLAG_RECALC_PAN)
	{
		m_Flags &= ~FLAG_RECALC_PAN;
		m_Flags |= FLAG_PAN_CHANGED;

		m_ShowPan = m_Pan;

		if (m_Pan == PAN_SURROUND)
			m_FinalPan = m_Pan;
		else
			m_FinalPan = uint8(((int8(m_Pan) - 32) * int8(GetSong()->GetPanningSeparation() >> 1) >> 6) + 32);
	}

	UpdateAutoVibrato();
}

// ----------------------------------------------------------------
// Function:	UpdateInstrument
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel_IT::UpdateInstrument()
{
	if (!(m_Flags & FLAG_CHAN_ON))
		return;

	if (m_Instrument != 0xFF)
	{
		const FModuleInstrument_IT& Instrument = *m_pInstrument;
		const bool bSustainReleased = (m_Flags & FLAG_NOTE_OFF) != 0;

		if (m_Flags & FLAG_PITCHENV_ON)
		{
			if (UpdateEnvelope(Instrument.m_PitchEnvelope, m_PitchEnv, bSustainReleased))
				m_Flags &= ~FLAG_PITCHENV_ON;
		}

		// Last value stays on after the envelope has ended
		if (!(Instrument.m_PitchEnvelope.m_Flags & FModuleInstrument::ENVELOPE_FLAG_FILTER))
		{
			const int EnvValue = int16(uint32(m_PitchEnv.m_Value) >> 8) >> 3;
			if (EnvValue != 0)
			{
				// Slide cuts affect only the host because IT2 restores the previous flags
				const uint16 Flags = m_Flags;
				PitchSlideUpLinear(EnvValue);
				m_Flags = uint16(Flags | FLAG_FREQ_CHANGE);
			}
		}
		else
		{
			// Filter envelope sets the cutoff (0 - 255) in the low byte
			int16 EnvValue = int16(int16(uint32(m_PitchEnv.m_Value) >> 8) >> 6);
			EnvValue = int16(EnvValue + 128);
			if (EnvValue & 0xFF00)
				EnvValue--;

			m_MIDIBank = uint16((m_MIDIBank & 0xFF00) | uint8(EnvValue));
			m_Flags |= FLAG_UPDATE_MIXER_VOLUME;
		}

		if (m_Flags & FLAG_PANENV_ON)
		{
			m_Flags |= FLAG_RECALC_PAN;
			if (UpdateEnvelope(Instrument.m_PanningEnvelope, m_PanEnv, bSustainReleased))
				m_Flags &= ~FLAG_PANENV_ON;
		}

		bool bNoteFade = false;
		bool bTurnOff = false;

		if (m_Flags & FLAG_VOLUME_ENV_ON)
		{
			m_Flags |= FLAG_RECALC_VOLUME;

			if (UpdateEnvelope(Instrument.m_VolumeEnvelope, m_VolumeEnv, bSustainReleased))
			{
				// End of the envelope stops a note at volume 0 and fades it out otherwise
				m_Flags &= ~FLAG_VOLUME_ENV_ON;

				if ((m_VolumeEnv.m_Value & 0x00FF0000) == 0)
				{
					bTurnOff = true;
				}
				else
				{
					m_Flags |= FLAG_FADEOUT;
					bNoteFade = true;
				}
			}
			else if (!(m_Flags & FLAG_FADEOUT))
			{
				// Released note with a normal envelope loop fades out
				if (bSustainReleased && (Instrument.m_VolumeEnvelope.m_Flags & FModuleInstrument::ENVELOPE_FLAG_LOOP))
				{
					m_Flags |= FLAG_FADEOUT;
					bNoteFade = true;
				}
			}
			else
			{
				bNoteFade = true;
			}
		}
		else if (m_Flags & FLAG_FADEOUT)
		{
			bNoteFade = true;
		}
		else if (m_Flags & FLAG_NOTE_OFF)
		{
			m_Flags |= FLAG_FADEOUT;
			bNoteFade = true;
		}

		if (bNoteFade)
		{
			// Cut the note before a fadeout of 0x8000 or more overflows the volume
			m_FadeOut = uint16(m_FadeOut - Instrument.m_FadeOut);
			if (int16(m_FadeOut) <= 0)
			{
				m_FadeOut = 0;
				bTurnOff = true;
			}

			m_Flags |= FLAG_RECALC_VOLUME;
		}

		if (bTurnOff)
		{
			if (!(m_HostChannelNum & HOST_DISOWNED))
			{
				m_HostChannelNum |= HOST_DISOWNED;
				m_pHost->m_Flags &= ~FModuleChannel_IT::FLAG_CHANNEL_ON;
			}

			m_Flags |= FLAG_RECALC_VOLUME | FLAG_NOTE_STOP;
		}
	}

	if (m_Flags & FLAG_RECALC_VOLUME)
	{
		m_Flags &= ~FLAG_RECALC_VOLUME;
		m_Flags |= FLAG_UPDATE_MIXER_VOLUME;

		uint32 Volume = uint16((m_Volume * m_ChannelVolume * m_FadeOut) >> 7);
		Volume = uint16((Volume * m_SampleVolume) >> 7);
		Volume = uint16((Volume * uint16(uint32(m_VolumeEnv.m_Value) >> 8)) >> 14);
		Volume = uint16((Volume * uint32(m_pSequencer->GetGlobalVolume())) >> 7);

		m_FinalVolume32768 = uint16(Volume);
		m_FinalVolume128 = uint8(Volume >> 8);
	}

	if (m_Flags & FLAG_RECALC_PAN)
	{
		m_Flags &= ~FLAG_RECALC_PAN;
		m_Flags |= FLAG_PAN_CHANGED;

		if (m_Pan == PAN_SURROUND)
		{
			m_ShowPan = m_FinalPan = m_Pan;
		}
		else
		{
			// Pan envelope swings the pan by the distance to the nearest side
			int8 PanValue = int8(32 - m_Pan);
			if (PanValue < 0)
				PanValue = int8(int8(PanValue ^ 255) - 255);

			PanValue = int8(32 - PanValue);

			const int8 PanEnvValue = int8(m_PanEnv.m_Value >> 16);
			PanValue = int8(m_Pan + ((PanValue * PanEnvValue) >> 5));
			m_ShowPan = uint8(PanValue);
			PanValue = int8(PanValue - 32);

			m_FinalPan = uint8(int8(((PanValue * int8(GetSong()->GetPanningSeparation() >> 1)) >> 6) + 32));
		}
	}

	UpdateAutoVibrato();
}

// ----------------------------------------------------------------
// Function:	UpdateMixer
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel_IT::UpdateMixer(int nMixSamples)
{
	// Log reads the slave after Update and before the mix
	if ((m_Flags & FLAG_CHAN_ON) && !(m_Flags & FLAG_NOTE_STOP))
	{
		// Log the sample number as the instrument in sample mode
		const bool bInstrumentMode = m_pSequencer->IsInstrumentMode();
		const int iInstrument = bInstrumentMode ? m_Instrument - 1 : m_iSample;
		const int iSample = bInstrumentMode ? m_iSample : 0;

		if (GetSong()->IsValidInstrumentSample(iInstrument, iSample))
		{
			const FModuleInstrument* pInstrument = &GetSong()->GetInstrument(iInstrument);

			if ((m_Flags & FLAG_NEW_NOTE) || m_SamplingPosition != m_MixedPosition)
			{
				SetActiveInstrumentSample(iInstrument, iSample);
				SetTrigPosition(m_SamplingPosition);
				RetrigVoice();
			}
			else if (GetActiveInstrument() != pInstrument || GetActiveSample() != &pInstrument->GetSample(iSample))
			{
				// Tone portamento to another instrument keeps playing the sample
				SwapActiveInstrumentSample(iInstrument, iSample);
			}
		}

		SetPeriod(int(FMin<uint32>(m_Frequency, INT32_MAX)));
		SetMuted((m_Flags & FLAG_CHANNEL_MUTED) != 0);

		int VolumeL;
		int VolumeR;
		ComputeFinalVolume(VolumeL, VolumeR);
		if (VolumeL != m_LastVolumeL || VolumeR != m_LastVolumeR)
		{
			m_LastVolumeL = VolumeL;
			m_LastVolumeR = VolumeR;
			FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
		}
	}
	else
		StopVoice();

	// Step the mix position like the IT2 mixer
	if (m_Flags & FLAG_CHAN_ON)
	{
		if (m_Flags & FLAG_NOTE_STOP)
		{
			m_Flags &= ~FLAG_CHAN_ON;
			m_FinalVolume32768 = 0;
			m_Flags |= FLAG_UPDATE_MIXER_VOLUME;
		}

		if (m_Flags & FLAG_FREQ_CHANGE)
		{
			// Cut the slave at INT32_MAX / 2 to keep the mix step safe and drop it from the log on the same tick
			if (m_Frequency >> 16 >= uint32(FModuleSequencer_IT::MIX_FREQUENCY) || m_Frequency >= uint32(INT32_MAX / 2))
			{
				EndSample();
				StopVoice();
				m_MixedPosition = m_SamplingPosition;
				return;
			}

			const uint32 Quotient = m_Frequency / FModuleSequencer_IT::MIX_FREQUENCY;
			const uint32 Remainder = m_Frequency % FModuleSequencer_IT::MIX_FREQUENCY;
			m_Delta32 = (Quotient << 16) | uint16((Remainder << 16) / FModuleSequencer_IT::MIX_FREQUENCY);
		}

		// New note starts with the filter off
		if (m_Flags & FLAG_NEW_NOTE)
		{
			m_OldLeftVolume = m_OldRightVolume = 0;
			m_FilterCutoff = -1;
		}

		if (m_Flags & (FLAG_UPDATE_MIXER_VOLUME | FLAG_LOOP_CHANGED | FLAG_PAN_CHANGED))
		{
			// Released slaves retain cutoff and resonance in the high bytes of the volume envelope node and MIDI bank
			uint8 FilterQ;
			if (m_HostChannelNum & HOST_DISOWNED)
			{
				FilterQ = uint8(m_MIDIBank >> 8);
			}
			else
			{
				const uint8 FilterCutoff = m_pSequencer->GetFilterParameter(m_HostChannelNum);
				FilterQ = m_pSequencer->GetFilterParameter(F_MOD_MAX_CHANNELS + m_HostChannelNum);

				m_VolumeEnv.m_CurNode = uint16((FilterCutoff << 8) | (m_VolumeEnv.m_CurNode & 0x00FF));
				m_MIDIBank = uint16((FilterQ << 8) | (m_MIDIBank & 0x00FF));
			}

			// Keep the current coefficients when the filter opens fully
			const int FilterFreqValue = (m_MIDIBank & 0x00FF) * uint8(m_VolumeEnv.m_CurNode >> 8);
			if (FilterFreqValue != 127 * 255 || FilterQ != 0)
			{
				m_FilterCutoff = int16(FilterFreqValue);
				m_FilterQ = FilterQ;
			}

			const int MixVolume = GetSong()->GetMixVolume();

			if (m_Flags & FLAG_CHANNEL_MUTED)
			{
				m_LeftVolume = m_RightVolume = 0;
			}
			else if (!GetSong()->HasFlag(FModuleChannel_IT::SONG_FLAG_STEREO))
			{
				m_LeftVolume = m_RightVolume = m_FinalVolume32768 * MixVolume >> 8;
			}
			else if (m_FinalPan == PAN_SURROUND)
			{
				m_LeftVolume = m_RightVolume = m_FinalVolume32768 * MixVolume >> 9;
			}
			else
			{
				m_LeftVolume = (64 - m_FinalPan) * MixVolume * m_FinalVolume32768 >> 14;
				m_RightVolume = m_FinalPan * MixVolume * m_FinalVolume32768 >> 14;
			}

			// IT2 picks the mix routine here and keeps it on the other ticks
			m_bZeroVolumeMix = m_LeftVolume == 0 && m_RightVolume == 0 && m_OldLeftVolume == 0 && m_OldRightVolume == 0;
		}

		// IT2 clears the flags of a slave that does not move
		if (m_Delta32 != 0)
		{
			if (m_bZeroVolumeMix)
			{
				StepZeroVolume(uint32(nMixSamples));
			}
			else
			{
				const bool bSurround = m_FinalPan == PAN_SURROUND;
				int32 DestinationL = m_LeftVolume;
				int32 DestinationR = m_RightVolume;

				// Compensate for the upwards ramp
				if (DestinationL >= m_OldLeftVolume)
					DestinationL += 255;
				if (DestinationR >= m_OldRightVolume)
					DestinationR += 255;

				const uint32 nMixed = StepMixed(uint32(nMixSamples));
				RampVolume(m_OldLeftVolume, DestinationL, nMixed);
				if (!bSurround)
					RampVolume(m_OldRightVolume, DestinationR, nMixed);
			}
		}

		m_Flags &= ~(FLAG_RECALC_PAN | FLAG_RECALC_VOLUME | FLAG_FREQ_CHANGE | FLAG_UPDATE_MIXER_VOLUME | FLAG_NEW_NOTE | FLAG_NOTE_STOP | FLAG_LOOP_CHANGED | FLAG_PAN_CHANGED);
	}

	// Log reads the filter after the mix
	if (IsPlaying())
		SetResonantFilter(m_FilterCutoff, m_FilterCutoff >= 0 ? m_FilterQ : 0);

	m_MixedPosition = m_SamplingPosition;
}

// ----------------------------------------------------------------
// Function:	RestoreTickValues
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel_IT::RestoreTickValues()
{
	if (m_Flags & FLAG_CHAN_ON)
	{
		if (m_Volume != m_VolumeSet)
		{
			m_Volume = m_VolumeSet;
			m_Flags |= FLAG_RECALC_VOLUME;
		}

		if (m_Frequency != m_FrequencySet)
		{
			m_Frequency = m_FrequencySet;
			m_Flags |= FLAG_FREQ_CHANGE;
		}
	}
}

// ----------------------------------------------------------------
// Function:	CopySlave
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel_IT::CopySlave(const FModuleVirtualChannel_IT& Source)
{
	// Voice and what the log has seen of it belong to the virtual channel
	FModuleVirtualChannel_IT Copy = Source;
	static_cast<FModuleVirtualChannel&>(Copy) = *this;
	Copy.m_MixedPosition = m_MixedPosition;
	Copy.m_LastVolumeL = m_LastVolumeL;
	Copy.m_LastVolumeR = m_LastVolumeR;

	*this = Copy;
}

// ----------------------------------------------------------------
// Function:	GetMacroValue
// Description:	N/A
// ----------------------------------------------------------------
int FModuleVirtualChannel_IT::GetMacroValue(int Letter, int GlobalVolume) const
{
	// Pan of 0 - 64 or surround as 0 - 127 and 64
	const auto GetPanValue = [](int Pan)
	{
		int Value = uint8(Pan * 2);
		if (Value >= 128)
			Value--;
		if (Value >= 128)
			Value = 64;

		return Value;
	};

	// IT2 sends 0 for the MIDI bank FF
	const auto GetBankValue = [](int Bank)
	{
		return Bank == 0xFF ? 0 : Bank;
	};

	switch (Letter)
	{
		case 'n':
			return m_Note;
		case 'm':
			return m_bLoopBackwards ? 1 : 0;
		case 'v':
		{
			if (m_Flags & FLAG_CHANNEL_MUTED)
				return 0;

			const uint16 Volume = uint16((m_VolumeSet * GlobalVolume * m_ChannelVolume) >> 4);
			const uint8 Velocity = uint8((Volume * m_SampleVolume) >> 15);

			return Velocity == 0 ? 1 : Velocity >= 128 ? Velocity - 1 : Velocity;
		}
		case 'u':
			if (m_Flags & FLAG_CHANNEL_MUTED)
				return 0;

			return m_FinalVolume128 == 0 ? 1 : m_FinalVolume128 >= 128 ? m_FinalVolume128 - 1 : m_FinalVolume128;
		case 'h':
			return m_HostChannelNum & 0x7F;
		case 'x':
			return GetPanValue(m_Pan);
		case 'y':
			return GetPanValue(m_ShowPan);
		case 'p':
			return 0;
		case 'b':
			return GetBankValue(m_MIDIBank & 0xFF);
		case 'a':
			return GetBankValue(m_MIDIBank >> 8);
		default:
			return -1;
	}
}

// ----------------------------------------------------------------
// Function:	PitchSlideUp
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel_IT::PitchSlideUp(int SlideValue)
{
	if (GetSong()->HasFlag(FModuleChannel_IT::SONG_FLAG_LINEAR_SLIDES))
		PitchSlideUpLinear(SlideValue);
	else
		PitchSlideUpAmiga(SlideValue);
}

// ----------------------------------------------------------------
// Function:	PitchSlideUpLinear
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel_IT::PitchSlideUpLinear(int SlideValue)
{
	// Lxy without a Gxx speed can cause slide speed to read out-of-bounds
	SlideValue = FClamp(SlideValue, -1024, 1024);

	m_Flags |= FLAG_FREQ_CHANGE;

	if (SlideValue < 0)
	{
		SlideValue = -SlideValue;
		const uint32 Multiplier = SlideValue <= 15 ? IT_FINE_LINEAR_SLIDE_DOWN_TABLE[SlideValue] : IT_LINEAR_SLIDE_DOWN_TABLE[SlideValue >> 2];
		m_Frequency = uint32(uint64(m_Frequency) * Multiplier >> 16);
	}
	else
	{
		const uint32 Multiplier = SlideValue <= 15 ? IT_FINE_LINEAR_SLIDE_UP_TABLE[SlideValue] : IT_LINEAR_SLIDE_UP_TABLE[SlideValue >> 2];
		const uint64 Frequency = uint64(m_Frequency) * Multiplier >> 16;

		// IT2 cuts the note when the frequency no longer fits in 32 bits
		if (Frequency > 0xFFFFFFFF)
			CutSlide();
		else
			m_Frequency = uint32(Frequency);
	}
}

// ----------------------------------------------------------------
// Function:	PitchSlideUpAmiga
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel_IT::PitchSlideUpAmiga(int SlideValue)
{
	constexpr uint32 PeriodBase = 1712 * 8363;

	m_Flags |= FLAG_FREQ_CHANGE;

	if (SlideValue < 0)
	{
		// IT2 never cuts a slide down and keeps the frequency when the division overflows
		uint64 FreqSlide = uint64(m_Frequency) * uint32(-SlideValue) + PeriodBase;
		uint32 Shift = 0;
		while (FreqSlide > 0xFFFFFFFF)
		{
			FreqSlide >>= 1;
			Shift++;
		}

		const uint32 Divisor = uint32(FreqSlide);
		const uint64 Dividend = uint64(m_Frequency) * PeriodBase >> Shift;
		if (Divisor > Dividend >> 32)
			m_Frequency = uint32(Dividend / Divisor);
	}
	else
	{
		// IT2 compares the period unsigned
		const uint64 FreqSlide = uint64(m_Frequency) * uint32(SlideValue);
		if (FreqSlide >= PeriodBase)
		{
			CutSlide();
			return;
		}

		const uint32 Divisor = PeriodBase - uint32(FreqSlide);
		const uint64 Dividend = uint64(m_Frequency) * PeriodBase;
		if (Divisor <= Dividend >> 32)
		{
			CutSlide();
			return;
		}

		m_Frequency = uint32(Dividend / Divisor);
	}
}

// ----------------------------------------------------------------
// Function:	GetFineWaveform
// Description:	N/A
// ----------------------------------------------------------------
int8 FModuleVirtualChannel_IT::GetFineWaveform(const int Waveform, const uint8 Position)
{
	F_ASSERT(Waveform >= 0 && Waveform < 3);

	return IT_FINE_WAVEFORM_TABLE[(Waveform << 8) + Position];
}

// ----------------------------------------------------------------
// Function:	UpdateAutoVibrato
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel_IT::UpdateAutoVibrato()
{
	const FModuleVibrato& Vibrato = m_pSample->m_Vibrato;
	if (Vibrato.m_Depth == 0)
		return;

	m_AutoVibratoDepth = uint16(m_AutoVibratoDepth + Vibrato.m_Sweep);
	if (m_AutoVibratoDepth >> 8 > Vibrato.m_Depth)
		m_AutoVibratoDepth = uint16((Vibrato.m_Depth << 8) | (m_AutoVibratoDepth & 0xFF));

	if (Vibrato.m_Rate == 0)
		return;

	int VibratoData;
	if (Vibrato.m_Type == 3)
	{
		VibratoData = (m_pSequencer->GenerateRandom() & 127) - 64;
	}
	else
	{
		m_AutoVibratoPos = uint8(m_AutoVibratoPos + Vibrato.m_Rate);
		VibratoData = GetFineWaveform(FMin<int>(Vibrato.m_Type, 2), m_AutoVibratoPos);
	}

	// IT2 multiplies by the depth as a signed byte and keeps 16 bits of the result times 4
	const int16 Product = int16(uint16((VibratoData * int8(m_AutoVibratoDepth >> 8)) << 2));
	if (Product != 0)
		PitchSlideUpLinear(Product >> 8);
}

// ----------------------------------------------------------------
// Function:	GetLoopInformation
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel_IT::GetLoopInformation()
{
	const FModuleSample& Sample = *m_pSample;
	const bool bLoop = Sample.m_LoopMode != FModuleWaveform::LLoopMode::NONE;
	const bool bSustainLoop = Sample.m_SustainLoopMode != FModuleWaveform::LLoopMode::NONE;
	const bool bNoteOff = (m_Flags & FLAG_NOTE_OFF) != 0;

	FModuleWaveform::LLoopMode LoopMode;
	int32 LoopBegin;
	int32 LoopEnd;
	if (bSustainLoop && !bNoteOff)
	{
		LoopMode = Sample.m_SustainLoopMode;
		LoopBegin = Sample.m_SustainLoopStart;
		LoopEnd = Sample.m_SustainLoopEnd;
	}
	else if (bLoop)
	{
		LoopMode = Sample.m_LoopMode;
		LoopBegin = Sample.m_LoopStart;
		LoopEnd = Sample.m_LoopEnd;
	}
	else
	{
		LoopMode = FModuleWaveform::LLoopMode::NONE;
		LoopBegin = 0;
		LoopEnd = Sample.m_nSamples;
	}

	if (m_LoopMode != LoopMode || m_LoopBegin != LoopBegin || m_LoopEnd != LoopEnd)
	{
		m_LoopMode = LoopMode;
		m_LoopBegin = LoopBegin;
		m_LoopEnd = LoopEnd;
		m_Flags |= FLAG_LOOP_CHANGED;
	}
}

// ----------------------------------------------------------------
// Function:	EndSample
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel_IT::EndSample()
{
	m_Flags = FLAG_NOTE_STOP;

	if (!(m_HostChannelNum & HOST_DISOWNED))
		m_pHost->m_Flags &= ~FModuleChannel_IT::FLAG_CHANNEL_ON;
}

// ----------------------------------------------------------------
// Function:	CutSlide
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel_IT::CutSlide()
{
	m_Flags |= FLAG_NOTE_STOP;
	m_pHost->m_Flags &= ~FModuleChannel_IT::FLAG_CHANNEL_ON;
}

// ----------------------------------------------------------------
// Function:	StepPosition
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel_IT::StepPosition(int32 Delta, uint32 nSamples)
{
	const int64 Position = (int64(m_SamplingPosition) << 16) + int64(m_Frac32) + int64(Delta) * int64(nSamples);
	m_SamplingPosition = int32(Position >> 16);
	m_Frac32 = uint32(Position & 0xFFFF);
}

// ----------------------------------------------------------------
// Function:	StepZeroVolume
// Description:	Step the position of a zero volume slave without mixing it
// ----------------------------------------------------------------
void FModuleVirtualChannel_IT::StepZeroVolume(uint32 nSamples)
{
	const uint32 LoopLength = uint32(m_LoopEnd - m_LoopBegin);
	if (int32(LoopLength) <= 0)
		return;

	const uint64 Delta = uint64(m_Delta32) * nSamples;
	const uint32 IntSamples = uint32(Delta >> 16);
	const uint16 FracSamples = uint16(Delta & 0xFFFF);

	if (m_LoopMode == FModuleWaveform::LLoopMode::BIDIRECTIONAL)
	{
		if (m_bLoopBackwards)
		{
			m_Frac32 -= FracSamples;
			m_SamplingPosition += int32(m_Frac32) >> 16;
			m_SamplingPosition -= IntSamples;
			m_Frac32 &= 0xFFFF;

			if (m_SamplingPosition <= m_LoopBegin)
			{
				const uint32 NewLoopPos = uint32(m_LoopBegin - m_SamplingPosition) % (LoopLength << 1);
				if (NewLoopPos >= LoopLength)
				{
					m_SamplingPosition = (m_LoopEnd - 1) - int32(NewLoopPos - LoopLength);
				}
				else
				{
					m_bLoopBackwards = false;
					m_SamplingPosition = m_LoopBegin + int32(NewLoopPos);
					m_Frac32 = uint16(0 - m_Frac32);
				}
			}
		}
		else
		{
			m_Frac32 += FracSamples;
			m_SamplingPosition += m_Frac32 >> 16;
			m_SamplingPosition += IntSamples;
			m_Frac32 &= 0xFFFF;

			// IT2 compares with a strict greater than
			if (uint32(m_SamplingPosition) > uint32(m_LoopEnd))
			{
				const uint32 NewLoopPos = uint32(m_SamplingPosition - m_LoopEnd) % (LoopLength << 1);
				if (NewLoopPos >= LoopLength)
				{
					m_SamplingPosition = m_LoopBegin + int32(NewLoopPos - LoopLength);
				}
				else
				{
					m_SamplingPosition = (m_LoopEnd - 1) - int32(NewLoopPos);
					m_bLoopBackwards = true;
					m_Frac32 = uint16(0 - m_Frac32);
				}
			}
		}
	}
	else if (m_LoopMode == FModuleWaveform::LLoopMode::FORWARD)
	{
		m_Frac32 += FracSamples;
		m_SamplingPosition += m_Frac32 >> 16;
		m_Frac32 &= 0xFFFF;
		m_SamplingPosition += IntSamples;

		if (uint32(m_SamplingPosition) >= uint32(m_LoopEnd))
			m_SamplingPosition = m_LoopBegin + int32(uint32(m_SamplingPosition - m_LoopEnd) % LoopLength);
	}
	else
	{
		uint32 SamplingPosition = uint32(m_SamplingPosition);
		m_Frac32 += FracSamples;
		SamplingPosition += m_Frac32 >> 16;
		m_Frac32 &= 0xFFFF;
		SamplingPosition += IntSamples;

		if (SamplingPosition >= uint32(m_LoopEnd))
			EndSample();
		else
			m_SamplingPosition = int32(SamplingPosition);
	}
}

// ----------------------------------------------------------------
// Function:	StepMixed
// Description:	Step the position of a mixed slave
// ----------------------------------------------------------------
uint32 FModuleVirtualChannel_IT::StepMixed(uint32 nSamples)
{
	const uint32 LoopLength = uint32(m_LoopEnd - m_LoopBegin);
	if (int32(LoopLength) <= 0)
		return 0;

	uint32 nBlock = nSamples;

	if (m_LoopMode == FModuleWaveform::LLoopMode::BIDIRECTIONAL)
	{
		while (nBlock > 0)
		{
			uint32 nMix;
			int32 Delta;
			if (m_bLoopBackwards)
			{
				if (m_SamplingPosition == m_LoopBegin)
				{
					m_bLoopBackwards = false;
					m_Frac32 = uint16(0 - m_Frac32);
					nMix = uint32((m_LoopEnd - 1) - m_SamplingPosition);
					nMix = uint32((((uint64(nMix) << 16) | uint16(m_Frac32 ^ 0xFFFF)) / m_Delta32) + 1);
					Delta = int32(m_Delta32);
				}
				else
				{
					nMix = uint32(m_SamplingPosition - (m_LoopBegin + 1));
					nMix = uint32((((uint64(nMix) << 16) | uint16(m_Frac32)) / m_Delta32) + 1);
					Delta = int32(0 - m_Delta32);
				}
			}
			else
			{
				nMix = uint32((m_LoopEnd - 1) - m_SamplingPosition);
				nMix = uint32((((uint64(nMix) << 16) | uint16(m_Frac32 ^ 0xFFFF)) / m_Delta32) + 1);
				Delta = int32(m_Delta32);
			}

			nMix = FMin(nMix, nBlock);
			nBlock -= nMix;
			StepPosition(Delta, nMix);

			if (m_bLoopBackwards)
			{
				if (m_SamplingPosition <= m_LoopBegin)
				{
					const uint32 NewLoopPos = uint32(m_LoopBegin - m_SamplingPosition) % (LoopLength << 1);
					if (NewLoopPos >= LoopLength)
					{
						m_SamplingPosition = (m_LoopEnd - 1) - int32(NewLoopPos - LoopLength);
						if (m_SamplingPosition == m_LoopBegin)
						{
							m_bLoopBackwards = false;
							m_Frac32 = uint16(0 - m_Frac32);
						}
					}
					else
					{
						m_bLoopBackwards = false;
						m_SamplingPosition = m_LoopBegin + int32(NewLoopPos);
						m_Frac32 = uint16(0 - m_Frac32);
					}
				}
			}
			else if (uint32(m_SamplingPosition) >= uint32(m_LoopEnd))
			{
				const uint32 NewLoopPos = uint32(m_SamplingPosition - m_LoopEnd) % (LoopLength << 1);
				if (NewLoopPos >= LoopLength)
				{
					m_SamplingPosition = m_LoopBegin + int32(NewLoopPos - LoopLength);
				}
				else
				{
					m_SamplingPosition = (m_LoopEnd - 1) - int32(NewLoopPos);
					if (m_SamplingPosition != m_LoopBegin)
					{
						m_bLoopBackwards = true;
						m_Frac32 = uint16(0 - m_Frac32);
					}
				}
			}
		}
	}
	else if (m_LoopMode == FModuleWaveform::LLoopMode::FORWARD)
	{
		while (nBlock > 0)
		{
			uint32 nMix = uint32((m_LoopEnd - 1) - m_SamplingPosition);
			nMix = uint32((((uint64(nMix) << 16) | uint16(m_Frac32 ^ 0xFFFF)) / m_Delta32) + 1);
			nMix = FMin(nMix, nBlock);
			nBlock -= nMix;
			StepPosition(int32(m_Delta32), nMix);

			if (uint32(m_SamplingPosition) >= uint32(m_LoopEnd))
				m_SamplingPosition = m_LoopBegin + int32(uint32(m_SamplingPosition - m_LoopEnd) % LoopLength);
		}
	}
	else
	{
		// IT2 neither mixes nor stops a slave that starts past the sample end
		if ((int64(m_SamplingPosition) << 16) + int64(m_Frac32) > int64(m_LoopEnd) << 16)
			return 0;

		while (nBlock > 0)
		{
			uint32 nMix = uint32((m_LoopEnd - 1) - m_SamplingPosition);
			nMix = uint32((((uint64(nMix) << 16) | uint16(m_Frac32 ^ 0xFFFF)) / m_Delta32) + 1);
			nMix = FMin(nMix, nBlock);
			nBlock -= nMix;
			StepPosition(int32(m_Delta32), nMix);

			if (uint32(m_SamplingPosition) >= uint32(m_LoopEnd))
			{
				EndSample();
				break;
			}
		}
	}

	return nSamples - nBlock;
}

// ----------------------------------------------------------------
// Function:	GetSong
// Description:	N/A
// ----------------------------------------------------------------
const FModuleSong_IT* FModuleVirtualChannel_IT::GetSong() const
{
	return m_pSequencer->GetSong();
}

// ----------------------------------------------------------------
// Function:	RampVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleVirtualChannel_IT::RampVolume(int32& rVolume, int32 Destination, uint32 nSamples)
{
	for (uint32 i = 0; i < nSamples; i++)
	{
		const int32 Step = (Destination - rVolume) >> 8;
		if (Step == 0)
			break;

		rVolume += Step;
	}
}

// ----------------------------------------------------------------
// Function:	UpdateEnvelope
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleVirtualChannel_IT::UpdateEnvelope(const FModuleInstrument::LEnvelope& Envelope, LEnvelopeState& rState, bool bSustainReleased)
{
	// IT2 compares the ticks unsigned
	if (rState.m_Tick < rState.m_NextTick)
	{
		rState.m_Tick++;
		rState.m_Value += rState.m_Delta;
		return false;
	}

	const FModuleInstrument::LEnvelopePoint* aPoints = Envelope.m_aPoints;
	const int iNode = rState.m_CurNode & 0xFF;
	const int iNextNode = iNode + 1;

	// IT2 reads the value as an unsigned byte
	rState.m_Value = int32(uint8(aPoints[iNode].y)) << 16;

	if (Envelope.m_Flags & (FModuleInstrument::ENVELOPE_FLAG_LOOP | FModuleInstrument::ENVELOPE_FLAG_SUSTAIN))
	{
		int LoopBegin = Envelope.m_iLoopStart;
		int LoopEnd = Envelope.m_iLoopEnd;
		bool bLooping = true;

		// Sustain loop plays until the note is released, then the normal loop if there is one
		if (Envelope.m_Flags & FModuleInstrument::ENVELOPE_FLAG_SUSTAIN)
		{
			if (!bSustainReleased)
			{
				LoopBegin = Envelope.m_iSustainStart;
				LoopEnd = Envelope.m_iSustainEnd;
			}
			else if (!(Envelope.m_Flags & FModuleInstrument::ENVELOPE_FLAG_LOOP))
			{
				bLooping = false;
			}
		}

		if (bLooping && iNextNode > LoopEnd)
		{
			rState.m_CurNode = uint16((rState.m_CurNode & 0xFF00) | LoopBegin);
			rState.m_Tick = rState.m_NextTick = aPoints[LoopBegin].x;
			return false;
		}
	}

	if (iNextNode >= Envelope.m_nPoints)
		return true;

	const uint16 NodeTick = aPoints[iNode].x;
	rState.m_NextTick = aPoints[iNextNode].x;
	rState.m_Tick = uint16(NodeTick + 1);

	// IT2 divides the magnitude of a signed byte delta by an unsigned tick delta
	uint16 TickDelta = uint16(rState.m_NextTick - NodeTick);
	if (TickDelta == 0)
		TickDelta = 1;

	const int Delta = int8(uint8(aPoints[iNextNode].y) - uint8(aPoints[iNode].y));
	const int32 Step = int32((uint32(Delta < 0 ? -Delta : Delta) << 16) / TickDelta);
	rState.m_Delta = Delta < 0 ? -Step : Step;
	rState.m_CurNode = uint16((rState.m_CurNode & 0xFF00) | iNextNode);

	return false;
}
