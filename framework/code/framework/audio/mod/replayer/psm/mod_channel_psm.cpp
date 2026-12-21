// ----------------------------------------------------------------
// File: mod_channel_psm.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include "mod_channel_psm.h"

// Semitones 12 - 15 read the finetune rates after the 8448 Hz period table
constexpr uint16 PSM_PERIOD_TABLE[12 + 16] =
{
	1712, 1616, 1524, 1440, 1356, 1280, 1208, 1140, 1076, 1016, 960, 906,
	8448, 8509, 8571, 8633, 8696, 8759, 8822, 8886, 7974, 8032, 8090, 8148, 8208, 8267, 8327, 8387
};

// C4 rate of each finetune
constexpr const uint16* PSM_FINETUNE_TABLE = PSM_PERIOD_TABLE + 12;

// Effects without parameter bytes reuse the previous parameter
constexpr uint8 PSM_EFFECT_PARAM_COUNT[FModuleChannel_PSM::EFFECT_COUNT] =
{
	0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1,
	1, 1, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 1,
	1, 0, 0, 0, 0, 0, 0, 0, 0, 3, 1, 1, 1, 0, 0, 0,
	0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 0,
	0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0
};

// ----------------------------------------------------------------
// Function:	FModuleChannel_PSM
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel_PSM::FModuleChannel_PSM(FModuleSequencer_PSM* pSequencer)
{
	m_pSequencer = pSequencer;
}

// ----------------------------------------------------------------
// Function:	ProcessRow
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::ProcessRow(FModuleState* pState, const FModuleNote& Note)
{
	m_Tick = pState->GetTick();

	// MLPR clears notes and effects only on song channels
	if (IsActive())
	{
		m_Note = NOTE_NONE;
		m_Effect = 0;
	}

	if (!Note.HasMask(FModuleNote::MASK_PRESENT))
		return;

	m_SendVolume = FModuleSequencer_PSM::NO_VOLUME;
	m_SendPeriod = 0;

	if (m_iVoice == FModuleSequencer_PSM::NO_VOICE)
		m_iVoice = uint8(m_pSequencer->AllocateVoice(FModuleSequencer_PSM::NO_VOICE));

	ReadEvent(Note);
	SendVoice();
}

// ----------------------------------------------------------------
// Function:	ProcessEffects
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::ProcessEffects(FModuleState* pState)
{
	m_Tick = pState->GetTick();

	if (!IsActive())
		return;

	m_SendVolume = FModuleSequencer_PSM::NO_VOLUME;
	m_SendPeriod = 0;

	ProcessTickEffect();
	SendVoice();
}

// ----------------------------------------------------------------
// Function:	ComputeFinalVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const
{
	rVolumeL = m_MixLevelL * 64;
	rVolumeR = m_MixLevelR * 64;
}

// ----------------------------------------------------------------
// Function:	UpdateFromVoice
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::UpdateFromVoice()
{
	const FModuleSequencer_PSM::LVoice* pVoice = m_iVoice < FModuleSequencer_PSM::MAX_VOICES ? &m_pSequencer->GetVoice(m_iVoice) : nullptr;

	if (pVoice == nullptr || !(pVoice->m_Flags & FModuleSequencer_PSM::VOICE_FLAG_PLAYING))
	{
		StopVoice();
		m_iMixVoice = FModuleSequencer_PSM::NO_VOICE;
		return;
	}

	// Restart the virtual channel each time the voice starts
	if (m_iVoice != m_iMixVoice || pVoice->m_nStarts != m_nMixStarts)
	{
		m_iMixVoice = m_iVoice;
		m_nMixStarts = pVoice->m_nStarts;

		// Skip samples without data
		if (IsValidInstrumentSample(pVoice->m_iSample, 0))
			SetActiveInstrumentSample(pVoice->m_iSample, 0);
		else
			ClearActiveInstrumentSample();

		SetTrigPosition(int(pVoice->m_Position));
		RetrigVoice();
		FlagMixerChange(F_MOD_MIXERCHANGE_PERIOD | F_MOD_MIXERCHANGE_VOLUME);
	}

	int LevelL;
	int LevelR;
	FModuleSequencer_PSM::GetVoiceLevels(*pVoice, LevelL, LevelR);

	if (LevelL != m_MixLevelL || LevelR != m_MixLevelR)
	{
		m_MixLevelL = uint8(LevelL);
		m_MixLevelR = uint8(LevelR);
		FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
	}

	if (pVoice->m_Rate != m_MixRate)
	{
		m_MixRate = pVoice->m_Rate;
		FlagMixerChange(F_MOD_MIXERCHANGE_PERIOD);
	}
}

