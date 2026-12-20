// ----------------------------------------------------------------
// File: mod_channel_ut.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include "mod_channel_ut.h"

constexpr uint32 UT_PERIOD_SCALE		= 57272720;					// Frequency is 57272720 / period Hz plus the finetune
constexpr uint16 UT_MAX_PERIOD			= 0x7D00;					// 2xx and E2x slide below this
constexpr uint16 UT_MIN_SLIDE_PERIOD	= 0x0E;						// 1xx slides while the period is above this plus the slide
constexpr uint16 UT_FADE_VOLUME			= 0x200;					// GUS volume the driver fades a voice to before a new note
constexpr uint32 UT_MAX_AMPLITUDE		= (256 + 0x70) << 0xF;		// Amplitude of GUS volume F70h, which volume 255 ramps to
constexpr uint8 UT_NO_VOICE_PAN			= 0xFF;						// Pan of the header is not sent yet

// GUS volumes the driver ramps to for the volumes 0 - 255, 8 below the high byte of the driver volume table
constexpr uint16 UT_GUS_VOLUMES[256] = {
	0x1E0, 0x770, 0x870, 0x900, 0x970, 0x9C0, 0xA00, 0xA40, 0xA70, 0xAA0, 0xAC0, 0xAE0, 0xB00, 0xB20, 0xB40, 0xB60,
	0xB70, 0xB90, 0xBA0, 0xBB0, 0xBC0, 0xBD0, 0xBE0, 0xBF0, 0xC00, 0xC10, 0xC20, 0xC30, 0xC40, 0xC50, 0xC60, 0xC70,
	0xC70, 0xC80, 0xC90, 0xC90, 0xCA0, 0xCA0, 0xCB0, 0xCB0, 0xCC0, 0xCC0, 0xCD0, 0xCD0, 0xCE0, 0xCE0, 0xCF0, 0xCF0,
	0xD00, 0xD00, 0xD10, 0xD10, 0xD20, 0xD20, 0xD30, 0xD30, 0xD40, 0xD40, 0xD50, 0xD50, 0xD60, 0xD60, 0xD70, 0xD70,
	0xD70, 0xD80, 0xD80, 0xD80, 0xD90, 0xD90, 0xD90, 0xD90, 0xDA0, 0xDA0, 0xDA0, 0xDA0, 0xDB0, 0xDB0, 0xDB0, 0xDB0,
	0xDC0, 0xDC0, 0xDC0, 0xDC0, 0xDD0, 0xDD0, 0xDD0, 0xDD0, 0xDE0, 0xDE0, 0xDE0, 0xDE0, 0xDF0, 0xDF0, 0xDF0, 0xDF0,
	0xE00, 0xE00, 0xE00, 0xE00, 0xE10, 0xE10, 0xE10, 0xE10, 0xE20, 0xE20, 0xE20, 0xE20, 0xE30, 0xE30, 0xE30, 0xE30,
	0xE40, 0xE40, 0xE40, 0xE40, 0xE50, 0xE50, 0xE50, 0xE50, 0xE60, 0xE60, 0xE60, 0xE60, 0xE70, 0xE70, 0xE70, 0xE70,
	0xE70, 0xE80, 0xE80, 0xE80, 0xE80, 0xE80, 0xE80, 0xE80, 0xE90, 0xE90, 0xE90, 0xE90, 0xE90, 0xE90, 0xE90, 0xE90,
	0xEA0, 0xEA0, 0xEA0, 0xEA0, 0xEA0, 0xEA0, 0xEA0, 0xEA0, 0xEB0, 0xEB0, 0xEB0, 0xEB0, 0xEB0, 0xEB0, 0xEB0, 0xEB0,
	0xEC0, 0xEC0, 0xEC0, 0xEC0, 0xEC0, 0xEC0, 0xEC0, 0xEC0, 0xED0, 0xED0, 0xED0, 0xED0, 0xED0, 0xED0, 0xED0, 0xED0,
	0xEE0, 0xEE0, 0xEE0, 0xEE0, 0xEE0, 0xEE0, 0xEE0, 0xEE0, 0xEF0, 0xEF0, 0xEF0, 0xEF0, 0xEF0, 0xEF0, 0xEF0, 0xEF0,
	0xF00, 0xF00, 0xF00, 0xF00, 0xF00, 0xF00, 0xF00, 0xF00, 0xF10, 0xF10, 0xF10, 0xF10, 0xF10, 0xF10, 0xF10, 0xF10,
	0xF20, 0xF20, 0xF20, 0xF20, 0xF20, 0xF20, 0xF20, 0xF20, 0xF30, 0xF30, 0xF30, 0xF30, 0xF30, 0xF30, 0xF30, 0xF30,
	0xF40, 0xF40, 0xF40, 0xF40, 0xF40, 0xF40, 0xF40, 0xF40, 0xF50, 0xF50, 0xF50, 0xF50, 0xF50, 0xF50, 0xF50, 0xF50,
	0xF60, 0xF60, 0xF60, 0xF60, 0xF60, 0xF60, 0xF60, 0xF60, 0xF70, 0xF70, 0xF70, 0xF70, 0xF70, 0xF70, 0xF70, 0xF70,
};

