// ----------------------------------------------------------------
// File: mod_channel_xt.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/audio/mod/replayer/mod_replayer.h>
#include "mod_channel_xt.h"

constexpr uint8 XT_NOTE_OFF					= 0xFF;
constexpr uint8 XT_BUFFER_NOTE				= 0x80;
constexpr uint8 XT_MAX_SCRATCH_NOTE			= 0x6B;
constexpr uint16 XT_MAX_PITCH				= 0x6B0;	// Portamento up stops here
constexpr uint16 XT_MIN_PITCH				= 1;		// Portamento down stops here
constexpr uint16 XT_VOLUME_VIBRATO_PHASE	= 0x4000;	// Volume vibrato starts at the top of the wave
constexpr uint32 XT_GUS_VOLUME_SCALE		= 8192;

// 12-bit GUS volumes of the volumes at the X-Tracker master volume of 200
constexpr uint16 XT_GUS_VOLUMES[256] = {
	768, 1024, 2176, 2303, 2432, 2496, 2592, 2624, 2688, 2752, 2784, 2832, 2848, 2880, 2896, 2928,
	2960, 2976, 3008, 3024, 3056, 3071, 3088, 3104, 3112, 3128, 3136, 3152, 3160, 3176, 3192, 3200,
	3216, 3224, 3240, 3248, 3264, 3280, 3288, 3304, 3312, 3327, 3332, 3340, 3348, 3352, 3360, 3364,
	3372, 3376, 3384, 3392, 3396, 3404, 3408, 3416, 3420, 3428, 3436, 3440, 3448, 3452, 3460, 3464,
	3472, 3480, 3484, 3492, 3496, 3504, 3508, 3516, 3524, 3528, 3536, 3540, 3548, 3552, 3560, 3568,
	3572, 3580, 3583, 3588, 3590, 3594, 3598, 3600, 3604, 3606, 3610, 3612, 3616, 3620, 3622, 3626,
	3628, 3632, 3634, 3638, 3642, 3644, 3648, 3650, 3654, 3656, 3660, 3664, 3666, 3670, 3672, 3676,
	3678, 3682, 3686, 3688, 3692, 3694, 3698, 3700, 3704, 3708, 3710, 3714, 3716, 3720, 3722, 3726,
	3730, 3732, 3736, 3738, 3742, 3744, 3748, 3750, 3754, 3758, 3760, 3764, 3766, 3770, 3772, 3776,
	3780, 3782, 3786, 3788, 3792, 3794, 3798, 3802, 3804, 3808, 3810, 3814, 3816, 3820, 3824, 3826,
	3830, 3832, 3836, 3838, 3841, 3843, 3844, 3846, 3847, 3849, 3850, 3852, 3854, 3855, 3857, 3858,
	3860, 3861, 3863, 3865, 3866, 3868, 3869, 3871, 3872, 3874, 3876, 3877, 3879, 3880, 3882, 3883,
	3885, 3887, 3888, 3890, 3891, 3893, 3894, 3896, 3898, 3899, 3901, 3902, 3904, 3905, 3907, 3909,
	3910, 3912, 3913, 3915, 3916, 3918, 3920, 3921, 3923, 3924, 3926, 3927, 3929, 3931, 3932, 3934,
	3935, 3937, 3938, 3940, 3942, 3943, 3945, 3946, 3948, 3949, 3951, 3953, 3954, 3956, 3957, 3959,
	3960, 3962, 3964, 3965, 3967, 3968, 3970, 3971, 3973, 3975, 3976, 3978, 3979, 3981, 3982, 3984,
};

// Half a sine wave of the vibratos
constexpr uint8 XT_SINE[128] = {
	0, 6, 13, 19, 25, 31, 37, 44, 50, 56, 62, 68, 74, 80, 86, 92,
	98, 103, 109, 115, 120, 126, 131, 136, 142, 147, 152, 157, 162, 167, 171, 176,
	180, 185, 189, 193, 197, 201, 205, 208, 212, 215, 219, 222, 225, 228, 231, 233,
	236, 238, 240, 242, 244, 246, 247, 249, 250, 251, 252, 253, 254, 254, 255, 255,
	255, 255, 255, 254, 254, 253, 252, 251, 250, 249, 247, 246, 244, 242, 240, 238,
	236, 233, 231, 228, 225, 222, 219, 215, 212, 208, 205, 201, 197, 193, 189, 185,
	180, 176, 171, 167, 162, 157, 152, 147, 142, 136, 131, 126, 120, 115, 109, 103,
	98, 92, 86, 80, 74, 68, 62, 56, 50, 44, 37, 31, 25, 19, 13, 6,
};