// ----------------------------------------------------------------
// Function:	GetEffectParamCount
// Description:	Returns the parameter count or -1 on error
// ----------------------------------------------------------------
int FModuleChannel_PSM::GetEffectParamCount(int Effect)
{
	return Effect >= 0 && Effect < EFFECT_COUNT ? PSM_EFFECT_PARAM_COUNT[Effect] : -1;
}

// ----------------------------------------------------------------
// Function:	GetPeriod
// Description:	N/A
// ----------------------------------------------------------------
uint16 FModuleChannel_PSM::GetPeriod(uint8 Note) const
{
	// MASI faults at a zero C4 rate
	if (m_C4Frequency == 0)
		return 0;

	const int32 Period = int32((uint32(PSM_PERIOD_TABLE[Note & 0xF]) * PERIOD_SCALE) >> (Note >> 4));
	return uint16(Period / int32(m_C4Frequency));
}

// ----------------------------------------------------------------
// Function:	ReadEvent
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::ReadEvent(const FModuleNote& Note)
{
	m_bInstrumentLoaded = false;

	if (Note.HasMask(FModuleNote::MASK_NOTE))
	{
		const int NoteNumber = Note.m_NoteNumber;
		m_Note = NoteNumber == F_MOD_NOTE_CUT ? NOTE_OFF : uint8((NoteNumber / 12) << 4 | NoteNumber % 12);
		m_LastNote = m_Note;
	}

	if (Note.HasMask(FModuleNote::MASK_INSTRUMENT))
	{
		m_Instrument = uint8(Note.m_iInstrument);
		LoadInstrument(false);
	}

	if (Note.HasMask(FModuleNote::MASK_VOLUME_COLUMN))
	{
		m_Volume = FMin(Note.m_VolumeColumn, MAX_VOLUME);
		m_SendVolume = m_Volume;
	}

	if (Note.HasMask(FModuleNote::MASK_EFFECT))
	{
		m_Effect = Note.m_Effect;

		// Loader keeps the middle byte of the offset, the first param byte is the low byte
		if (m_Effect == EFFECT_SAMPLE_OFFSET)
		{
			m_Param = 0;
			m_SavedPosition = uint32(Note.m_EffectParam) << 8;
		}
		else if (GetEffectParamCount(m_Effect) > 0)
			m_Param = Note.m_EffectParam;
	}

	// Note off silences the channel without stopping the voice
	if (m_Note == NOTE_OFF)
	{
		m_Note = NOTE_NONE;
		m_LastNote = NOTE_NONE;
		m_Volume = 0;
		ProcessTickZeroEffect();
		return;
	}

	if (m_Note == NOTE_NONE)
	{
		ProcessTickZeroEffect();
		return;
	}

	if (m_Effect == EFFECT_FINETUNE)
		m_C4Frequency = PSM_FINETUNE_TABLE[m_Param & 0xF];

	if (m_Effect == EFFECT_TONE_PORTA || m_Effect == EFFECT_TONE_PORTA_VOLUME_UP || m_Effect == EFFECT_TONE_PORTA_VOLUME_DOWN)
	{
		m_PortaTarget = GetPeriod(m_Note);
		ProcessTickZeroEffect();
		return;
	}

	if (!m_bInstrumentLoaded)
		LoadInstrument(true);

	if (m_Effect == EFFECT_SAMPLE_OFFSET || m_Effect == EFFECT_SAMPLE_OFFSET_REPEAT)
		m_Position = m_SavedPosition;

	m_Period = GetPeriod(m_Note);
	m_SendPeriod = m_Period;

	// Note delay restarts the voice later with the sample it plays
	if (m_Effect == EFFECT_NOTE_DELAY)
	{
		DoNoteDelay();
		return;
	}

	// Reversed waveform bit tests always reset the positions
	m_VibratoPosition = (m_Waveforms & 0x04) == 0;
	m_TremoloPosition = (m_Waveforms & 0x40) == 0;

	m_pSequencer->FreeVoice(m_iVoice);
	m_iVoice = uint8(m_pSequencer->StartVoice(m_iHeaderSample, m_Position, m_iVoice, m_HeaderType2, m_pSequencer->GetChannelSetup(GetChannel()).m_Panning));

	ProcessTickZeroEffect();
}