// Half a sine of the vibrato and tremolo
constexpr uint8 UT_SINE[32] = {
	0, 11, 23, 35, 45, 55, 65, 74, 83, 91, 99, 105, 112, 117, 121, 124,
	127, 124, 121, 117, 112, 105, 99, 91, 83, 74, 65, 55, 45, 35, 23, 11,
};

// ----------------------------------------------------------------
// Function:	UT_GetAmplitude
// Description:	Returns the linear amplitude of a 12-bit GUS volume, 8192 at the volume of 255
// ----------------------------------------------------------------
static int UT_GetAmplitude(const uint16 GusVolume)
{
	const uint64 Amplitude = uint64(256 + (GusVolume & 0xFF)) << (GusVolume >> 8);

	return int((Amplitude * 8192 + UT_MAX_AMPLITUDE / 2) / UT_MAX_AMPLITUDE);
}

// ----------------------------------------------------------------
// Function:	UT_IsReverse
// Description:	N/A
// ----------------------------------------------------------------
static bool UT_IsReverse(const FModuleSong_UT::LSampleVariant Variant)
{
	return Variant >= FModuleSong_UT::SAMPLE_VARIANT_REVERSE;
}

// ----------------------------------------------------------------
// Function:	FModuleChannel_UT
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel_UT::FModuleChannel_UT(FModuleSequencer_UT* pSequencer)
{
	m_pSequencer = pSequencer;
	m_GusVolume = UT_GUS_VOLUMES[0];
	m_GusPan = UT_NO_VOICE_PAN;
	m_Variant = FModuleSong_UT::SAMPLE_VARIANT_NONE;
}

// ----------------------------------------------------------------
// Function:	ProcessRow
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_UT::ProcessRow(FModuleState* pState, const FModuleNote&)
{
	m_iPattern = pState->GetPattern();
	m_Row = pState->GetRow();
	RunTick(0);
}

// ----------------------------------------------------------------
// Function:	ProcessEffects
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_UT::ProcessEffects(FModuleState* pState)
{
	RunTick(pState->GetTick());
}

// ----------------------------------------------------------------
// Function:	ComputeFinalVolume
// Description:	GUS pans with 16 positions
// ----------------------------------------------------------------
void FModuleChannel_UT::ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const
{
	const int Amplitude = UT_GetAmplitude(m_GusVolume);

	rVolumeL = Amplitude * (15 - m_GusPan) / 15;
	rVolumeR = Amplitude * m_GusPan / 15;
}