// ----------------------------------------------------------------
// Function:	XT_GetGusAmplitude
// Description:	Returns the linear amplitude of a 12-bit GUS volume
// ----------------------------------------------------------------
static uint64 XT_GetGusAmplitude(const uint16 Volume)
{
	return uint64(256 + (Volume & 0xFF)) << (Volume >> 8);
}

// ----------------------------------------------------------------
// Function:	FModuleChannel_XT
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel_XT::FModuleChannel_XT(FModuleSequencer_XT* pSequencer)
	: m_pSequencer(pSequencer)
{
}

// ----------------------------------------------------------------
// Function:	ProcessRow
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_XT::ProcessRow(FModuleState* pState, const FModuleNote&)
{
	// Track starts at the pan of the song
	if (!m_bStarted)
	{
		m_Pan = uint8(GetPanning());
		m_bStarted = true;
	}

	// Skip tracks outside the current pattern
	if (GetChannel() < m_pSequencer->GetNumTracks())
		ReadCell(m_pSequencer->GetSong()->GetCell(pState->GetPattern(), pState->GetRow(), GetChannel()));
}

// ----------------------------------------------------------------
// Function:	ProcessEffects
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_XT::ProcessEffects(FModuleState* pState)
{
	// Row delay ticks skip all effects
	if (GetChannel() >= m_pSequencer->GetNumTracks() || pState->GetTick() >= pState->GetSpeed())
		return;

	RunInstrumentEffect();
	RunNoteEffect(pState->GetSpeed() - pState->GetTick());
	RunVolumeEffect();
}

// ----------------------------------------------------------------
// Function:	ComputeFinalVolume
// Description:	Split GUS volume between the left and right channels
// ----------------------------------------------------------------
void FModuleChannel_XT::ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const
{
	const uint64 MaxAmplitude = XT_GetGusAmplitude(XT_GUS_VOLUMES[255]);
	const uint32 Amplitude = uint32((XT_GetGusAmplitude(m_GusVolume) * XT_GUS_VOLUME_SCALE + MaxAmplitude / 2) / MaxAmplitude);

	const uint32 Pan = m_iVoice >= 0 ? m_pSequencer->GetVoicePan(m_iVoice) : 0;

	rVolumeL = int(Amplitude * (15 - Pan) / 15);
	rVolumeR = int(Amplitude * Pan / 15);
}

// ----------------------------------------------------------------
// Function:	ComputeFinalFrequency
// Description:	N/A
// ----------------------------------------------------------------
int FModuleChannel_XT::ComputeFinalFrequency() const
{
	const uint16 Frequency = m_iVoice >= 0 ? m_pSequencer->GetVoiceFrequency(m_iVoice) : 0;

	// GUS ignores bit 0 of the frequency control with 32 voices
	return int(uint32(Frequency & 0xFFFE) * m_pSequencer->GetSong()->GetGusRate() / 1024);
}

