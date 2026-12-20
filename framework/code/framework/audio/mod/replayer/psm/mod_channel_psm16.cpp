// ----------------------------------------------------------------
// File: mod_channel_psm16.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/audio/mod/replayer/mod_util.h>
#include "mod_channel_psm16.h"

// ----------------------------------------------------------------
// Function:	FModuleChannel_PSM16
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel_PSM16::FModuleChannel_PSM16(FModuleSequencer_PSM16* pSequencer)
{
	m_pSequencer = pSequencer;
}

// ----------------------------------------------------------------
// Function:	ProcessRow
// Description:	LPR clears the note, instrument and effect of every channel before it reads the events of the row
// ----------------------------------------------------------------
void FModuleChannel_PSM16::ProcessRow(FModuleState* pState, const FModuleNote& Note)
{
	m_Tick = pState->GetTick();

	m_Note = 0;
	m_Instrument = 0;
	m_Effect = 0;

	if (!Note.HasMask(FModuleNote::MASK_PRESENT))
		return;

	if (Note.HasMask(FModuleNote::MASK_NOTE))
		m_Note = uint8(Note.m_NoteNumber + 1);

	if (Note.HasMask(FModuleNote::MASK_INSTRUMENT))
	{
		m_Instrument = uint8(Note.m_iInstrument);
		LoadInstrument();
	}

	if (Note.HasMask(FModuleNote::MASK_VOLUME_COLUMN))
	{
		m_Volume = FMin(Note.m_VolumeColumn, MAX_VOLUME);
		SendVolume(m_Volume);
	}

	if (Note.HasMask(FModuleNote::MASK_EFFECT))
	{
		m_Effect = Note.m_Effect;
		m_Param = Note.m_EffectParam;

		// Loader keeps the middle byte of the offset, the param is the low byte
		if (m_Effect == EFFECT_SAMPLE_OFFSET)
		{
			m_Param = 0;
			m_Offset = uint32(Note.m_EffectParam) << 8;
		}
	}

	if (m_Note == 0)
	{
		ProcessTickZeroEffect();
		return;
	}

	if (m_Effect == EFFECT_FINETUNE)
	{
		// Finetune is ORed into the old one
		m_Finetune = uint8((m_Finetune & 0x0F) | m_Param);
	}
	else if (m_Effect == EFFECT_TONE_PORTA || m_Effect == EFFECT_TONE_PORTA_VOLUME_UP || m_Effect == EFFECT_TONE_PORTA_VOLUME_DOWN)
	{
		SetTonePortaTarget();
		ProcessTickZeroEffect();
		return;
	}
	else if (m_Effect == EFFECT_SAMPLE_OFFSET)
	{
		DoSampleOffset();
	}

	m_LastNote = m_Note;
	m_Period = GetNotePeriod(m_Note);

	if (m_Effect == EFFECT_NOTE_DELAY)
	{
		DoNoteDelay();
	}
	else
	{
		// Waveform bits meant to keep the positions reset them instead
		if (m_Waveforms & 0x04)
			m_VibratoPosition = 0;
		if (m_Waveforms & 0x40)
			m_TremoloPosition = 0;

		StartVoice();
		ProcessTickZeroEffect();
	}
}

// ----------------------------------------------------------------
// Function:	ProcessEffects
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM16::ProcessEffects(FModuleState* pState)
{
	m_Tick = pState->GetTick();

	if (IsPlayChannel())
		ProcessTickEffect();
}

// ----------------------------------------------------------------
// Function:	ComputeFinalVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM16::ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const
{
	const int Volume = FMin(int(m_MixVolume), int(MAX_VOLUME));
	const int Panning = FMin(int(m_MixPanning), 15);

	rVolumeL = Volume * 128 * (15 - Panning) / 15;
	rVolumeR = Volume * 128 * Panning / 15;
}