// ----------------------------------------------------------------
// Function:	UpdateVoice
// Description:	Voice of a sample without data plays nothing
// ----------------------------------------------------------------
void FModuleChannel_UT::UpdateVoice()
{
	const FModuleSong_UT* pSong = m_pSequencer->GetSong();

	if (m_GusPan == UT_NO_VOICE_PAN)
		m_GusPan = pSong->GetPan(GetChannel());

	if (m_bVoiceRunning)
	{
		const FModuleSong_UT::LSampleVariant Variant = GetVariant();
		const int iSample = pSong->HasSampleVariants() ? int(Variant) : 0;
		const int iInstrument = m_iVoiceSample - 1;

		if (iInstrument < 0 || !IsValidInstrumentSample(iInstrument, iSample))
		{
			StopVoice();
		}
		else if (m_bVoicePositioned)
		{
			// Backwards voice plays the reversed sample from the start counted from the end
			const int32 Length = int32(pSong->GetSampleHeader(m_iVoiceSample).GetLength());
			m_Variant = Variant;
			SetActiveInstrumentSample(iInstrument, iSample);
			SetTrigPosition(UT_IsReverse(Variant) ? FMax(Length - 1 - m_VoiceStart, 0) : m_VoiceStart);
			RetrigVoice();
		}
		else if (Variant != m_Variant && IsPlaying())
		{
			// Effect 5 with C turns the loop off without a start
			m_Variant = Variant;
			SwapActiveInstrumentSample(iInstrument, iSample);
		}

		m_bVoicePositioned = false;
	}
	else
	{
		StopVoice();
	}

	const uint32 GusRate = pSong->GetGusRate();
	const uint32 Rate = (m_GusFrequency & 0xFFFE) * GusRate / 1024;
	if (Rate != m_Rate)
	{
		m_Rate = Rate;
		FlagMixerChange(F_MOD_MIXERCHANGE_PERIOD);
	}

	const int Panning = m_GusPan * 17;
	if (Panning != GetPanning())
		SetPanning(Panning);
}

// ----------------------------------------------------------------
// Function:	RunTick
// Description:	Each part checks the track delay again, since E8x changes it on the row
// ----------------------------------------------------------------
void FModuleChannel_UT::RunTick(const int Tick)
{
	const uint8* pCell = m_pSequencer->GetSong()->GetCell(m_iPattern, m_Row, GetChannel());

	if (Tick == m_Delay)
		ReadCell(pCell);
	if (Tick == m_Delay)
		RunRow(pCell);
	if (Tick == m_Delay)
		StartRowVoice(pCell);
	if (Tick != m_Delay)
		RunSlides(Tick);

	RunEveryTick(Tick, pCell);
}

// ----------------------------------------------------------------
// Function:	ReadCell
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_UT::ReadCell(const uint8* pCell)
{
	m_Param1 = pCell[FModuleSong_UT::CELL_PARAM1];
	m_Param2 = pCell[FModuleSong_UT::CELL_PARAM2];
	m_Effects = pCell[FModuleSong_UT::CELL_EFFECTS];

	const uint8 Note = pCell[FModuleSong_UT::CELL_NOTE];
	if (Note == 0)
		return;

	m_Note = Note;
	if (!HasEffect(EFFECT_TONE_PORTA) && !HasExtended(EXTENDED_NOTE_DELAY))
		FadeVoice();
}

