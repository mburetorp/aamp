// ----------------------------------------------------------------
// File: mod_channel_mt.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include "mod_channel_mt.h"

// Vibrato and tremolo table of MultiTracker
constexpr sint16 MT_SINE_TABLE[64] =
{
	0, 24, 49, 73, 97, 120, 141, 161, 180, 197, 211, 224, 235, 243, 250, 253,
	254, 253, 250, 244, 235, 225, 212, 197, 180, 162, 141, 120, 97, 74, 50, 25,
	0, -24, -49, -73, -97, -119, -141, -161, -179, -196, -211, -224, -235, -243, -249, -253,
	-254, -253, -250, -244, -235, -225, -212, -197, -180, -162, -142, -120, -98, -74, -50, -25
};
// Frequencies of octave 0 and the next C, doubled for GUS
constexpr uint32 MT_NOTE_TABLE[13] = {
	6934, 7346, 7784, 8248, 8736, 9256, 9808, 10390, 11008, 11662, 12356, 13092, 13870
};
// Slides use a pseudo period of this / frequency, the Amiga period 1712 * 256 at the first note
constexpr uint32 MT_PERIOD_SCALE = MT_NOTE_TABLE[0] * 1712 << 8;
// GUS output rate times the number of voices
constexpr uint32 MT_GUS_RATE = 617400;
// Voices MultiTracker plays on GUS
constexpr uint32 MT_GUS_VOICES = 32;
// Frequency to 16-bit GUS frequency control, without bit 0
constexpr uint32 MT_FREQUENCY_DIVISOR = 63;
// Pseudo period step of 1xx, 2xx, 3xx, E1x and E2x per param
constexpr int MT_SLIDE_SHIFT = 8;

// ----------------------------------------------------------------
// Function:	FModuleChannel_MT
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel_MT::FModuleChannel_MT(FModuleSequencer_MT* pSequencer)
{
	m_pSequencer = pSequencer;
}

// ----------------------------------------------------------------
// Function:	ProcessRow
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_MT::ProcessRow(FModuleState*, const FModuleNote& Note)
{
	if (m_pSequencer->GetRowTickCounter() > 0)
		ProcessTick(m_pSequencer->GetRowTickCounter());

	ProcessRowEvent(Note);
	StartRowVoice();
	SendMixer();
}

// ----------------------------------------------------------------
// Function:	ProcessEffects
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_MT::ProcessEffects(FModuleState* pState)
{
	if (pState->GetTick() > 0)
	{
		ProcessTick(pState->GetTick());
	}
	else
	{
		// Run the last tick before repeating the row
		ProcessTick(m_pSequencer->GetRowTickCounter());
		StartRowVoice();
	}

	SendMixer();
}

// ----------------------------------------------------------------
// Function:	ComputeFinalVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_MT::ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const
{
	const int Volume = m_Rate > 0 ? m_SentVolume << 7 : 0;
	const int Pan = GetPanning() / 17; // GUS pans with 16 positions

	rVolumeL = Volume * (MAX_PAN - Pan) / MAX_PAN;
	rVolumeR = Volume * Pan / MAX_PAN;
}

// ----------------------------------------------------------------
// Function:	GetNoteFrequency
// Description:	N/A
// ----------------------------------------------------------------
uint32 FModuleChannel_MT::GetNoteFrequency(const int Note, const sint8 FineTune)
{
	const int iNote = Note % 12;
	sint32 Frequency = sint32(MT_NOTE_TABLE[iNote]);

	// Finetune steps are 1/7 semitone up or 1/8 down
	if (FineTune > 0)
	{
		Frequency += (sint32(MT_NOTE_TABLE[iNote + 1]) - Frequency) / 7 * FineTune;
	}
	else
	{
		const sint32 Below = iNote > 0 ? sint32(MT_NOTE_TABLE[iNote - 1]) : sint32(MT_NOTE_TABLE[11] / 2);
		Frequency += (Frequency - Below) / 8 * FineTune;
	}

	return uint32(Frequency) << (Note / 12);
}

// ----------------------------------------------------------------
// Function:	ProcessTick
// Description:	Apply tick effects and update voice playback
// ----------------------------------------------------------------
void FModuleChannel_MT::ProcessTick(const int TickCounter)
{
	ProcessTickEffect(TickCounter);
	StartVoice(0);

	if (!m_bKeyOn && IsPlaying())
		StopVoice();
}