// ----------------------------------------------------------------
// Function:	GetTablePeriod
// Description:	N/A
// ----------------------------------------------------------------
uint16 FModuleChannel_PSM16::GetTablePeriod(int Position)
{
	const int iFinetune = Position / PERIOD_TABLE_NOTES;
	const int iNote = Position % PERIOD_TABLE_NOTES;
	if (Position < 0 || iFinetune >= 16 || iNote >= FModuleUtil::MOD_PERIOD_NOTES)
		return 0;

	return uint16(FModuleUtil::MOD_PERIOD_TABLE[iFinetune][iNote]);
}

// ----------------------------------------------------------------
// Function:	LoadInstrument
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM16::LoadInstrument()
{
	m_iSample = uint8(m_Instrument - 1);

	const FModuleSong_PSM16::LSampleHeader& Sample = m_pSequencer->GetSong()->GetSampleHeader(m_iSample);
	m_C2Frequency = Sample.m_C2Frequency;
	m_Finetune = Sample.m_Finetune;
	m_Volume = Sample.m_Volume;
	SendVolume(m_Volume);

	m_Position = 0;
	m_bHasInstrument = true;
}

// ----------------------------------------------------------------
// Function:	SetTonePortaTarget
// Description:	Direction comes from the notes, the same note sets no target
// ----------------------------------------------------------------
void FModuleChannel_PSM16::SetTonePortaTarget()
{
	m_PortaNote = m_Note;
	m_PortaTarget = GetNotePeriod(m_Note);
	m_bPortaUp = true;

	if (m_Note == m_LastNote)
		m_PortaTarget = 0;
	else if (m_Note < m_LastNote)
		m_bPortaUp = false;
}

// ----------------------------------------------------------------
// Function:	SendVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM16::SendVolume(uint8 Volume)
{
	if (Volume != m_MixVolume)
	{
		m_MixVolume = Volume;
		FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
	}
}

// ----------------------------------------------------------------
// Function:	SendPeriod
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM16::SendPeriod(uint16 Period)
{
	if (Period == 0)
		return;

	const uint32 Quotient = uint32(m_C2Frequency) * RATE_SCALE / Period;
	if (Quotient > 0xFFFF)
		return;

	const uint32 Rate = (Quotient << 2) & 0xFFFF;
	if (Rate != m_MixRate)
	{
		m_MixRate = Rate;
		FlagMixerChange(F_MOD_MIXERCHANGE_PERIOD);
	}
}

// ----------------------------------------------------------------
// Function:	StartVoice
// Description:	Stop the voice for missing samples instead of reading from address 0 like MASI
// ----------------------------------------------------------------
void FModuleChannel_PSM16::StartVoice()
{
	if (!m_bHasInstrument || !IsValidInstrumentSample(m_iSample, 0))
	{
		StopVoice();
		return;
	}

	SetActiveInstrumentSample(m_iSample, 0);
	SetTrigPosition(int(m_Position));
	RetrigVoice();
	FlagMixerChange(F_MOD_MIXERCHANGE_PERIOD | F_MOD_MIXERCHANGE_VOLUME);

	SendPeriod(m_Period);
	m_MixPanning = m_Panning;
}

// ----------------------------------------------------------------
// Function:	RestartVoice
// Description:	Voice keeps the sample, loop and rate
// ----------------------------------------------------------------
void FModuleChannel_PSM16::RestartVoice()
{
	if (GetActiveInstrument() != nullptr)
	{
		SetTrigPosition(int(m_Position));
		RetrigVoice();
	}
}