// ----------------------------------------------------------------
// Function:	RunRow
// Description:	Second effect runs before the first, except for 4, 7 and D
// ----------------------------------------------------------------
void FModuleChannel_UT::RunRow(const uint8* pCell)
{
	const FModuleSong_UT* pSong = m_pSequencer->GetSong();
	const uint8 Note = pCell[FModuleSong_UT::CELL_NOTE];
	const uint8 iSample = pCell[FModuleSong_UT::CELL_SAMPLE];
	const uint8 Effect1 = m_Effects >> 4;
	const uint8 Effect2 = m_Effects & 0xF;

	m_NoteCut = 0;
	m_bVibrato = false;
	m_bTremolo = false;
	m_NoteDelay = 0;
	m_Offset = 0;
	m_Arpeggio = 0;

	if (iSample != 0)
	{
		m_iSample = iSample;
		m_Volume = pSong->GetSampleHeader(iSample).m_Volume;
		if (!HasExtended(EXTENDED_NOTE_DELAY))
			m_bVolumeChanged = true;
	}

	// 99 is one offset of both params in units of 4 bytes, 9 one of 1 KB
	if (m_Effects == (EFFECT_SAMPLE_OFFSET << 4 | EFFECT_SAMPLE_OFFSET))
	{
		m_Offset = (uint32(m_Param1) << 8 | m_Param2) << 2;
	}
	else
	{
		if (Effect1 == EFFECT_SAMPLE_OFFSET)
			m_Offset = m_Param1;
		if (Effect2 == EFFECT_SAMPLE_OFFSET)
			m_Offset = m_Param2;
		m_Offset <<= 10;
	}

	if (Note != 0 && !HasEffect(EFFECT_TONE_PORTA) && !HasExtended(EXTENDED_NOTE_DELAY))
	{
		m_Period = GetNotePeriod(Note);
		m_bFrequencyChanged = true;
		StartNote();
	}

	if (m_Effects != 0)
	{
		if (Effect2 == EFFECT_SPECIAL)
			RunRowSpecial(m_Param2);
		if (Effect1 == EFFECT_SPECIAL)
			RunRowSpecial(m_Param1);

		// Volume of a row with a note delay is sent with the note
		if (Effect2 == EFFECT_VOLUME)
		{
			m_Volume = m_Param2;
			if (!(Effect1 == EFFECT_EXTENDED && m_Param1 >> 4 == EXTENDED_NOTE_DELAY))
				m_bVolumeChanged = true;
		}
		if (Effect1 == EFFECT_VOLUME)
		{
			m_Volume = m_Param1;
			if (!(Effect2 == EFFECT_EXTENDED && m_Param2 >> 4 == EXTENDED_NOTE_DELAY))
				m_bVolumeChanged = true;
		}

		if (Effect2 == EFFECT_SPEED)
			m_pSequencer->DoSetSpeed(m_Param2);
		if (Effect1 == EFFECT_SPEED)
			m_pSequencer->DoSetSpeed(m_Param1);
		m_pSequencer->CheckSpeed();

		if (Effect2 == EFFECT_BALANCE)
			m_GusPan = m_Param2 & 0xF;
		if (Effect1 == EFFECT_BALANCE)
			m_GusPan = m_Param1 & 0xF;

		// 1xx and 2xx share their slide
		if (Effect2 == EFFECT_PORTA_UP && m_Param2 != 0)
			m_Slide = uint16(m_Param2 << 4);
		if (Effect1 == EFFECT_PORTA_UP && m_Param1 != 0)
			m_Slide = uint16(m_Param1 << 4);
		if (Effect2 == EFFECT_PORTA_DOWN && m_Param2 != 0)
			m_Slide = uint16(m_Param2 << 4);
		if (Effect1 == EFFECT_PORTA_DOWN && m_Param1 != 0)
			m_Slide = uint16(m_Param1 << 4);

		if (Effect2 == EFFECT_TONE_PORTA)
		{
			if (m_Param2 != 0)
				m_PortaSpeed = uint16(m_Param2 << 4);
			m_bPorta = true;
			if (sint8(Note) > 0)
				m_PortaTarget = GetNotePeriod(Note);
		}
		if (Effect1 == EFFECT_TONE_PORTA)
		{
			if (m_Param1 != 0)
				m_PortaSpeed = uint16(m_Param1 << 4);
			m_bPorta = true;
			if (sint8(Note) > 0)
				m_PortaTarget = GetNotePeriod(Note);
		}

		if (Effect2 == EFFECT_VOLUME_SLIDE && m_Param2 != 0)
			m_VolumeSlide = m_Param2;
		if (Effect1 == EFFECT_VOLUME_SLIDE && m_Param1 != 0)
			m_VolumeSlide = m_Param1;

		// First column wins for 4 and 7
		if (Effect1 == EFFECT_VIBRATO)
		{
			SetWaveParam(m_Vibrato, m_Param1);
			m_bVibrato = true;
		}
		else if (Effect2 == EFFECT_VIBRATO)
		{
			SetWaveParam(m_Vibrato, m_Param2);
			m_bVibrato = true;
		}

		if (Effect1 == EFFECT_TREMOLO)
		{
			SetWaveParam(m_Tremolo, m_Param1);
			m_bTremolo = true;
		}
		else if (Effect2 == EFFECT_TREMOLO)
		{
			SetWaveParam(m_Tremolo, m_Param2);
			m_bTremolo = true;
		}

		if (Effect2 == EFFECT_EXTENDED)
			RunRowExtended(m_Param2, pCell);
		if (Effect1 == EFFECT_EXTENDED)
			RunRowExtended(m_Param1, pCell);

		if (Effect1 == EFFECT_PATTERN_BREAK)
			m_pSequencer->DoPatternBreak(m_Param1);
		if (Effect2 == EFFECT_PATTERN_BREAK)
			m_pSequencer->DoPatternBreak(m_Param2);
	}

	// Effect 0 with a param is an arpeggio, the first column first
	if (Effect1 == EFFECT_ARPEGGIO)
		m_Arpeggio = m_Param1;
	if (m_Arpeggio == 0 && Effect2 == EFFECT_ARPEGGIO)
		m_Arpeggio = m_Param2;
}