// ----------------------------------------------------------------
// Function:	UpdateVoice
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_XT::UpdateVoice()
{
	if (GetChannel() >= m_pSequencer->GetNumTracks())
	{
		StopGusVoice();
		return;
	}

	const FModuleSong_XT* pSong = m_pSequencer->GetSong();
	const FModuleSong_XT::LSampleHeader& Header = pSong->GetSampleHeader(m_iSample);
	bool bStarted = false;

	if (m_Flags & FLAG_START)
	{
		m_Flags &= ~FLAG_START;
		StopGusVoice();
		if (Header.m_bData)
			m_iVoice = sint8(m_pSequencer->AllocateVoice());
		if (m_iVoice >= 0)
		{
			SetActiveInstrumentSample(m_iSample - 1, 0);
			RetrigVoice();
			FlagMixerChange(F_MOD_MIXERCHANGE_PERIOD);
			bStarted = true;
		}
	}

	const bool bVoice = m_iVoice >= 0;
	if (m_Flags & FLAG_START_TYPE)
	{
		m_Flags &= ~FLAG_START_TYPE;
		switch (m_StartType)
		{
			case START_STOP:
				StopGusVoice();
				break;
			case START_STOP_LOOP:
				if (bVoice)
					ReleaseSustainLoop();
				break;
			case START_INVERT:
				if (bVoice)
					SetBackwards(!IsBackwards());
				break;
			case START_POSITION:
				if (bVoice)
				{
					// GUS wraps a position past the loop end into the loop
					uint32 Position = uint32(m_InstrumentB) << 16 | m_InstrumentA;
					if (Header.m_bLoop && Position >= Header.m_LoopEnd)
						Position = Header.m_LoopStart + (Position - Header.m_LoopStart) % (Header.m_LoopEnd - Header.m_LoopStart);

					if (bStarted)
						SetTrigPosition(int(Position));
					else
						SetPosition(int(Position));
				}
				break;
			default:
				break;
		}
	}

	if (m_Flags & FLAG_FREQUENCY)
	{
		m_Flags &= ~FLAG_FREQUENCY;
		if (m_iVoice >= 0)
			m_pSequencer->SetVoiceFrequency(m_iVoice, ComputeGusFrequency());
		FlagMixerChange(F_MOD_MIXERCHANGE_PERIOD);
	}

	if (m_Flags & FLAG_VOLUME)
	{
		m_Flags &= ~FLAG_VOLUME;
		m_GusVolume = XT_GUS_VOLUMES[m_Volume];
		FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
	}

	if (m_Flags & FLAG_PAN)
	{
		m_Flags &= ~FLAG_PAN;
		m_pSequencer->SetVoicePan(m_iVoice, m_Pan >> 4);
		FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
	}
}

// ----------------------------------------------------------------
// Function:	ReadCell
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_XT::ReadCell(const uint8* pCell)
{
	using LSong = FModuleSong_XT;

	m_Flags &= FLAG_KEPT;
	const uint8 Info = pCell[LSong::CELL_INFO];

	// Instruments restart the sample at default volume while notes only change pitch
	if (Info & LSong::INFO_INSTRUMENT)
	{
		m_iSample = pCell[LSong::CELL_INSTRUMENT];
		m_Flags |= FLAG_RESTART;
		// Volume before is kept for INSTRUMENT_RESTART
		m_InstrumentA = uint16((m_iSample >> 3) << 8 | m_Volume);
		m_Volume = m_pSequencer->GetSong()->GetSampleHeader(m_iSample).m_Volume;
		m_LastVolumeEffect = 0;
	}

	if (Info & LSong::INFO_NOTE)
	{
		const uint8 Note = pCell[LSong::CELL_NOTE];
		if (Note == XT_NOTE_OFF)
		{
			m_Pitch = 0;
			m_Flags |= FLAG_FREQUENCY;
		}
		else if (Note & XT_BUFFER_NOTE)
		{
			m_BufferNote = Note & ~XT_BUFFER_NOTE;
		}
		else
		{
			// Pitch before is kept for NOTE_DELAY
			m_NoteA = m_Pitch;
			m_Pitch = uint16(Note << 4);
			m_LastNoteEffect = 0;
			m_Flags |= FLAG_FREQUENCY;
		}
	}

	if (Info & LSong::INFO_VOLUME)
	{
		m_Volume = pCell[LSong::CELL_VOLUME];
		m_LastVolumeEffect = 0;
		m_Flags |= FLAG_VOLUME;
	}

	m_InstrumentEffect = TICK_NONE;
	if (Info & LSong::INFO_INSTRUMENT_EFFECT)
		StartInstrumentEffect(pCell[LSong::CELL_INSTRUMENT_EFFECT] & 0xF, pCell[LSong::CELL_INSTRUMENT_DATA]);

	m_NoteEffect = TICK_NONE;
	if (Info & LSong::INFO_NOTE_EFFECT)
	{
		const uint8 Effect = pCell[LSong::CELL_NOTE_EFFECT];
		const bool bChanged = Effect != m_LastNoteEffect;
		m_LastNoteEffect = Effect;
		StartNoteEffect(Effect & 0xF, pCell[LSong::CELL_NOTE_DATA], bChanged);
	}

	m_VolumeEffect = TICK_NONE;
	if (Info & LSong::INFO_VOLUME_EFFECT)
	{
		const uint8 Effect = pCell[LSong::CELL_VOLUME_EFFECT];
		const bool bChanged = Effect != m_LastVolumeEffect;
		m_LastVolumeEffect = Effect;
		StartVolumeEffect(Effect & 0xF, pCell[LSong::CELL_VOLUME_DATA], bChanged);
	}
}

