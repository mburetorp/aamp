// ----------------------------------------------------------------
// File: mod_channel_669.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include "mod_channel_669.h"

constexpr int C669_RATE_DIVISOR			= 46 * 512;		// Mixer steps frequency / 512 bytes per sample at 1000000 / 46 Hz
constexpr int C669_RATE_SCALE			= 1000000;		// Sound Blaster time constant base
constexpr uint16 C669_FREQUENCY_BIAS	= 0x200;		// Composer 669 keeps the frequency - 200h

// Frequencies of the 60 notes, C-0 - B-4
constexpr uint16 C669_NOTE_TABLE[60] = {
	0x031, 0x033, 0x037, 0x03A, 0x03D, 0x041, 0x045, 0x049, 0x04D, 0x052, 0x057, 0x05C,
	0x062, 0x067, 0x06E, 0x074, 0x07B, 0x082, 0x08A, 0x092, 0x09B, 0x0A4, 0x0AE, 0x0B9,
	0x0C4, 0x0CF, 0x0DC, 0x0E9, 0x0F7, 0x105, 0x115, 0x125, 0x137, 0x149, 0x15D, 0x172,
	0x188, 0x19F, 0x1B8, 0x1D2, 0x1EE, 0x20B, 0x22A, 0x24B, 0x26E, 0x293, 0x2BB, 0x2E4,
	0x310, 0x33F, 0x370, 0x3A4, 0x3DC, 0x417, 0x455, 0x497, 0x4DD, 0x527, 0x576, 0x5C9
};

// ----------------------------------------------------------------
// Function:	FModuleChannel_669
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel_669::FModuleChannel_669(FModuleSequencer_669* pSequencer)
{
	m_pSequencer = pSequencer;
}

// ----------------------------------------------------------------
// Function:	ProcessRow
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_669::ProcessRow(FModuleState*, const FModuleNote& Note)
{
	if (Note.m_NoteNumber >= 0)
	{
		ProcessNote(Note);
	}
	else
	{
		if (Note.m_VolumeColumn > 0)
			m_Volume = uint8(Note.m_VolumeColumn - 1);

		ProcessCommand(Note);
	}

	ProcessTick();
	SendMixer();
}

// ----------------------------------------------------------------
// Function:	ProcessEffects
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_669::ProcessEffects(FModuleState*)
{
	ProcessTick();
	SendMixer();
}

// ----------------------------------------------------------------
// Function:	ComputeFinalVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_669::ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const
{
	// Composer 669 scales samples by volume / 15
	const int FinalVolume = m_Rate > 0 ? m_SentVolume * 4096 / MAX_VOLUME : 0;
	const int FinalPanning64 = (GetPanning() * 128 / 255 - 64) * GetSong()->GetPanningSeparation() / 128; // Convert 0 - 255 to -64 - 64 and apply the pan separation

	rVolumeL = FinalVolume * (64 - FinalPanning64) >> 6;
	rVolumeR = FinalVolume * (64 + FinalPanning64) >> 6;
}

// ----------------------------------------------------------------
// Function:	ProcessNote
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_669::ProcessNote(const FModuleNote& Note)
{
	const int NoteNumber = Note.m_NoteNumber;

	// Note clears the slides and the frequency adjust without taking it off
	m_Slide = 0;
	m_PortaTicks = 0;
	m_bVibrato = false;
	m_FrequencyAdjust = 0;
	m_Volume = uint8(Note.m_VolumeColumn - 1);

	if (Note.m_Effect != EFFECT_TONE_PORTA)
	{
		m_Frequency = uint16(C669_NOTE_TABLE[NoteNumber] - C669_FREQUENCY_BIAS);
		StartSample(Note.m_iInstrument);
		ProcessCommand(Note);
		return;
	}

	// Slides never end if the initial gap is smaller than one step (2 * param - 1)
	const uint16 Target = C669_NOTE_TABLE[NoteNumber];
	const uint16 Frequency = uint16(m_Frequency + C669_FREQUENCY_BIAS);

	m_PortaTarget = uint16(Target - C669_FREQUENCY_BIAS);
	m_bSlideDown = Target <= Frequency;

	const uint8 Param = Note.m_EffectParam;
	if (Param > 0)
	{
		m_Slide = uint8(2 * Param - 1);
		m_PortaTicks = uint16((m_bSlideDown ? Frequency - Target : Target - Frequency) / m_Slide);
	}
}

// ----------------------------------------------------------------
// Function:	ProcessCommand
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_669::ProcessCommand(const FModuleNote& Note)
{
	if (Note.m_Effect == EFFECT_NONE)
		return;

	m_Frequency = uint16(m_Frequency - m_FrequencyAdjust);
	m_Slide = 0;
	m_PortaTicks = 0;
	m_bVibrato = false;
	m_FrequencyAdjust = 0;

	const uint8 Param = Note.m_EffectParam;
	switch (Note.m_Effect)
	{
		case EFFECT_PORTA_UP:
			m_bSlideDown = false;
			m_Slide = uint8(Param > 0 ? 2 * Param - 1 : 0);
			break;
		case EFFECT_PORTA_DOWN:
			m_bSlideDown = true;
			m_Slide = uint8(Param > 0 ? 2 * Param - 1 : 0);
			break;
		case EFFECT_FREQUENCY_ADJUST:
			m_FrequencyAdjust = uint8(Param * 2);
			m_Frequency = uint16(m_Frequency + m_FrequencyAdjust);
			break;
		case EFFECT_VIBRATO:
			m_bVibrato = true;
			m_Slide = uint8(Param << 4);
			break;
		case EFFECT_SET_TEMPO:
			m_pSequencer->DoSetTempo(Param);
			break;
	}
}

// ----------------------------------------------------------------
// Function:	ProcessTick
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_669::ProcessTick()
{
	// Vibrato flips the slide direction every tick
	if (m_bVibrato)
		m_bSlideDown = !m_bSlideDown;

	if (m_PortaTicks > 0 && --m_PortaTicks == 0)
	{
		m_Slide = 0;
		m_Frequency = m_PortaTarget;
	}

	m_Frequency = uint16(m_bSlideDown ? m_Frequency - m_Slide : m_Frequency + m_Slide);
}

// ----------------------------------------------------------------
// Function:	StartSample
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_669::StartSample(const int iInstrument)
{
	if (IsValidInstrumentSample(iInstrument, 0))
	{
		SetActiveInstrumentSample(iInstrument, 0);
		SetTrigPosition(0);
		RetrigVoice();
		FlagMixerChange(F_MOD_MIXERCHANGE_PERIOD | F_MOD_MIXERCHANGE_VOLUME);
	}
	else
	{
		// Stop playback if the sample is missing
		StopVoice();
	}
}

// ----------------------------------------------------------------
// Function:	SendMixer
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_669::SendMixer()
{
	const int Frequency = int(sint16(m_Frequency)) + C669_FREQUENCY_BIAS;
	const int Rate = Frequency > 0 ? int(sint64(Frequency) * C669_RATE_SCALE / C669_RATE_DIVISOR) : 0;

	if (Rate != m_Rate)
	{
		if ((Rate == 0) != (m_Rate == 0))
			FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);

		m_Rate = Rate;
		FlagMixerChange(F_MOD_MIXERCHANGE_PERIOD);
	}

	if (m_Volume != m_SentVolume)
	{
		m_SentVolume = m_Volume;
		FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
	}
}