// ----------------------------------------------------------------
// Function:	ProcessRowEvent
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_MT::ProcessRowEvent(const FModuleNote& Note)
{
	const FModuleSong_MT* pSong = m_pSequencer->GetSong();
	const int NoteNumber = Note.m_NoteNumber > 0 ? Note.m_NoteNumber : 0;
	const int iInstrument = Note.m_iInstrument + 1;
	const uint8 Effect = Note.m_Effect;
	const uint8 Param = Note.m_EffectParam;
	const uint8 Extended = Param >> 4;
	const uint8 PrevEffect = m_Effect;

	// Finetune of the sample number on the row changes before the sample loads
	if (Effect == EFFECT_EXTENDED && Extended == EXTENDED_SET_FINETUNE)
		m_pSequencer->SetFineTune(iInstrument, sint8(Param & 0xF));

	if (iInstrument > 0)
	{
		m_bKeyOn = true;

		// Tone portamento keeps the same instrument playing without a restart
		if (Effect != EFFECT_TONE_PORTA || iInstrument != m_iInstrument)
			m_bStarted = false;

		m_iInstrument = uint8(iInstrument);
		m_Volume = iInstrument <= pSong->GetNumInstruments() ? sint8(pSong->GetSampleHeader(iInstrument - 1).m_Volume) : 0;
		m_FineTune = m_pSequencer->GetFineTune(iInstrument);
	}

	if (PrevEffect != EFFECT_TREMOLO)
		m_TremoloVolume = m_Volume;

	if (Effect != EFFECT_TONE_PORTA && Effect != EFFECT_TONE_PORTA_VOLUME_SLIDE && NoteNumber > 0)
	{
		m_Note = uint8(NoteNumber);

		if (Effect != EFFECT_EXTENDED || Extended != EXTENDED_NOTE_DELAY || (Param & 0xF) == 0)
		{
			m_bStarted = false;
			m_bKeyOn = true;
			m_Frequency = GetNoteFrequency(NoteNumber, m_FineTune);
			m_BaseFrequency = m_Frequency;
		}
	}

	const bool bPrevVibrato = PrevEffect == EFFECT_VIBRATO || PrevEffect == EFFECT_VIBRATO_VOLUME_SLIDE;
	const bool bVibrato = Effect == EFFECT_VIBRATO || Effect == EFFECT_VIBRATO_VOLUME_SLIDE;

	if (!bPrevVibrato)
		m_BaseFrequency = m_Frequency;
	if (PrevEffect == EFFECT_TREMOLO && Effect != EFFECT_TREMOLO)
		m_WavePosition = 0;

	// Vibrato that ends on a row without a note or instrument goes back to the base frequency
	if (bPrevVibrato && !bVibrato && NoteNumber == 0 && iInstrument == 0)
	{
		m_WavePosition = 0;
		m_Frequency = m_BaseFrequency;
	}

	m_Effect = Effect;
	m_Param = Param;

	switch (Effect)
	{
		case EFFECT_PORTA_UP:
		case EFFECT_PORTA_DOWN:
			m_Param = uint16(Param << MT_SLIDE_SHIFT);
			break;
		case EFFECT_TONE_PORTA:
			if (Param != 0)
				m_PortaSpeed = uint32(Param) << MT_SLIDE_SHIFT;
			if (NoteNumber > 0)
				m_PortaTarget = GetNoteFrequency(NoteNumber, m_FineTune);
			break;
		case EFFECT_VIBRATO:
			if (Param & 0xF0)
				m_VibratoParam = uint8((m_VibratoParam & 0xF) | (Param & 0xF0));
			if (Param & 0xF)
				m_VibratoParam = uint8((m_VibratoParam & 0xF0) | (Param & 0xF));
			break;
		case EFFECT_TONE_PORTA_VOLUME_SLIDE:
			if (NoteNumber > 0)
				m_PortaTarget = GetNoteFrequency(NoteNumber, m_FineTune);
			break;
		case EFFECT_TREMOLO:
			if (Param != 0)
				m_TremoloParam = Param;
			break;
		case EFFECT_POSITION_JUMP:
			m_pSequencer->DoPatternJump(Param);
			break;
		case EFFECT_SET_VOLUME:
			if (Param <= MAX_VOLUME)
				m_Volume = sint8(Param);
			break;
		case EFFECT_PATTERN_BREAK:
			m_pSequencer->DoPatternBreak(Param);
			break;
		case EFFECT_EXTENDED:
			switch (Extended)
			{
				// E1x slides by the full parameter 10h + x
				case EXTENDED_FINE_PORTA_UP:
					if (m_Frequency != 0)
						SlideFrequency(-(sint32(Param) << MT_SLIDE_SHIFT));
					break;
				case EXTENDED_FINE_PORTA_DOWN:
					if (m_Frequency != 0)
						SlideFrequency(sint32(Param) << MT_SLIDE_SHIFT);
					break;
				case EXTENDED_FINE_VOLUME_UP:
					m_Volume = m_Volume <= MAX_VOLUME - (Param & 0xF) ? sint8(m_Volume + (Param & 0xF)) : sint8(MAX_VOLUME);
					break;
				case EXTENDED_FINE_VOLUME_DOWN:
					m_Volume = m_Volume >= (Param & 0xF) ? sint8(m_Volume - (Param & 0xF)) : 0;
					break;
				case EXTENDED_PATTERN_DELAY:
					m_pSequencer->DoPatternDelay(Param & 0xF);
					break;
			}
			break;
		case EFFECT_SET_TEMPO:
			m_pSequencer->DoSetTempo(Param);
			break;
	}
}