// ----------------------------------------------------------------
// Function:	LoadInstrument
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::LoadInstrument(bool bKeepVolume)
{
	const FModuleSequencer_PSM::LChannelSetup& Setup = m_pSequencer->GetChannelSetup(GetChannel());

	m_bInstrumentLoaded = true;
	m_iHeaderSample = uint8(m_pSequencer->GetMappedSample(m_Instrument));

	const FModuleSong_PSM::LSampleHeader& Sample = m_pSequencer->GetSong()->GetSampleHeader(m_iHeaderSample);
	m_C4Frequency = Sample.m_C4Frequency;

	// Sample volume is not clamped
	if (!bKeepVolume)
	{
		m_VolumeSlide = 0;
		m_Volume = Sample.m_Volume;
	}

	m_SendVolume = m_Volume;
	m_Position = 0;
	m_HeaderType2 = Sample.m_Type2;

	if (Setup.m_Flags & FModuleSequencer_PSM::CHANNEL_FLAG_SURROUND)
		m_HeaderType2 |= 1;
	if (Setup.m_Flags & FModuleSequencer_PSM::CHANNEL_FLAG_CENTRE)
		m_HeaderType2 |= 2;
}

// ----------------------------------------------------------------
// Function:	SendVoice
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::SendVoice()
{
	const FModuleSequencer_PSM::LChannelSetup& Setup = m_pSequencer->GetChannelSetup(GetChannel());

	if (m_SendPeriod != 0)
		m_pSequencer->SetVoiceRate(m_iVoice, PERIOD_CLOCK / m_SendPeriod);

	uint8 Volume = FModuleSequencer_PSM::NO_VOLUME;

	if (m_SendVolume != FModuleSequencer_PSM::NO_VOLUME && !(Setup.m_Flags & FModuleSequencer_PSM::CHANNEL_FLAG_NO_VOLUME))
	{
		// Channel volume scales the volume doubled in a byte, rounded up
		const uint8 Doubled = uint8(m_SendVolume << 1);
		uint8 Scaled = uint8(Doubled * Setup.m_Volume >> 8);
		if (Scaled != 0)
			Scaled++;

		Volume = Scaled >> 1;
	}

	m_pSequencer->SetVoiceVolume(m_iVoice, Volume);
}

// ----------------------------------------------------------------
// Function:	ProcessTickZeroEffect
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::ProcessTickZeroEffect()
{
	switch (m_Effect)
	{
		case EFFECT_FINE_PORTA_UP:
			DoPortaUp(m_Param);
			break;
		case EFFECT_FINE_PORTA_DOWN:
			DoPortaDown(m_Param);
			break;
		case EFFECT_FINE_VOLUME_UP:
			DoVolumeUp();
			break;
		case EFFECT_FINE_VOLUME_DOWN:
			DoVolumeDown();
			break;
		case EFFECT_VIBRATO_WAVEFORM:
			m_Waveforms = uint8((m_Waveforms & 0xF0) | m_Param);
			break;
		case EFFECT_FINETUNE:
			m_C4Frequency = PSM_FINETUNE_TABLE[m_Param & 0xF];
			break;
		case EFFECT_TREMOLO_WAVEFORM:
			m_Waveforms = uint8((m_Waveforms & 0x0F) | m_Param << 4);
			break;
		case EFFECT_SAMPLE_OFFSET:
		case EFFECT_SAMPLE_OFFSET_REPEAT:
			m_Position = m_SavedPosition;
			break;
		case EFFECT_PATTERN_BREAK:
			m_pSequencer->DoPatternBreak();
			break;
		case EFFECT_SET_SPEED:
			m_pSequencer->DoSetSpeed(m_Param);
			break;
		case EFFECT_SET_TEMPO:
			m_pSequencer->DoSetTempo(m_Param);
			break;
		case EFFECT_PATTERN_LOOP:
			m_pSequencer->DoPatternLoop(m_Param);
			break;
		case EFFECT_SET_PANNING:
			m_pSequencer->GetChannelSetup(GetChannel()).m_Panning = m_Param;
			break;
		case EFFECT_PATTERN_DELAY:
			m_pSequencer->DoPatternDelay(m_Param);
			break;
		case EFFECT_RETRIG:
			DoRetrig();
			break;
		case EFFECT_NOTE_CUT:
			DoNoteCut();
			break;
		case EFFECT_NOTE_DELAY:
			DoNoteDelay();
			break;
		default:
			// Send the period for effects idle on tick 0
			m_SendPeriod = m_Period;
			break;
	}
}