// ----------------------------------------------------------------
// Function:	StartRowVoice
// Description:	Note with a note delay starts on the delay tick
// ----------------------------------------------------------------
void FModuleChannel_UT::StartRowVoice(const uint8* pCell)
{
	if (m_NoteDelay != 0)
		return;

	if (m_bFrequencyChanged)
	{
		SetPeriodFrequency(m_Period);
		SendFrequency();
		m_bFrequencyChanged = false;
	}

	if (pCell[FModuleSong_UT::CELL_NOTE] != 0 && m_iSample != 0)
	{
		SetVoiceControl(m_Control);
		SetVoiceVolume(m_Volume);
		m_bVolumeChanged = false;
	}
}

// ----------------------------------------------------------------
// Function:	RunSlides
// Description:	Fine slides run on the tick after the row
// ----------------------------------------------------------------
void FModuleChannel_UT::RunSlides(const int Tick)
{
	if (HasEffect(EFFECT_PORTA_UP) && m_Period > m_Slide + UT_MIN_SLIDE_PERIOD)
	{
		m_Period = uint16(m_Period - m_Slide);
		SetPeriodFrequency(m_Period);
		m_bFrequencyChanged = true;
	}

	if (HasEffect(EFFECT_PORTA_DOWN) && m_Period < UT_MAX_PERIOD)
	{
		m_Period = uint16(m_Period + m_Slide);
		SetPeriodFrequency(m_Period);
		m_bFrequencyChanged = true;
	}

	// Slide stops at the target and at a period equal to it without reaching it
	if (m_bPorta && m_PortaTarget != m_Period)
	{
		const bool bUp = m_PortaTarget > m_Period;
		if (bUp)
			m_Period = uint16(m_Period + m_PortaSpeed);
		else
			m_Period = m_Period > m_PortaSpeed ? uint16(m_Period - m_PortaSpeed) : UT_MIN_SLIDE_PERIOD;

		SetPeriodFrequency(m_Period);
		if (bUp ? m_PortaTarget <= m_Period : m_PortaTarget >= m_Period)
		{
			SetPeriodFrequency(m_PortaTarget);
			m_Period = m_PortaTarget;
			m_bPorta = false;
		}
		m_bFrequencyChanged = true;
	}

	if (HasEffect(EFFECT_VOLUME_SLIDE))
	{
		const int Down = (m_VolumeSlide & 0xF) << 2;
		m_Volume = m_Volume > Down ? uint8(m_Volume - Down) : 0;
		const int Up = (m_VolumeSlide >> 4) << 2;
		m_Volume = 255 - m_Volume > Up ? uint8(m_Volume + Up) : 255;
		m_bVolumeChanged = true;
	}

	if (Tick != m_Delay + 1)
		return;

	if (HasExtended(EXTENDED_FINE_VOLUME_DOWN))
	{
		const int Down = (m_FineVolumeSlide & 0xF) << 2;
		m_Volume = m_Volume >= Down ? uint8(m_Volume - Down) : 0;
		m_bVolumeChanged = true;
	}

	if (HasExtended(EXTENDED_FINE_VOLUME_UP))
	{
		const int Up = (m_FineVolumeSlide >> 4) << 2;
		m_Volume = 255 - m_Volume >= Up ? uint8(m_Volume + Up) : 255;
		m_bVolumeChanged = true;
	}

	// Fine slides take the last slide, without the limits of the row
	if (HasExtended(EXTENDED_FINE_PORTA_UP))
	{
		m_Period = uint16(m_Period - m_Slide);
		SetPeriodFrequency(m_Period);
		m_bFrequencyChanged = true;
	}

	if (HasExtended(EXTENDED_FINE_PORTA_DOWN))
	{
		m_Period = uint16(m_Period + m_Slide);
		SetPeriodFrequency(m_Period);
		m_bFrequencyChanged = true;
	}
}