// ----------------------------------------------------------------
// Function:	ProcessTickZeroEffect
// Description:	Effect without a tick 0 action sends the period
// ----------------------------------------------------------------
void FModuleChannel_PSM16::ProcessTickZeroEffect()
{
	switch (m_Effect)
	{
		case EFFECT_FINE_PORTA_UP:
			DoPortaUp();
			break;
		case EFFECT_FINE_PORTA_DOWN:
			DoPortaDown();
			break;
		case EFFECT_FINE_VOLUME_UP:
			DoVolumeUp();
			break;
		case EFFECT_FINE_VOLUME_DOWN:
			DoVolumeDown();
			break;
		case EFFECT_GLISSANDO:
			m_Glissando = uint8((m_Glissando & 0xF0) | m_Param);
			break;
		case EFFECT_VIBRATO_WAVEFORM:
			m_Waveforms = uint8((m_Waveforms & 0xF0) | m_Param);
			break;
		case EFFECT_FINETUNE:
			m_Finetune = uint8((m_Finetune & 0x0F) | m_Param);
			break;
		case EFFECT_TREMOLO_WAVEFORM:
			m_Waveforms = uint8((m_Waveforms & 0x0F) | m_Param << 4);
			break;
		case EFFECT_PATTERN_JUMP:
			m_pSequencer->DoPatternJump(m_Param);
			break;
		case EFFECT_PATTERN_BREAK:
			m_pSequencer->DoPatternBreak(m_Param);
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
			m_Panning = m_Param;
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
		case EFFECT_SAMPLE_OFFSET:
			DoSampleOffset();
			SendPeriod(m_Period);
			break;
		default:
			SendPeriod(m_Period);
			break;
	}
}