// ----------------------------------------------------------------
// Function:	StartInstrumentEffect
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_XT::StartInstrumentEffect(const uint8 Effect, const uint8 Data)
{
	switch (Effect)
	{
		case INSTRUMENT_STOP_SAMPLE:
			m_Flags |= FLAG_START_TYPE;
			m_StartType = START_STOP;
			break;
		case INSTRUMENT_STOP_LOOP:
			m_Flags |= FLAG_START_TYPE;
			m_StartType = START_STOP_LOOP;
			break;
		case INSTRUMENT_RESTART:
			if (m_Flags & FLAG_START)
				m_Volume = uint8(m_InstrumentA);
			m_Flags |= FLAG_RESTART;
			break;
		case INSTRUMENT_SAMPLE_DELAY:
			m_InstrumentA = GetCounterStep(Data);
			m_InstrumentB = 0;
			m_InstrumentEffect = TICK_SAMPLE_DELAY;
			m_Flags &= ~FLAG_START;
			break;
		case INSTRUMENT_RETRIGGER:
			m_InstrumentA = GetCounterStep(Data);
			m_InstrumentB = 0;
			m_InstrumentEffect = TICK_RETRIGGER;
			break;
		case INSTRUMENT_INVERT:
			m_Flags |= FLAG_START_TYPE;
			m_StartType = START_INVERT;
			break;
		default:
			if (Effect >= INSTRUMENT_OFFSET && Effect <= INSTRUMENT_OFFSET_LAST)
			{
				m_InstrumentA = uint16(Data << 8);
				m_InstrumentB = uint16(Effect - INSTRUMENT_OFFSET);
				m_Flags |= FLAG_START_TYPE | FLAG_RESTART;
				m_StartType = START_POSITION;
			}
			break;
	}
}