// ----------------------------------------------------------------
// Function:	ProcessTickEffect
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::ProcessTickEffect()
{
	switch (m_Effect)
	{
		case EFFECT_ARPEGGIO:
			DoArpeggio();
			break;
		case EFFECT_PORTA_UP:
			DoPortaUp(m_Param);
			break;
		case EFFECT_PORTA_DOWN:
			DoPortaDown(m_Param);
			break;
		case EFFECT_TONE_PORTA:
			DoTonePorta(m_Param);
			break;
		case EFFECT_VIBRATO:
			FModuleSong_PSM::MergeNibbles(m_Vibrato, m_Param);
			DoVibrato();
			break;
		case EFFECT_TONE_PORTA_VOLUME_UP:
			DoTonePorta(0);
			DoVolumeUp();
			break;
		case EFFECT_TONE_PORTA_VOLUME_DOWN:
			DoTonePorta(0);
			DoVolumeDown();
			break;
		case EFFECT_VIBRATO_VOLUME_UP:
			DoVibrato();
			DoVolumeUp();
			break;
		case EFFECT_VIBRATO_VOLUME_DOWN:
			DoVibrato();
			DoVolumeDown();
			break;
		case EFFECT_RETRIG:
			DoRetrig();
			break;
		case EFFECT_NOTE_CUT:
			DoNoteCut();
			break;
		case EFFECT_NOTE_DELAY:
			DoNoteDelay();
			break;
		case EFFECT_TREMOLO:
			DoTremolo();
			break;
		case EFFECT_VOLUME_UP:
		case EFFECT_VOLUME_UP_CONTINUE:
			DoVolumeUp();
			break;
		case EFFECT_VOLUME_DOWN:
			DoVolumeDown();
			break;
		default:
			break;
	}
}

// ----------------------------------------------------------------
// Function:	SlideVolumeUp
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::SlideVolumeUp(uint8 Slide)
{
	m_VolumeSlide = Slide | 0x80;
	m_Volume = uint8(m_Volume + Slide); // Wrap volume before clamping
	if (m_Volume >= MAX_VOLUME)
		m_Volume = MAX_VOLUME;

	m_SendVolume = m_Volume;
}

// ----------------------------------------------------------------
// Function:	SlideVolumeDown
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::SlideVolumeDown(uint8 Slide)
{
	m_VolumeSlide = Slide;
	m_Volume = uint8(m_Volume - Slide);
	if (m_Volume & 0x80)
		m_Volume = 0;

	m_SendVolume = m_Volume;
}

// ----------------------------------------------------------------
// Function:	DoVolumeUp
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::DoVolumeUp()
{
	if (m_Param != 0)
		SlideVolumeUp(m_Param);
	else if (m_VolumeSlide & 0x80)
		SlideVolumeUp(m_VolumeSlide & 0x7F);
	else
		SlideVolumeDown(m_VolumeSlide & 0x7F);
}

// ----------------------------------------------------------------
// Function:	DoVolumeDown
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::DoVolumeDown()
{
	if (m_Param != 0)
		SlideVolumeDown(m_Param);
	else if (m_VolumeSlide & 0x80)
		SlideVolumeUp(m_VolumeSlide & 0x7F);
	else
		SlideVolumeDown(m_VolumeSlide & 0x7F);
}

// ----------------------------------------------------------------
// Function:	DoPortaUp
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::DoPortaUp(int Speed)
{
	// Unsigned wraparound bypasses the lower limit
	m_Period = uint16(m_Period - Speed);
	if (m_Period < PERIOD_LIMIT_MIN)
		m_Period = PERIOD_LIMIT_MIN;

	m_SendPeriod = m_Period;
}