// ----------------------------------------------------------------
// Function:	ProcessTickEffect
// Description:	Run the effect for the current tick
// ----------------------------------------------------------------
void FModuleChannel_MT::ProcessTickEffect(const int TickCounter)
{
	switch (m_Effect)
	{
		case EFFECT_ARPEGGIO:
			if (m_Param != 0 && m_Note != 0)
			{
				// Arpeggio notes play without the finetune
				const int Note = m_Note + (TickCounter % 3 == 1 ? m_Param >> 4 & 0xF : TickCounter % 3 == 2 ? m_Param & 0xF : 0);
				m_Frequency = MT_NOTE_TABLE[Note % 12] << (Note / 12);
			}
			break;
		case EFFECT_PORTA_UP:
			if (m_Frequency != 0 && m_Note != 0)
				SlideFrequency(-sint32(m_Param));
			break;
		case EFFECT_PORTA_DOWN:
			if (m_Frequency != 0 && m_Note != 0)
				SlideFrequency(m_Param);
			break;
		case EFFECT_TONE_PORTA:
			DoTonePorta(true);
			break;
		case EFFECT_VIBRATO:
			DoVibrato();
			break;
		case EFFECT_TONE_PORTA_VOLUME_SLIDE:
			DoTonePorta(false);
			DoVolumeSlide();
			break;
		case EFFECT_VIBRATO_VOLUME_SLIDE:
			DoVibrato();
			DoVolumeSlide();
			break;
		case EFFECT_TREMOLO:
			DoTremolo();
			break;
		case EFFECT_VOLUME_SLIDE:
			DoVolumeSlide();
			break;
		case EFFECT_EXTENDED:
			if ((m_Param & 0xF) == TickCounter || (m_Param >> 4) == EXTENDED_SET_PAN)
			{
				switch (m_Param >> 4)
				{
					case EXTENDED_SET_PAN:
						SetPanning((m_Param & 0xF) * 17);
						break;
					case EXTENDED_RETRIGGER:
						m_bStarted = false;
						m_bKeyOn = true;
						break;
					case EXTENDED_NOTE_CUT:
						m_bKeyOn = false;
						break;
					case EXTENDED_NOTE_DELAY:
						m_bKeyOn = true;
						m_Volume = m_iInstrument > 0 && m_iInstrument <= m_pSequencer->GetSong()->GetNumInstruments() ? sint8(m_pSequencer->GetSong()->GetSampleHeader(m_iInstrument - 1).m_Volume) : 0;
						m_bStarted = false;
						m_Frequency = GetNoteFrequency(m_Note, m_FineTune);
						break;
				}
			}
			break;
	}
}

// ----------------------------------------------------------------
// Function:	StartRowVoice
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_MT::StartRowVoice()
{
	// Sample offset restarts the voice even on delayed rows
	if (m_Effect == EFFECT_SAMPLE_OFFSET)
		m_bStarted = false;

	StartVoice(m_Effect == EFFECT_SAMPLE_OFFSET ? uint16(m_Param << 8) : 0);
}

// ----------------------------------------------------------------
// Function:	StartVoice
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_MT::StartVoice(uint32 Offset)
{
	if (m_bStarted || m_Frequency == 0 || !m_bKeyOn)
		return;

	m_bStarted = true;

	const FModuleSong_MT* pSong = m_pSequencer->GetSong();
	if (m_iInstrument > 0 && IsValidInstrumentSample(m_iInstrument - 1, 0))
	{
		const FModuleSong_MT::LSampleHeader& Header = pSong->GetSampleHeader(m_iInstrument - 1);
		bool bPlay = true;

		// Offsets past the end restart a looped sample at the loop start
		if (Header.IsLooped())
		{
			if (Offset >= Header.m_LoopEnd)
				Offset = Header.m_LoopStart;
		}
		else if (Offset >= Header.m_Length)
		{
			bPlay = false;
		}

		if (bPlay)
		{
			SetActiveInstrumentSample(m_iInstrument - 1, 0);
			SetTrigPosition(int(Offset));
			RetrigVoice();
			FlagMixerChange(F_MOD_MIXERCHANGE_PERIOD | F_MOD_MIXERCHANGE_VOLUME);
			return;
		}
	}

	StopVoice();
}