// ----------------------------------------------------------------
// Function:	StartNoteEffect
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_XT::StartNoteEffect(const uint8 Effect, const uint8 Data, const bool bChanged)
{
	switch (Effect)
	{
		case NOTE_FINETUNE:
			m_Pitch = uint16(m_Pitch + sint8(Data));
			m_Flags |= FLAG_FREQUENCY;
			break;
		case NOTE_DELAY:
			// Note of the row plays after the delay
			if (m_Flags & FLAG_FREQUENCY)
			{
				const uint16 Pitch = m_NoteA;
				m_NoteA = GetCounterStep(Data);
				m_NoteB = 0;
				m_NoteC = m_Pitch;
				m_Pitch = Pitch;
				m_NoteEffect = TICK_NOTE_DELAY;
				m_Flags &= ~FLAG_FREQUENCY;
			}
			break;
		case NOTE_ARPEGGIO:
			m_NoteA = Data;
			m_NoteB = m_Pitch;
			m_NoteEffect = TICK_ARPEGGIO;
			break;
		case NOTE_PORTA_UP:
			m_NoteA = GetSlideStep(Data);
			m_NoteB = 0;
			m_NoteC = XT_MAX_PITCH;
			m_NoteEffect = TICK_SLIDE_UP;
			break;
		case NOTE_PORTA_DOWN:
			m_NoteA = GetSlideStep(Data);
			m_NoteB = 0;
			m_NoteC = XT_MIN_PITCH;
			m_NoteEffect = TICK_SLIDE_DOWN;
			break;
		case NOTE_TONE_PORTA:
			m_NoteA = GetSlideStep(Data);
			m_NoteB = 0;
			m_NoteC = uint16(m_BufferNote << 4);
			m_NoteEffect = m_NoteC < m_Pitch ? TICK_SLIDE_DOWN : TICK_SLIDE_UP;
			break;
		case NOTE_SCRATCH:
		{
			// Slides in semitones to the note of the data
			const uint8 Note = uint8(FMin(Data, XT_MAX_SCRATCH_NOTE) + 1);
			const uint8 Current = uint8(m_Pitch >> 4);
			const bool bUp = Note >= Current;
			m_NoteA = uint16(uint16(uint8(bUp ? Note - Current : Current - Note) << 8) >> m_pSequencer->GetShift());
			m_NoteB = 0;
			m_NoteEffect = bUp ? TICK_SCRATCH_UP : TICK_SCRATCH_DOWN;
			break;
		}
		case NOTE_VIBRATO_SINE:
		case NOTE_VIBRATO_TRIANGLE:
		case NOTE_VIBRATO_SQUARE:
		{
			// Center semitone is in the high byte and the depth in the low byte
			const uint8 Depth = uint8(((Data & 0xF) + 1) * 2);
			if (bChanged)
			{
				m_NoteC = uint16(uint8(m_Pitch >> 4) << 8 | Depth);
				m_NoteB = 0;
			}
			else
			{
				m_NoteC = uint16((m_NoteC & 0xFF00) | Depth);
			}
			m_NoteA = GetWaveStep(Data);
			m_NoteEffect = Effect == NOTE_VIBRATO_SINE ? TICK_VIBRATO_SINE : Effect == NOTE_VIBRATO_TRIANGLE ? TICK_VIBRATO_TRIANGLE : TICK_VIBRATO_SQUARE;
			break;
		}
		case NOTE_TREMOLO:
			// Ticks of the off phase are in the high byte and of the on phase in the low byte
			m_NoteB = uint16(GetTremoloTicks(Data >> 4) << 8 | GetTremoloTicks(Data & 0xF));
			if (bChanged)
			{
				m_NoteA = m_Pitch;
				m_NoteC = 0;
			}
			m_NoteEffect = TICK_NOTE_TREMOLO;
			break;
		case NOTE_CUT:
			m_NoteA = GetCounterStep(Data);
			m_NoteB = 0;
			m_NoteEffect = TICK_NOTE_CUT;
			break;
		default:
			break;
	}
}

// ----------------------------------------------------------------
// Function:	StartVolumeEffect
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_XT::StartVolumeEffect(const uint8 Effect, const uint8 Data, const bool bChanged)
{
	switch (Effect)
	{
		case VOLUME_SLIDE_UP:
		case VOLUME_SLIDE_DOWN:
		case VOLUME_BALANCE_LEFT:
		case VOLUME_BALANCE_RIGHT:
			m_VolumeA = GetSlideStep(Data);
			m_VolumeB = 0;
			m_VolumeEffect = Effect == VOLUME_SLIDE_UP ? TICK_VOLUME_UP : Effect == VOLUME_SLIDE_DOWN ? TICK_VOLUME_DOWN : Effect == VOLUME_BALANCE_LEFT ? TICK_BALANCE_LEFT : TICK_BALANCE_RIGHT;
			break;
		case VOLUME_TREMOLO:
			// Ticks of the muted phase are in the high byte and of the volume phase in the low byte
			m_VolumeB = uint16(GetTremoloTicks(Data >> 4) << 8 | GetTremoloTicks(Data & 0xF));
			if (bChanged)
			{
				m_VolumeA = m_Volume;
				m_VolumeC = 0;
			}
			m_VolumeEffect = TICK_VOLUME_TREMOLO;
			break;
		case VOLUME_VIBRATO_SINE:
		case VOLUME_VIBRATO_TRIANGLE:
		case VOLUME_VIBRATO_SQUARE:
		{
			// Vibrato starts with base volume in the high byte and depth in the low byte
			const int Factor = (Data & 0xF) + 1;
			const uint8 Volume = bChanged ? m_Volume : uint8((m_VolumeC >> 8) + (m_VolumeC & 0xFF));
			const uint8 Depth = uint8(Volume * Factor >> 5);
			m_VolumeC = uint16(uint8(Volume - Depth) << 8 | Depth);
			if (bChanged)
				m_VolumeB = XT_VOLUME_VIBRATO_PHASE;
			m_VolumeA = uint16(GetWaveStep(Data) << 1);
			m_VolumeEffect = Effect == VOLUME_VIBRATO_SINE ? TICK_VOLUME_SINE : Effect == VOLUME_VIBRATO_TRIANGLE ? TICK_VOLUME_TRIANGLE : TICK_VOLUME_SQUARE;
			break;
		}
		case VOLUME_BALANCE:
			m_Pan = Data;
			m_Flags |= FLAG_PAN;
			break;
		case VOLUME_BALANCE_VIBRATO:
		{
			// Center pan is in the high byte and the depth in the low byte
			const uint8 Depth = uint8(((Data & 0xF) + 1) << 3);
			if (bChanged)
			{
				m_VolumeC = uint16(m_Pan << 8 | Depth);
				m_VolumeB = 0;
			}
			else
			{
				m_VolumeC = uint16((m_VolumeC & 0xFF00) | Depth);
			}
			m_VolumeA = GetWaveStep(Data);
			m_VolumeEffect = TICK_BALANCE_VIBRATO;
			break;
		}
		default:
			break;
	}
}