// ----------------------------------------------------------------
// Function:	DoPortaDown
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::DoPortaDown(int Speed)
{
	m_Period = uint16(m_Period + Speed);
	if (m_Period >= PERIOD_LIMIT_MAX)
		m_Period = PERIOD_LIMIT_MAX;

	m_SendPeriod = m_Period;
}

// ----------------------------------------------------------------
// Function:	DoTonePorta
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::DoTonePorta(int Speed)
{
	if (Speed != 0)
		m_PortaSpeed = uint8(Speed);

	// Compare periods as signed 16-bit values
	const int16 Target = int16(m_PortaTarget);
	int16 Period = int16(m_Period);

	if (Period != Target)
	{
		if (Period > Target)
		{
			Period = int16(Period - m_PortaSpeed);
			if (Period < Target)
				Period = Target;
		}
		else
		{
			Period = int16(Period + m_PortaSpeed);
			if (Period > Target)
				Period = Target;
		}

		m_Period = uint16(Period);
		m_SendPeriod = m_Period;
	}
}

// ----------------------------------------------------------------
// Function:	DoVibrato
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::DoVibrato()
{
	const uint8 Value = FModuleSong_PSM::GetWaveform(m_Waveforms & 3, m_VibratoPosition, m_VibratoPosition);
	const int Delta = uint8((m_Vibrato & 0xF) << 2) * Value >> 7;

	m_SendPeriod = uint16(sint8(m_VibratoPosition) >= 0 ? m_Period + Delta : m_Period - Delta);
	m_VibratoPosition = uint8(m_VibratoPosition + ((m_Vibrato >> 2) & 0x3C));
}

// ----------------------------------------------------------------
// Function:	DoTremolo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::DoTremolo()
{
	if (m_Param != 0)
		FModuleSong_PSM::MergeNibbles(m_Tremolo, m_Param);

	const uint8 Value = FModuleSong_PSM::GetWaveform((m_Waveforms >> 4) & 3, m_TremoloPosition, 0);
	const int Delta = (m_Tremolo & 0xF) * Value >> 6;

	int Volume = sint8(m_TremoloPosition) >= 0 ? m_Volume + Delta : m_Volume - Delta;
	if (Volume < 0 || Volume > 0xFF)
		Volume = 0;

	m_SendVolume = uint8(Volume);
	m_TremoloPosition = uint8(m_TremoloPosition + ((m_Tremolo >> 2) & 0x3C));
}

// ----------------------------------------------------------------
// Function:	DoRetrig
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::DoRetrig()
{
	if (m_Param == 0)
		return;

	// Skip retrigger on tick 0 with a note
	if (m_Tick == 0 && m_Note != NOTE_NONE)
		return;

	if (m_Tick % m_Param == 0)
		m_pSequencer->RestartVoice(m_iVoice, 0);
}

// ----------------------------------------------------------------
// Function:	DoNoteCut
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::DoNoteCut()
{
	if (m_Tick == m_Param)
	{
		m_Volume = 0;
		m_SendVolume = 0;
	}
}

// ----------------------------------------------------------------
// Function:	DoNoteDelay
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::DoNoteDelay()
{
	uint8 Volume = FModuleSequencer_PSM::NO_VOLUME;

	// Send volume only when the voice restarts
	if (m_Tick == m_Param && m_Note != NOTE_NONE)
	{
		m_pSequencer->RestartVoice(m_iVoice, 0);
		Volume = m_Volume;
	}

	m_SendVolume = Volume;
}

// ----------------------------------------------------------------
// Function:	DoArpeggio
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM::DoArpeggio()
{
	uint8 Raise = 0;
	if (m_Tick % 3 == 1)
		Raise = m_Param >> 4;
	else if (m_Tick % 3 == 2)
		Raise = m_Param & 0xF;

	uint8 Semitone = uint8((m_LastNote & 0xF) + Raise);
	uint8 Octave = 0;

	while (Semitone >= 12)
	{
		Octave += 0x10;
		Semitone -= 12;
	}

	// MLPR uses bitwise OR to apply the octave carry
	m_SendPeriod = GetPeriod(uint8(((m_LastNote & 0xF0) + Semitone) | Octave));
}