// ----------------------------------------------------------------
// Function:	ProcessTickEffect
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM16::ProcessTickEffect()
{
	switch (m_Effect)
	{
		case EFFECT_ARPEGGIO:
			DoArpeggio();
			break;
		case EFFECT_PORTA_UP:
			DoPortaUp();
			break;
		case EFFECT_PORTA_DOWN:
			DoPortaDown();
			break;
		case EFFECT_TONE_PORTA:
			if (m_Param != 0)
			{
				// Param sets the speed once
				m_PortaSpeed = m_Param;
				m_Param = 0;
			}
			DoTonePorta();
			break;
		case EFFECT_VIBRATO:
			if (m_Param != 0)
				FModuleSong_PSM::MergeNibbles(m_Vibrato, m_Param);
			DoVibrato();
			break;
		case EFFECT_TONE_PORTA_VOLUME_UP:
			DoTonePorta();
			DoVolumeUp();
			break;
		case EFFECT_TONE_PORTA_VOLUME_DOWN:
			DoTonePorta();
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
// Function:	DoVolumeUp
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM16::DoVolumeUp()
{
	m_Volume = uint8(m_Volume + m_Param);
	if (m_Volume >= MAX_VOLUME)
		m_Volume = MAX_VOLUME;

	SendVolume(m_Volume);
}

// ----------------------------------------------------------------
// Function:	DoVolumeDown
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM16::DoVolumeDown()
{
	m_Volume = uint8(m_Volume - m_Param);
	if (m_Volume & 0x80)
		m_Volume = 0;

	SendVolume(m_Volume);
}

// ----------------------------------------------------------------
// Function:	DoPortaUp
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM16::DoPortaUp()
{
	m_Period = uint16(m_Period - m_Param);
	if ((m_Period & 0xFFF) < PERIOD_LIMIT_MIN)
		m_Period = uint16((m_Period & 0xF000) | PERIOD_LIMIT_MIN);

	SendPeriod(m_Period);
}

// ----------------------------------------------------------------
// Function:	DoPortaDown
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM16::DoPortaDown()
{
	m_Period = uint16(m_Period + m_Param);
	if (m_Period >= PERIOD_LIMIT_MAX)
		m_Period = PERIOD_LIMIT_MAX;

	SendPeriod(m_Period);
}

// ----------------------------------------------------------------
// Function:	DoTonePorta
// Description:	Periods compare as signed 16-bit values
// ----------------------------------------------------------------
void FModuleChannel_PSM16::DoTonePorta()
{
	if (m_PortaTarget == 0)
		return;

	const int16 Target = int16(m_PortaTarget);
	bool bReached;

	if (m_bPortaUp)
	{
		m_Period = uint16(m_Period - m_PortaSpeed);
		bReached = Target >= int16(m_Period);
	}
	else
	{
		m_Period = uint16(m_Period + m_PortaSpeed);
		bReached = Target <= int16(m_Period);
	}

	if (bReached)
	{
		m_Period = m_PortaTarget;
		m_LastNote = m_PortaNote;
		m_PortaTarget = 0;
	}

	uint16 Period = m_Period;

	// Handle glissando
	if (m_Glissando != 0)
	{
		const int Position = (m_Finetune & 0xF) * PERIOD_TABLE_NOTES;
		for (int i = 0; i < PERIOD_TABLE_NOTES; i++)
		{
			if (Period >= GetTablePeriod(Position + i))
			{
				Period = GetTablePeriod(Position + i);
				break;
			}
		}
	}

	SendPeriod(Period);
}

// ----------------------------------------------------------------
// Function:	DoVibrato
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM16::DoVibrato()
{
	const uint8 Value = FModuleSong_PSM::GetWaveform(m_Waveforms & 3, m_VibratoPosition, m_VibratoPosition);
	const int Delta = (m_Vibrato & 0xF) * Value >> 7;

	SendPeriod(uint16(sint8(m_VibratoPosition) >= 0 ? m_Period + Delta : m_Period - Delta));
	m_VibratoPosition = uint8(m_VibratoPosition + ((m_Vibrato >> 2) & 0x3C));
}

// ----------------------------------------------------------------
// Function:	DoTremolo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM16::DoTremolo()
{
	if (m_Param != 0)
		FModuleSong_PSM::MergeNibbles(m_Tremolo, m_Param);

	const uint8 Value = FModuleSong_PSM::GetWaveform((m_Waveforms >> 4) & 3, m_TremoloPosition, 0);
	const int Delta = (m_Tremolo & 0xF) * Value >> 6;

	int Volume = sint8(m_TremoloPosition) >= 0 ? m_Volume + Delta : m_Volume - Delta;
	if (Volume < 0 || Volume > 0xFF)
		Volume = 0;
	if (sint8(Volume) >= MAX_VOLUME)
		Volume = MAX_VOLUME;

	SendVolume(uint8(Volume));
	m_TremoloPosition = uint8(m_TremoloPosition + ((m_Tremolo >> 2) & 0x3C));
}

// ----------------------------------------------------------------
// Function:	DoRetrig
// Description:	Tick 0 retriggers only without a note
// ----------------------------------------------------------------
void FModuleChannel_PSM16::DoRetrig()
{
	if (m_Param == 0)
		return;
	if (m_Tick == 0 && m_Note != 0)
		return;

	if (m_Tick % m_Param == 0)
		StartVoice();
}

// ----------------------------------------------------------------
// Function:	DoNoteCut
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM16::DoNoteCut()
{
	if (m_Tick == m_Param)
	{
		m_Volume = 0;
		SendVolume(m_Volume);
	}
}

// ----------------------------------------------------------------
// Function:	DoNoteDelay
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM16::DoNoteDelay()
{
	if (m_Tick == m_Param && m_Note != 0)
		StartVoice();
}

// ----------------------------------------------------------------
// Function:	DoSampleOffset
// Description:	LPR runs it before the start of a note and again on tick 0,
//				so a note starts at the offset and the next start without
//				an instrument at twice the offset
// ----------------------------------------------------------------
void FModuleChannel_PSM16::DoSampleOffset()
{
	RestartVoice();
	m_Position += m_Offset;
}

// ----------------------------------------------------------------
// Function:	DoArpeggio
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PSM16::DoArpeggio()
{
	const int Step = m_Tick % 3;
	if (Step == 0)
	{
		SendPeriod(m_Period);
		return;
	}

	const int Raise = Step == 1 ? m_Param >> 4 : m_Param & 0xF;
	const int Position = (m_Finetune & 0xF) * PERIOD_TABLE_NOTES;

	for (int i = 0; i < PERIOD_TABLE_NOTES - 1; i++)
	{
		if (m_Period >= GetTablePeriod(Position + i))
		{
			SendPeriod(GetTablePeriod(Position + i + Raise));
			return;
		}
	}
}