// ----------------------------------------------------------------
// Function:	RunInstrumentEffect
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_XT::RunInstrumentEffect()
{
	const uint16 Sum = uint16(m_InstrumentB + m_InstrumentA);

	switch (m_InstrumentEffect)
	{
		case TICK_SAMPLE_DELAY:
			if (Sum >> 8)
			{
				m_Flags |= FLAG_RESTART;
				m_InstrumentA = 0;
				m_InstrumentB = 0;
			}
			else
			{
				m_InstrumentB = Sum;
			}
			break;
		case TICK_RETRIGGER:
			if (Sum >> 8)
				m_Flags |= FLAG_RESTART;
			m_InstrumentB = Sum & 0xFF;
			break;
		default:
			break;
	}
}

// ----------------------------------------------------------------
// Function:	RunNoteEffect
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_XT::RunNoteEffect(const int TicksLeft)
{
	const uint16 Sum = uint16(m_NoteB + m_NoteA);
	const uint8 Step = uint8(Sum >> 8);

	switch (m_NoteEffect)
	{
		case TICK_NOTE_DELAY:
			if (Step != 0)
			{
				m_Pitch = m_NoteC;
				m_Flags |= FLAG_FREQUENCY;
				m_NoteA = 0;
				m_NoteB = 0;
			}
			else
			{
				m_NoteB = Sum;
			}
			break;
		case TICK_ARPEGGIO:
		{
			m_Flags |= FLAG_FREQUENCY;
			const int Phase = uint8(TicksLeft - 1) % 3;
			if (Phase == 1)
				m_Pitch = uint16((m_NoteA & 0xF0) + m_NoteB);
			else if (Phase == 2)
				m_Pitch = uint16(((m_NoteA & 0xF) << 4) + m_NoteB);
			else
				m_Pitch = m_NoteB;
			break;
		}
		case TICK_SLIDE_UP:
			m_Flags |= FLAG_FREQUENCY;
			m_Pitch = uint16(m_Pitch + Step);
			if (m_Pitch < m_NoteC)
			{
				m_NoteB = Sum & 0xFF;
			}
			else
			{
				m_Pitch = m_NoteC;
				m_NoteA = 0;
			}
			break;
		case TICK_SLIDE_DOWN:
			m_Flags |= FLAG_FREQUENCY;
			if (m_Pitch < Step)
			{
				// Below 0 the pitch becomes the step
				m_Pitch = Step;
				m_NoteA = 0;
				m_NoteB = 0;
			}
			else if (m_Pitch - Step <= m_NoteC)
			{
				m_Pitch = m_NoteC;
				m_NoteA = 0;
				m_NoteB = 0;
			}
			else
			{
				m_Pitch = uint16(m_Pitch - Step);
				m_NoteB = Sum & 0xFF;
			}
			break;
		case TICK_SCRATCH_UP:
		case TICK_SCRATCH_DOWN:
			m_Flags |= FLAG_FREQUENCY;
			m_NoteB = Sum & 0xFF;
			m_Pitch = uint16((m_NoteEffect == TICK_SCRATCH_UP ? m_Pitch + (Step << 4) : m_Pitch - (Step << 4)) & 0xFFF0);
			break;
		case TICK_VIBRATO_SINE:
			m_Flags |= FLAG_FREQUENCY;
			m_NoteB = Sum;
			SetVibratoPitch(XT_SINE[Step & 0x7F] * (m_NoteC & 0xFF) >> 8, (Step & 0x80) != 0);
			break;
		case TICK_VIBRATO_TRIANGLE:
			m_Flags |= FLAG_FREQUENCY;
			m_NoteB = Sum;
			SetVibratoPitch(uint8(Step << 1) * (m_NoteC & 0xFF) >> 8, (Step & 0x80) != 0);
			break;
		case TICK_VIBRATO_SQUARE:
			m_Flags |= FLAG_FREQUENCY;
			m_NoteB = Sum;
			SetVibratoPitch(m_NoteC & 0xFF, (Step & 0x80) != 0);
			break;
		case TICK_NOTE_TREMOLO:
		{
			// Phase starts off and the count runs to the ticks of the phase
			m_Flags |= FLAG_FREQUENCY;
			uint8 Phase = uint8(m_NoteC);
			uint8 Count = uint8((m_NoteC >> 8) + 1);
			const bool bOn = (Phase & 1) != 0;
			if (Count >= (bOn ? uint8(m_NoteB) : uint8(m_NoteB >> 8)))
			{
				Count = 0;
				Phase++;
			}
			m_NoteC = uint16(Count << 8 | Phase);
			m_Pitch = bOn ? m_NoteA : 0;
			break;
		}
		case TICK_NOTE_CUT:
			if (Step != 0)
			{
				m_Pitch = 0;
				m_Flags |= FLAG_FREQUENCY;
				m_NoteA = 0;
				m_NoteB = 0;
			}
			else
			{
				m_NoteB = Sum;
			}
			break;
		default:
			break;
	}
}