// ----------------------------------------------------------------
// Function:	RunEveryTick
// Description:	Vibrato and arpeggio set the frequency without the period and a tick without them sets it back
// ----------------------------------------------------------------
void FModuleChannel_UT::RunEveryTick(const int Tick, const uint8* pCell)
{
	if (m_ArpeggioFlag == WAVE_RUNNING)
		m_ArpeggioFlag = WAVE_ENDED;

	if (m_Arpeggio != 0)
	{
		int Note = m_Note;
		if (Tick % 3 == 0)
			Note += m_Arpeggio >> 4;
		else if (Tick % 3 == 1)
			Note += m_Arpeggio & 0xF;

		SetPeriodFrequency(GetNotePeriod(Note));
		m_bFrequencyChanged = true;
		m_ArpeggioFlag = WAVE_RUNNING;
	}

	if (m_VibratoFlag == WAVE_RUNNING)
		m_VibratoFlag = WAVE_ENDED;
	if (m_TremoloFlag == WAVE_RUNNING)
		m_TremoloFlag = WAVE_ENDED;

	if (m_bVibrato)
	{
		const int Index = (m_VibratoPos >> 2) & 0x1F;
		const int16 Delta = int16((int16(UT_SINE[Index] * m_VibratoStrength * (m_Vibrato & 0xF)) >> 7) << 4);
		const uint16 Period = uint16(m_VibratoPos < 0 ? m_Period - Delta : m_Period + Delta);
		m_VibratoPos = sint8(m_VibratoPos + ((m_Vibrato >> 2) & 0x3C));

		if (Period < UT_MAX_PERIOD)
			SetPeriodFrequency(Period);
		m_bFrequencyChanged = true;
		m_VibratoFlag = WAVE_RUNNING;
	}

	if (m_VibratoFlag == WAVE_ENDED || m_ArpeggioFlag == WAVE_ENDED)
	{
		m_VibratoFlag = WAVE_OFF;
		m_ArpeggioFlag = WAVE_OFF;
		m_bFrequencyChanged = true;
		m_VibratoPos = 0;
		SetPeriodFrequency(m_Period);
	}

	if (m_bTremolo)
	{
		const int Index = (m_TremoloPos >> 2) & 0x1F;
		const uint8 Delta = uint8(((UT_SINE[Index] * 2 * (m_Tremolo & 0xF)) >> 6) << 2);
		uint8 Volume = m_Volume;
		if (m_TremoloPos < 0)
			Volume = Volume >= Delta ? uint8(Volume - Delta) : 0;
		else
			Volume = 255 - Volume >= Delta ? uint8(Volume + Delta) : 255;
		m_TremoloPos = sint8(m_TremoloPos + ((m_Tremolo >> 2) & 0x3C));

		SetVoiceVolume(Volume);
		m_TremoloFlag = WAVE_RUNNING;
	}

	if (m_TremoloFlag == WAVE_ENDED)
	{
		m_TremoloFlag = WAVE_OFF;
		m_bVolumeChanged = true;
	}

	// E9x of 0 divides by zero in Ultra Tracker. A note retriggers from the tick after it
	if (HasExtended(EXTENDED_RETRIGGER) && m_Retrigger != 0 && Tick % m_Retrigger == 0 && (pCell[FModuleSong_UT::CELL_NOTE] == 0 || Tick != 0))
	{
		FadeVoice();
		SetVoicePosition(0);
		SetVoiceControl(m_Control);
		m_bVolumeChanged = true;
	}

	if (m_NoteCut != 0 && Tick != 0 && Tick % m_NoteCut == 0)
		SetVoiceVolume(0);

	if (m_NoteDelay != 0 && m_NoteDelay == Tick && m_Note != 0)
	{
		FadeVoice();
		StartNote();
		m_Period = GetNotePeriod(m_Note);
		SetPeriodFrequency(m_Period);
		m_NoteDelay = 0;
		SetVoiceControl(m_Control);
		m_bVolumeChanged = true;
		m_bFrequencyChanged = true;
	}

	if (m_bFrequencyChanged)
	{
		SendFrequency();
		m_bFrequencyChanged = false;
	}

	if (m_bVolumeChanged)
	{
		SetVoiceVolume(m_Volume);
		m_bVolumeChanged = false;
	}
}