// ----------------------------------------------------------------
// Function:	SendMixer
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_MT::SendMixer()
{
	const uint32 Rate = uint32(uint64((m_Frequency / MT_FREQUENCY_DIVISOR & 0xFFFF) >> 1) * MT_GUS_RATE / (MT_GUS_VOICES * 512));
	if (Rate != m_Rate)
	{
		if ((Rate == 0) != (m_Rate == 0))
			FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);

		m_Rate = Rate;
		FlagMixerChange(F_MOD_MIXERCHANGE_PERIOD);
	}

	const uint8 Volume = uint8(FClamp(int(m_Volume), 0, int(MAX_VOLUME)));
	if (Volume != m_SentVolume)
	{
		m_SentVolume = Volume;
		FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
	}
}

// ----------------------------------------------------------------
// Function:	SlideFrequency
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_MT::SlideFrequency(const sint32 Slide)
{
	// Sliding past period 0 sets frequency to 0
	const uint32 Period = MT_PERIOD_SCALE / m_Frequency + uint32(Slide);
	if (Period != 0)
		m_Frequency = MT_PERIOD_SCALE / Period;
}

// ----------------------------------------------------------------
// Function:	DoTonePorta
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_MT::DoTonePorta(const bool bReachTarget)
{
	if (m_Frequency == 0)
		return;

	// One step to the target leaves 3xx active
	if (bReachTarget && MT_PERIOD_SCALE / m_Frequency <= m_PortaSpeed)
	{
		m_Frequency = m_PortaTarget;
		return;
	}

	if (m_Frequency < m_PortaTarget)
	{
		if (m_Note != 0)
		{
			const uint32 Period = MT_PERIOD_SCALE / m_Frequency - m_PortaSpeed;
			const uint32 Frequency = MT_PERIOD_SCALE / Period;
			if (Frequency != 0)
				m_Frequency = Frequency;
		}

		if (m_Frequency >= m_PortaTarget)
		{
			m_Frequency = m_PortaTarget;
			m_Effect = 0;
			m_Param = 0;
		}
	}

	if (m_Frequency > m_PortaTarget)
	{
		if (m_Note != 0)
		{
			const uint32 Period = MT_PERIOD_SCALE / m_Frequency + m_PortaSpeed;
			const uint32 Frequency = Period != 0 ? MT_PERIOD_SCALE / Period : 0;
			if (Frequency != 0)
				m_Frequency = Frequency;
		}

		if (m_Frequency <= m_PortaTarget)
		{
			m_Frequency = m_PortaTarget;
			m_Effect = 0;
			m_Param = 0;
		}
	}
}

// ----------------------------------------------------------------
// Function:	DoVibrato
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_MT::DoVibrato()
{
	m_WavePosition = uint8((m_WavePosition + (m_VibratoParam >> 4)) & 63);

	if (m_BaseFrequency == 0)
		return;

	// MultiTracker uses half the Protracker vibrato depth
	const uint32 Period = MT_PERIOD_SCALE / m_BaseFrequency - uint32(MT_SINE_TABLE[m_WavePosition] * (m_VibratoParam & 0xF));
	if (Period != 0)
		m_Frequency = MT_PERIOD_SCALE / Period;
}

// ----------------------------------------------------------------
// Function:	DoTremolo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_MT::DoTremolo()
{
	m_WavePosition = uint8((m_WavePosition + (m_TremoloParam >> 4)) & 63);

	const int Delta = (MT_SINE_TABLE[m_WavePosition] * (m_TremoloParam & 0xF)) >> 8;
	m_Volume = sint8(FClamp(m_TremoloVolume + Delta, 0, int(MAX_VOLUME)));
}

// ----------------------------------------------------------------
// Function:	DoVolumeSlide
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_MT::DoVolumeSlide()
{
	// Slide up by the high nibble if set or down by the low nibble
	if (m_Param > 0xF)
		m_Volume = sint8(FMin(m_Volume + (m_Param >> 4), int(MAX_VOLUME)));
	else
		m_Volume = m_Volume < m_Param ? 0 : sint8(m_Volume - m_Param);
}