// ----------------------------------------------------------------
// Function:	RunVolumeEffect
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_XT::RunVolumeEffect()
{
	const uint16 Sum = uint16(m_VolumeB + m_VolumeA);
	const uint8 Step = uint8(Sum >> 8);

	switch (m_VolumeEffect)
	{
		case TICK_VOLUME_UP:
			m_Flags |= FLAG_VOLUME;
			if (m_Volume + Step > 0xFF)
			{
				m_VolumeA = 0xFFFF;
				m_Volume = 0xFF;
			}
			else
			{
				m_Volume = uint8(m_Volume + Step);
				m_VolumeB = Sum & 0xFF;
			}
			break;
		case TICK_VOLUME_DOWN:
			m_Flags |= FLAG_VOLUME;
			if (m_Volume < Step)
			{
				// Below 0 the volume stops at 1
				m_VolumeA = 0;
				m_Volume = 1;
			}
			else
			{
				m_Volume = uint8(m_Volume - Step);
				m_VolumeB = Sum & 0xFF;
			}
			break;
		case TICK_VOLUME_TREMOLO:
		{
			// Phase starts muted at volume 1 and the count runs to the ticks of the phase
			m_Flags |= FLAG_VOLUME;
			uint8 Phase = uint8(m_VolumeC);
			uint8 Count = uint8((m_VolumeC >> 8) + 1);
			const bool bOn = (Phase & 1) != 0;
			if (Count >= (bOn ? uint8(m_VolumeB) : uint8(m_VolumeB >> 8)))
			{
				Count = 0;
				Phase++;
			}
			m_VolumeC = uint16(Count << 8 | Phase);
			m_Volume = bOn ? uint8(m_VolumeA) : 1;
			break;
		}
		case TICK_VOLUME_SINE:
			m_Flags |= FLAG_VOLUME;
			m_VolumeB = Sum;
			SetVibratoVolume(uint8(XT_SINE[Step & 0x7F] * (m_VolumeC & 0xFF) >> 8), (Step & 0x80) != 0);
			break;
		case TICK_VOLUME_TRIANGLE:
			m_Flags |= FLAG_VOLUME;
			m_VolumeB = Sum;
			SetVibratoVolume(uint8(uint8(Step << 1) * (m_VolumeC & 0xFF) >> 8), (Step & 0x80) != 0);
			break;
		case TICK_VOLUME_SQUARE:
			m_Flags |= FLAG_VOLUME;
			m_VolumeB = Sum;
			SetVibratoVolume(uint8(m_VolumeC), (Step & 0x80) != 0);
			break;
		case TICK_BALANCE_LEFT:
			m_Flags |= FLAG_PAN;
			if (m_Pan < Step)
			{
				m_VolumeA = 0;
				m_Pan = 0;
			}
			else
			{
				m_Pan = uint8(m_Pan - Step);
				m_VolumeB = Sum & 0xFF;
			}
			break;
		case TICK_BALANCE_RIGHT:
			m_Flags |= FLAG_PAN;
			if (m_Pan + Step > 0xFF)
			{
				m_VolumeA = 0xFFFF;
				m_Pan = 0xFF;
			}
			else
			{
				m_Pan = uint8(m_Pan + Step);
				m_VolumeB = Sum & 0xFF;
			}
			break;
		case TICK_BALANCE_VIBRATO:
		{
			m_Flags |= FLAG_PAN;
			m_VolumeB = Sum;
			const int Center = m_VolumeC >> 8;
			const int Delta = XT_SINE[Step & 0x7F] * (m_VolumeC & 0xFF) >> 8;
			m_Pan = uint8(Step & 0x80 ? FMax(Center - Delta, 0) : FMin(Center + Delta, 0xFF));
			break;
		}
		default:
			break;
	}
}