// ----------------------------------------------------------------
// Function:	RunRowSpecial
// Description:	5 with a nibble of C plays on to the end of the sample without the loop
// ----------------------------------------------------------------
void FModuleChannel_UT::RunRowSpecial(const uint8 Param)
{
	if (!HasSpecial(Param, SPECIAL_STOP_LOOP))
		return;

	SetVoiceControl(m_pSequencer->GetSong()->GetSampleHeader(m_iSample).m_Bidi & ~CONTROL_LOOP);
}

// ----------------------------------------------------------------
// Function:	RunRowExtended
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_UT::RunRowExtended(const uint8 Param, const uint8* pCell)
{
	const uint8 Value = Param & 0xF;

	switch (Param >> 4)
	{
		case EXTENDED_VIBRATO_STRENGTH:
			m_VibratoStrength = Value;
			break;
		case EXTENDED_FINE_PORTA_UP:
			if (m_Period > (Value << 4) + UT_MIN_SLIDE_PERIOD && Value != 0)
				m_Slide = uint16(Value << 4);
			break;
		case EXTENDED_FINE_PORTA_DOWN:
			if (m_Period < UT_MAX_PERIOD && Value != 0)
				m_Slide = uint16(Value << 4);
			break;
		case EXTENDED_TRACK_DELAY:
			m_Delay = Value;
			break;
		case EXTENDED_RETRIGGER:
			if (Value != 0)
				m_Retrigger = Value;
			break;
		case EXTENDED_FINE_VOLUME_UP:
			if (Value != 0)
				m_FineVolumeSlide = uint8((m_FineVolumeSlide & 0x0F) | Value << 4);
			break;
		case EXTENDED_FINE_VOLUME_DOWN:
			if (Value != 0)
				m_FineVolumeSlide = uint8((m_FineVolumeSlide & 0xF0) | Value);
			break;
		case EXTENDED_NOTE_CUT:
			m_NoteCut = Value;
			break;
		case EXTENDED_NOTE_DELAY:
			if (pCell[FModuleSong_UT::CELL_NOTE] != 0)
				m_NoteDelay = Value;
			break;
		default:
			break;
	}
}

// ----------------------------------------------------------------
// Function:	StartNote
// Description:	16-bit sample takes the offset in bytes with the loop
// ----------------------------------------------------------------
void FModuleChannel_UT::StartNote()
{
	const FModuleSong_UT::LSampleHeader& Header = m_pSequencer->GetSong()->GetSampleHeader(m_iSample);

	m_Control = Header.m_Bidi & (CONTROL_16BIT | CONTROL_LOOP | CONTROL_BIDIRECTIONAL);
	if (m_Control & CONTROL_LOOP && Header.Is16Bit())
		SetVoicePosition(int32(m_Offset / 2));
	else
		SetVoicePosition(int32(m_Offset));

	if ((m_Effects & 0xF) == EFFECT_SPECIAL)
		StartNoteSpecial(m_Param2);
	if (m_Effects >> 4 == EFFECT_SPECIAL)
		StartNoteSpecial(m_Param1);

	m_bPorta = false;
}

// ----------------------------------------------------------------
// Function:	StartNoteSpecial
// Description:	Backwards starts the offset before the end of the sample
// ----------------------------------------------------------------
void FModuleChannel_UT::StartNoteSpecial(const uint8 Param)
{
	if (HasSpecial(Param, SPECIAL_NO_LOOP))
	{
		SetVoicePosition(int32(m_Offset));
		m_Control &= ~CONTROL_LOOP;
	}

	if (HasSpecial(Param, SPECIAL_BACKWARDS))
	{
		const int32 Length = int32(m_pSequencer->GetSong()->GetSampleHeader(m_iSample).GetLength());
		SetVoicePosition(Length - int32(m_Offset));
		m_Control |= CONTROL_BACKWARDS;
	}

	if (HasSpecial(Param, SPECIAL_TOGGLE_BIDI))
		m_Control ^= CONTROL_BIDIRECTIONAL;
}

// ----------------------------------------------------------------
// Function:	HasExtended
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleChannel_UT::HasExtended(const uint8 Command) const
{
	const bool bColumn1 = m_Effects >> 4 == EFFECT_EXTENDED && m_Param1 >> 4 == Command;
	const bool bColumn2 = (m_Effects & 0xF) == EFFECT_EXTENDED && m_Param2 >> 4 == Command;

	return bColumn1 || bColumn2;
}

// ----------------------------------------------------------------
// Function:	GetNotePeriod
// Description:	Return period 0 for notes outside the table to avoid reading past it like Ultra Tracker
// ----------------------------------------------------------------
uint16 FModuleChannel_UT::GetNotePeriod(const int Note) const
{
	if (Note < 1 || Note > FModuleSong_UT::NOTES)
		return 0;

	return m_pSequencer->GetSong()->GetSampleHeader(m_iSample).m_aPeriods[Note - 1];
}

// ----------------------------------------------------------------
// Function:	SetPeriodFrequency
// Description:	Keep the current frequency when the period is zero to avoid division by zero
// ----------------------------------------------------------------
void FModuleChannel_UT::SetPeriodFrequency(const uint16 Period)
{
	if (Period == 0)
		return;

	m_Frequency = int32(UT_PERIOD_SCALE / Period) + m_pSequencer->GetSong()->GetSampleHeader(m_iSample).m_FineTune;
}

// ----------------------------------------------------------------
// Function:	FadeVoice
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_UT::FadeVoice()
{
	if (m_GusVolume != UT_FADE_VOLUME)
	{
		m_GusVolume = UT_FADE_VOLUME;
		FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
	}
}

// ----------------------------------------------------------------
// Function:	SetVoicePosition
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_UT::SetVoicePosition(const int32 Start)
{
	m_VoiceStart = Start;
	m_iVoiceSample = m_iSample;
	m_bVoiceRunning = false;
	m_bVoicePositioned = true;
}

// ----------------------------------------------------------------
// Function:	SetVoiceControl
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_UT::SetVoiceControl(const uint8 Control)
{
	m_VoiceControl = Control;
	m_bVoiceRunning = true;
}

// ----------------------------------------------------------------
// Function:	SetVoiceVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_UT::SetVoiceVolume(const uint8 Volume)
{
	if (m_GusVolume != UT_GUS_VOLUMES[Volume])
	{
		m_GusVolume = UT_GUS_VOLUMES[Volume];
		FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
	}
}

// ----------------------------------------------------------------
// Function:	SendFrequency
// Description:	Driver rounds the frequency control to the GUS rate and writes it without bit 0
// ----------------------------------------------------------------
void FModuleChannel_UT::SendFrequency()
{
	const uint32 GusRate = m_pSequencer->GetSong()->GetGusRate();
	const uint32 Control = ((uint32(m_Frequency) << 9) + (GusRate >> 1)) / GusRate;
	m_GusFrequency = uint16(Control << 1);
}

// ----------------------------------------------------------------
// Function:	GetVariant
// Description:	N/A
// ----------------------------------------------------------------
FModuleSong_UT::LSampleVariant FModuleChannel_UT::GetVariant() const
{
	const uint8 SampleBidi = m_pSequencer->GetSong()->GetSampleHeader(m_iVoiceSample).m_Bidi;
	const bool bLoop = (m_VoiceControl & CONTROL_LOOP) != 0;
	const bool bFlipped = ((m_VoiceControl ^ SampleBidi) & CONTROL_BIDIRECTIONAL) != 0;

	if (m_VoiceControl & CONTROL_BACKWARDS)
	{
		if (!bLoop)
			return FModuleSong_UT::SAMPLE_VARIANT_REVERSE;

		return bFlipped ? FModuleSong_UT::SAMPLE_VARIANT_REVERSE_FLIPPED : FModuleSong_UT::SAMPLE_VARIANT_REVERSE_LOOP;
	}

	if (!bLoop)
		return SampleBidi & CONTROL_LOOP ? FModuleSong_UT::SAMPLE_VARIANT_NO_LOOP : FModuleSong_UT::SAMPLE_VARIANT_NONE;

	return bFlipped ? FModuleSong_UT::SAMPLE_VARIANT_FLIPPED : FModuleSong_UT::SAMPLE_VARIANT_NONE;
}

// ----------------------------------------------------------------
// Function:	SetWaveParam
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_UT::SetWaveParam(uint8& rWave, const uint8 Param)
{
	if (Param & 0x0F)
		rWave = uint8((rWave & 0xF0) + (Param & 0x0F));
	if (Param & 0xF0)
		rWave = uint8((rWave & 0x0F) + (Param & 0xF0));
}