// ----------------------------------------------------------------
// Function:	SetVibratoPitch
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_XT::SetVibratoPitch(const int Delta, const bool bNegative)
{
	const int Center = (m_NoteC >> 8) << 4;

	if (!bNegative)
		m_Pitch = uint16(Center + Delta);
	else if (Center >= Delta)
		m_Pitch = uint16(Center - Delta);
}

// ----------------------------------------------------------------
// Function:	SetVibratoVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_XT::SetVibratoVolume(const uint8 Delta, const bool bNegative)
{
	const uint8 Base = uint8(m_VolumeC >> 8);

	if (!bNegative)
		m_Volume = uint8(Base + Delta);
	else if (Base >= Delta)
		m_Volume = uint8(Base - Delta);
}

// ----------------------------------------------------------------
// Function:	ComputeGusFrequency
// Description:	N/A
// ----------------------------------------------------------------
uint16 FModuleChannel_XT::ComputeGusFrequency() const
{
	const FModuleSong_XT* pSong = m_pSequencer->GetSong();
	const uint32 Base = ((uint32(pSong->GetSampleHeader(m_iSample).m_C3Frequency) << 10) / pSong->GetGusRate()) & 0xFFFF;

	// Driver stores the result in 16 bits
	return uint16(Base * pSong->GetPitchFactor(m_Pitch) >> 10);
}

// ----------------------------------------------------------------
// Function:	StopGusVoice
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_XT::StopGusVoice()
{
	if (m_iVoice >= 0)
	{
		m_pSequencer->FreeVoice(m_iVoice);
		m_iVoice = -1;
	}

	StopVoice();
}

// ----------------------------------------------------------------
// Function:	GetSlideStep
// Description:	N/A
// ----------------------------------------------------------------
uint16 FModuleChannel_XT::GetSlideStep(const uint8 Data) const
{
	return uint16((Data << 8) >> m_pSequencer->GetShift());
}

// ----------------------------------------------------------------
// Function:	GetCounterStep
// Description:	N/A
// ----------------------------------------------------------------
uint16 FModuleChannel_XT::GetCounterStep(const uint8 Data) const
{
	return uint16(((255 / ((Data >> 4) + 1) + 1) << 4) >> m_pSequencer->GetShift());
}

// ----------------------------------------------------------------
// Function:	GetWaveStep
// Description:	N/A
// ----------------------------------------------------------------
uint16 FModuleChannel_XT::GetWaveStep(const uint8 Data) const
{
	const int Period = 255 / ((Data >> 4) + 1);

	return uint16((Period << 8 | Period) >> m_pSequencer->GetShift());
}

// ----------------------------------------------------------------
// Function:	GetTremoloTicks
// Description:	N/A
// ----------------------------------------------------------------
uint8 FModuleChannel_XT::GetTremoloTicks(const uint8 Nibble) const
{
	return uint8(((Nibble + 1) << m_pSequencer->GetShift()) >> 4);
}
