// ----------------------------------------------------------------
// File: mod_channel_pt.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/audio/mod/replayer/mod_util.h>
#include "mod_channel_pt.h"

// ----------------------------------------------------------------
// Function:	FModuleChannel_PT
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel_PT::FModuleChannel_PT(FModuleSequencer_PT* pSequencer)
{
	m_pSequencer = pSequencer;
}

// ----------------------------------------------------------------
// Function:	RetrigVoice
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::RetrigVoice()
{
	// PT starts a note, E9x and EDx at the sample start moved by 9xx
	if (HasSongFlag(FLAG_PT_SAMPLE_OFFSET))
		SetTrigPosition(m_SampleStart);

	FModuleChannel::RetrigVoice();
}

// ----------------------------------------------------------------
// Function:	ProcessRow
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::ProcessRow(FModuleState* pState, const FModuleNote& Note)
{
	m_Note = Note;

	// PT resets volume and usually period on tick 0 to end vibrato, arpeggio and tremolo
	if (!IsPeriodKept())
		SetPeriodAdd(0);

	SetVolumeAdd(0);

	// If note is delayed, nothing to do
	if (IsNoteDelay())
		return;

	int NotePeriod = 0;

	// Instrument number
	if (m_Note.m_iInstrument != -1)
		HandleNewInstrument();

	// Note number
	if (m_Note.m_NoteNumber != -1 && m_iLastInstrument != -1)
		NotePeriod = HandleNewNote();

	// Reset instrument
	if (m_Note.m_iInstrument != -1)
		ResetInstrument();

	// Effects
	InitEffects(pState, NotePeriod);
}

// ----------------------------------------------------------------
// Function:	ProcessEffects
// Description:	Run effects after tick 0 and on delayed repeats
// ----------------------------------------------------------------
void FModuleChannel_PT::ProcessEffects(FModuleState* pState)
{
	const uint8 Effect = m_Note.m_Effect;
	const uint8 EffectParam = m_Note.m_EffectParam;
	const uint8 EffectParamX = EffectParam >> 4;
	const uint8 EffectParamY = EffectParam & 0xF;

	if (Effect == 0 && EffectParam == 0)
		return;

	const int Tick = pState->GetTick();

	switch (m_Note.m_Effect)
	{
		case EFFECT_ARPEGGIO:
			DoArpeggio(Tick);
			break;

		case EFFECT_PORTA_UP:
			DoPortaUp(EffectParam);
			break;

		case EFFECT_PORTA_DOWN:
			DoPortaDown(EffectParam);
			break;

		case EFFECT_TONE_PORTA:
			UpdateTonePorta();
			break;

		case EFFECT_VIBRATO:
			UpdateVibrato();
			break;

		case EFFECT_VOLSLIDE_TONE_PORTA:
			DoVolumeSlide(EffectParamX, EffectParamY);
			UpdateTonePorta();
			break;

		case EFFECT_VOLSLIDE_VIBRATO:
			DoVolumeSlide(EffectParamX, EffectParamY);
			UpdateVibrato();
			break;

		case EFFECT_TREMOLO:
			UpdateTremolo();
			break;

		case EFFECT_VOLUME_SLIDE:
			DoVolumeSlide(EffectParamX, EffectParamY);
			break;

		case EFFECT_E_COMMANDS:
			switch (EffectParamX)
			{
				// Tick 0 is a pattern delay repeat, where PT applies the fine slides again
				case EFFECT_E_FINE_PORTA_UP:
					if (Tick == 0)
						DoPortaUp(EffectParamY);
					break;

				case EFFECT_E_FINE_PORTA_DOWN:
					if (Tick == 0)
						DoPortaDown(EffectParamY);
					break;

				case EFFECT_E_FINE_VOLSLIDE_UP:
					if (Tick == 0)
						DoVolumeSlide(EffectParamY, 0);
					break;

				case EFFECT_E_FINE_VOLSLIDE_DOWN:
					if (Tick == 0)
						DoVolumeSlide(0, EffectParamY);
					break;

				case EFFECT_E_RETRIG:
					DoRetrig(EffectParamY, Tick);
					break;

				case EFFECT_E_NOTE_CUT:
					DoNoteCut(EffectParamY, Tick);
					break;

				case EFFECT_E_NOTE_DELAY:
					if (EffectParamY > 0)
						DoNoteDelay(pState, EffectParamY);
					break;
			}
			break;

		default:
			// PT sets the period back on the ticks after tick 0 for effects without their own period
			SetPeriodAdd(0);
			break;
	}
}

// ----------------------------------------------------------------
// Function:	ComputeFinalVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const
{
	const int FinalVolume = FClamp(GetVolume() + GetVolumeAdd(), 0, 64) << 6;
	const int FinalPanning = GetPanning();
	const int FinalPanning64 = FinalPanning * 128 / 255 - 64; // Convert 0 - 255 to -64 - 64

	rVolumeL = FinalVolume * (64 - FinalPanning64) >> 6;
	rVolumeR = FinalVolume * (64 + FinalPanning64) >> 6;
}

// ----------------------------------------------------------------
// Function:	ComputeFinalFrequency
// Description:	N/A
// ----------------------------------------------------------------
int FModuleChannel_PT::ComputeFinalFrequency() const
{
	const int Period = ComputeFinalPeriod();

	if (HasSongFlag(FLAG_NTSC_FREQUENCY))
		return 3579545 / Period;
	else
		return 3546895 / Period;
}

// ----------------------------------------------------------------
// Function:	GetReplayerFlags
// Description:	N/A
// ----------------------------------------------------------------
uint32 FModuleChannel_PT::GetReplayerFlags(const LTracker Tracker)
{
	uint32 Flags = 0;
	switch (Tracker)
	{
		case LTracker::PROTRACKER:
		case LTracker::SOUNDTRACKER_26:
		case LTracker::ICETRACKER:
		case LTracker::NOISETRACKER:
		case LTracker::HIS_MASTERS_NOISETRACKER:
		case LTracker::STARTREKKER:
		case LTracker::CHIPTRACKER:
		case LTracker::SOUNDTRACKER:
		case LTracker::OCTALYSER:
		case LTracker::DIGITAL_TRACKER:
		case LTracker::STARTREKKER_8:
			Flags |= FLAG_PORTA_LIMITS | FLAG_PAULA_LIMITS | FLAG_PT_SAMPLE_OFFSET;
			break;
		case LTracker::ULTIMATE_SOUNDTRACKER:
			Flags |= FLAG_PAULA_LIMITS | FLAG_PT_SAMPLE_OFFSET;
			break;
		default:
			break;
	}

	return Flags;
}

// ----------------------------------------------------------------
// Function:	HandleNewInstrument
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::HandleNewInstrument()
{
	m_iLastInstrument = m_Note.m_iInstrument;
	m_SampleStart = 0;

	if (IsValidInstrumentSample(m_iLastInstrument, 0))
		SetActiveInstrumentSample(m_iLastInstrument, 0);
	else
		ClearActiveInstrumentSample();
}

// ----------------------------------------------------------------
// Function:	HandleNewNote
// Description:	N/A
// ----------------------------------------------------------------
int FModuleChannel_PT::HandleNewNote()
{
	// Period & Sample
	const int NotePeriod = ComputeNotePeriod(m_Note.m_NoteNumber, GetFineTune());

	if (!IsTonePortamento())
	{
		// Retrig vibrato wave form
		if (!(m_VibratoControl & 4))
			m_VibratoPosition = 32;

		// Retrig tremolo wave form
		if (!(m_TremoloControl & 4))
			m_TremoloPosition = 32;

		SetPeriod(NotePeriod);

		if (IsValidInstrument(m_iLastInstrument))
			RetrigVoice();
	}

	return NotePeriod;
}

// ----------------------------------------------------------------
// Function:	InitEffects
// Description:	Only on tick 0
// ----------------------------------------------------------------
void FModuleChannel_PT::InitEffects(FModuleState* pState, int NotePeriod)
{
	const uint8 Effect = m_Note.m_Effect;
	const uint8 EffectParam = m_Note.m_EffectParam;
	const uint8 EffectParamX = EffectParam >> 4;
	const uint8 EffectParamY = EffectParam & 0xF;

	if (Effect == 0 && EffectParam == 0)
		return;

	switch (m_Note.m_Effect)
	{
		case EFFECT_TONE_PORTA:
			InitTonePorta(NotePeriod, EffectParam);
			break;

		case EFFECT_VOLSLIDE_TONE_PORTA:
			InitTonePorta(NotePeriod, 0);
			break;

		case EFFECT_VIBRATO:
			InitVibrato(EffectParamX, EffectParamY);
			break;

		case EFFECT_TREMOLO:
			InitTremolo(EffectParamX, EffectParamY);
			break;

		case EFFECT_SET_PANNING:
			if (HasSongFlag(FLAG_ENABLE_PANNING))
				DoSetPanning(EffectParam);
			break;

		case EFFECT_SAMPLE_OFFSET:
			if (HasSongFlag(FLAG_PT_SAMPLE_OFFSET))
				DoProtrackerSampleOffset(int32(EffectParam) << 8);
			else
				DoSampleOffset(int32(EffectParam) << 8);
			break;

		case EFFECT_PATTERN_JUMP:
			m_pSequencer->SetPatternJump(EffectParam);
			break;

		case EFFECT_SET_VOLUME:
			SetVolume(EffectParam);
			break;

		case EFFECT_PATTERN_BREAK:
			m_pSequencer->SetPatternBreak(EffectParamX * 10 + EffectParamY);
			break;

		case EFFECT_E_COMMANDS:
			switch (EffectParamX)
			{
				case EFFECT_E_FINE_PORTA_UP:
					DoPortaUp(EffectParamY);
					break;

				case EFFECT_E_FINE_PORTA_DOWN:
					DoPortaDown(EffectParamY);
					break;

				case EFFECT_E_SET_GLISSANDO_CTRL:
					m_GlissandoControl = EffectParamY;
					break;

				case EFFECT_E_SET_VIBRATO_CTRL:
					m_VibratoControl = EffectParamY;
					break;

				case EFFECT_E_PATTERN_REPEAT:
					DoPatternRepeat(pState, EffectParamY);
					break;

				case EFFECT_E_SET_TREMOLO_CTRL:
					m_TremoloControl = EffectParamY;
					break;

				case EFFECT_E_RETRIG:
					DoRetrig(EffectParamY, 0);
					break;

				case EFFECT_E_FINE_VOLSLIDE_UP:
					DoVolumeSlide(EffectParamY, 0);
					break;

				case EFFECT_E_FINE_VOLSLIDE_DOWN:
					DoVolumeSlide(0, EffectParamY);
					break;

				case EFFECT_E_NOTE_CUT:
					if (EffectParamY == 0)
						SetVolume(0);
					break;

				case EFFECT_E_PATTERN_DELAY:
					m_pSequencer->SetPatternDelay(EffectParamY);
					break;
			}
			break;

		case EFFECT_SET_SPEED:
			// PT ignores F00
			if (EffectParam == 0)
				break;
			if (EffectParam <= 0x1F)
				pState->SetSpeed(EffectParam);
			else
				pState->SetTempo(EffectParam);
			break;
	}
}

// ----------------------------------------------------------------
// Function:	ComputeFinalPeriod
// Description:	N/A
// ----------------------------------------------------------------
int FModuleChannel_PT::ComputeFinalPeriod() const
{
	// Paula limits pitch effects to period 113 but still plays notes above B-3 from other trackers
	if (HasSongFlag(FLAG_PAULA_LIMITS) && GetPeriod() >= FModuleUtil::MOD_PERIOD_TABLE[GetFineTune()][NOTE_PT_MAX])
		return FMax(GetPeriod() + GetPeriodAdd(), PORTA_PERIOD_MIN);

	return FMax(1, GetPeriod() + GetPeriodAdd());
}

// ----------------------------------------------------------------
// Function:	ComputeNotePeriod
// Description:	N/A
// ----------------------------------------------------------------
int FModuleChannel_PT::ComputeNotePeriod(int Note, int FineTune) const
{
	return FModuleUtil::MOD_PERIOD_TABLE[FineTune][Note];
}

// ----------------------------------------------------------------
// Function:	ComputeArpeggioPeriod
// Description:	N/A
// ----------------------------------------------------------------
int FModuleChannel_PT::ComputeArpeggioPeriod(int nNotes) const
{
	const int16* aPeriods = FModuleUtil::MOD_PERIOD_TABLE[GetFineTune()];
	const int nPeriods = FModuleUtil::MOD_PERIOD_NOTES;

	int iNote = 0;
	while (iNote < nPeriods - 1 && GetPeriod() < aPeriods[iNote])
		iNote++;

	return aPeriods[FMin(iNote + nNotes, nPeriods - 1)];
}

// ----------------------------------------------------------------
// Function:	ResetInstrument
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::ResetInstrument()
{
	SetVolumeAdd(0);

	if (GetActiveSample())
		SetVolume(GetActiveSample()->m_Volume);

	if (!IsValidInstrument(m_iLastInstrument))
		StopVoice();
}

// ----------------------------------------------------------------
// Function:	RaisePeriod
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::RaisePeriod(int Delta)
{
	F_ASSERT(Delta >= 0);
	SetPeriod(GetPeriod() + Delta);
}

// ----------------------------------------------------------------
// Function:	LowerPeriod
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::LowerPeriod(int Delta)
{
	F_ASSERT(Delta >= 0);
	SetPeriod(FMax(1, GetPeriod() - Delta));
}

// ----------------------------------------------------------------
// Function:	DoVolumeSlide
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::DoVolumeSlide(int UpSpeed, int DownSpeed)
{
	if (UpSpeed)
		SetVolume(GetVolume() + UpSpeed);
	else
		SetVolume(GetVolume() - DownSpeed);
}

// ----------------------------------------------------------------
// Function:	DoPortaUp
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::DoPortaUp(int Speed)
{
	SetPeriodAdd(0);

	if (GetPeriod() == 0)
		return;

	if (HasSongFlag(FLAG_PORTA_LIMITS) && GetPeriod() >= PORTA_PERIOD_MIN)
		SetPeriod(FMax(GetPeriod() - Speed, PORTA_PERIOD_MIN));
	else
		LowerPeriod(Speed);
}

// ----------------------------------------------------------------
// Function:	DoPortaDown
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::DoPortaDown(int Speed)
{
	SetPeriodAdd(0);

	if (GetPeriod() == 0)
		return;

	// PT stops at C-1 but a note below it from another tracker slides on
	if (HasSongFlag(FLAG_PORTA_LIMITS) && GetPeriod() <= PORTA_PERIOD_MAX)
		SetPeriod(FMin(GetPeriod() + Speed, PORTA_PERIOD_MAX));
	else
		RaisePeriod(Speed);
}

// ----------------------------------------------------------------
// Function:	InitTonePorta
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::InitTonePorta(int NotePeriod, uint8 Speed)
{
	if (NotePeriod)
		m_TonePortaPeriod = NotePeriod;

	if (Speed)
		m_TonePortaSpeed = Speed;
}

// ----------------------------------------------------------------
// Function:	UpdateTonePorta
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::UpdateTonePorta()
{
	if (m_TonePortaPeriod == 0)
		return;

	if (GetPeriod() < m_TonePortaPeriod)
	{
		RaisePeriod(m_TonePortaSpeed);

		if (GetPeriod() < m_TonePortaPeriod)
			return;
	}
	else
	{
		LowerPeriod(m_TonePortaSpeed);

		if (GetPeriod() > m_TonePortaPeriod)
			return;
	}

	// PT forgets the target once it is reached, so a later 3xx without a note does nothing
	SetPeriod(m_TonePortaPeriod);
	m_TonePortaPeriod = 0;
}

// ----------------------------------------------------------------
// Function:	DoRetrig
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::DoRetrig(int Interval, int Tick)
{
	if (Interval > 0 && Tick % Interval == 0 && (Tick > 0 || m_Note.m_NoteNumber == -1))
	{
		SetPeriodAdd(0);
		RetrigVoice();
	}
}

// ----------------------------------------------------------------
// Function:	DoNoteCut
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::DoNoteCut(int Delay, int CurrentTick)
{
	if (CurrentTick == Delay)
		SetVolume(0);
}

// ----------------------------------------------------------------
// Function:	DoNoteDelay
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::DoNoteDelay(FModuleState* pState, int Delay)
{
	if (pState->GetTick() == Delay)
	{
		m_Note.m_Effect = 0;
		m_Note.m_EffectParam = 0;
		ProcessRow(pState, m_Note);
	}
}

// ----------------------------------------------------------------
// Function:	DoArpeggio
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::DoArpeggio(int Tick)
{
	if (!GetActiveSample())
		return;

	const int Note0 = m_Note.GetEffectParamX();
	const int Note1 = m_Note.GetEffectParamY();

	switch (Tick % 3)
	{
		case 0:
			SetPeriodAdd(0);
			break;

		case 1:
			SetPeriodAdd(ComputeArpeggioPeriod(Note0) - GetPeriod());
			break;

		case 2:
			SetPeriodAdd(ComputeArpeggioPeriod(Note1) - GetPeriod());
			break;
	}
}

// ----------------------------------------------------------------
// Function:	InitVibrato
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::InitVibrato(uint8 Speed, uint8 Depth)
{
	if (Speed)
		m_VibratoSpeed = Speed;

	if (Depth)
		m_VibratoDepth = Depth;
}

// ----------------------------------------------------------------
// Function:	UpdateVibrato
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::UpdateVibrato()
{
	// PT scales the magnitude of the wave and applies the sign afterwards
	const bool bNegative = m_VibratoPosition < 32;
	int Vibrato;
	switch (m_VibratoControl & 3)
	{
		case 0: // Sine
			Vibrato = FModuleUtil::MOD_VIBRATO_SINE_TABLE[m_VibratoPosition & 31];
			break;

		case 1: // Ramp down
			Vibrato = (m_VibratoPosition & 31) << 3;
			if (bNegative)
				Vibrato = 255 - Vibrato;
			break;

		default: // Square
			Vibrato = 255;
			break;
	}

	Vibrato = Vibrato * m_VibratoDepth >> 7;
	SetPeriodAdd(bNegative ? -Vibrato : Vibrato);

	m_VibratoPosition = (m_VibratoPosition + m_VibratoSpeed) & 63;
}

// ----------------------------------------------------------------
// Function:	InitTremolo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::InitTremolo(uint8 Speed, uint8 Depth)
{
	if (Speed)
		m_TremoloSpeed = Speed;

	if (Depth)
		m_TremoloDepth = Depth;
}

// ----------------------------------------------------------------
// Function:	UpdateTremolo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::UpdateTremolo()
{
	// PT scales the magnitude of the wave and applies the sign afterwards
	const bool bNegative = m_TremoloPosition < 32;
	int Tremolo;
	switch (m_TremoloControl & 3)
	{
		case 0: // Sine
			Tremolo = FModuleUtil::MOD_VIBRATO_SINE_TABLE[m_TremoloPosition & 31];
			break;

		case 1: // Ramp down
			// PT flips the ramp from the vibrato position, which is a bug that is not emulated
			Tremolo = (m_TremoloPosition & 31) << 3;
			if (bNegative)
				Tremolo = 255 - Tremolo;
			break;

		default: // Square
			Tremolo = 255;
			break;
	}

	Tremolo = Tremolo * m_TremoloDepth >> 6;
	SetVolumeAdd(bNegative ? -Tremolo : Tremolo);

	m_TremoloPosition = (m_TremoloPosition + m_TremoloSpeed) & 63;
}

// ----------------------------------------------------------------
// Function:	DoSetPanning
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::DoSetPanning(uint8 Param)
{
	if (HasSongFlag(FLAG_FULL_PANNING))
		SetPanning(Param);
	else if (Param == PANNING_SURROUND)
		SetPanning(128);
	else
		SetPanning(FMin(int(Param), 0x80) * 255 >> 7);
}

// ----------------------------------------------------------------
// Function:	DoSampleOffset
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::DoSampleOffset(int SampleOffset)
{
	if (GetActiveSample() == nullptr || m_Note.m_NoteNumber == -1)
		return;

	if (SampleOffset)
		m_SampleOffset = SampleOffset;

	// Stop if >= Loop End
	if (GetActiveSample()->m_LoopMode != FModuleWaveform::LLoopMode::NONE)
	{
		if (m_SampleOffset >= GetActiveSample()->m_LoopEnd)
		{
			StopVoice();
			return;
		}
	}

	// Stop if >= Data Length
	if (m_SampleOffset >= GetActiveSample()->m_nSamples)
	{
		StopVoice();
		return;
	}

	SetTrigPosition(m_SampleOffset);
}

// ----------------------------------------------------------------
// Function:	DoProtrackerSampleOffset
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::DoProtrackerSampleOffset(int SampleOffset)
{
	if (GetActiveSample() == nullptr)
		return;

	if (SampleOffset)
		m_SampleOffset = SampleOffset;

	if (m_Note.m_NoteNumber == -1)
	{
		AddSampleOffset();
		return;
	}

	if (!AddSampleOffset())
	{
		StopVoice();
		return;
	}

	// PT reapplies the offset after triggering and doubles it for the next start
	SetTrigPosition(m_SampleStart);
	AddSampleOffset();
}

// ----------------------------------------------------------------
// Function:	AddSampleOffset
// Description:	Move the sample start by the offset if it stays before loop end or data length
// ----------------------------------------------------------------
bool FModuleChannel_PT::AddSampleOffset()
{
	const FModuleSample* pSample = GetActiveSample();
	const int32 End = pSample->m_LoopMode != FModuleWaveform::LLoopMode::NONE ? pSample->m_LoopEnd : pSample->m_nSamples;
	if (m_SampleStart + m_SampleOffset >= End)
		return false;

	m_SampleStart += m_SampleOffset;

	return true;
}

// ----------------------------------------------------------------
// Function:	DoPatternRepeat
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::DoPatternRepeat(FModuleState* pState, int Count)
{
	if (Count == 0)
	{
		// Set start position
		m_PatternRepeatStart = pState->GetRow();
	}
	else
	{
		// Set repeat count
		if (m_PatternRepeatCount == -1)
			m_PatternRepeatCount = Count;

		// Jump back
		if (m_PatternRepeatCount > 0)
			m_pSequencer->SetPatternRepeatPos(m_PatternRepeatStart);

		// Start stays set after the loop ends as in PT
		--m_PatternRepeatCount;
	}
}

// ----------------------------------------------------------------
// Function:	IsTonePortamento
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleChannel_PT::IsTonePortamento() const
{
	const int c = m_Note.m_Effect;

	return c == EFFECT_TONE_PORTA || c == EFFECT_VOLSLIDE_TONE_PORTA;
}

// ----------------------------------------------------------------
// Function:	IsNoteDelay
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleChannel_PT::IsNoteDelay() const
{
	return m_Note.m_Effect == EFFECT_E_COMMANDS && m_Note.GetEffectParamX() == EFFECT_E_NOTE_DELAY && m_Note.GetEffectParamY() > 0;
}

// ----------------------------------------------------------------
// Function:	IsPeriodKept
// Description:	Returns true if the previous period carries over to tick 0
// ----------------------------------------------------------------
bool FModuleChannel_PT::IsPeriodKept() const
{
	if (IsNoteDelay())
		return true;
	if (m_Note.m_NoteNumber != -1)
		return false;

	switch (m_Note.m_Effect)
	{
		case EFFECT_SAMPLE_OFFSET:
		case EFFECT_PATTERN_JUMP:
		case EFFECT_SET_VOLUME:
		case EFFECT_PATTERN_BREAK:
		case EFFECT_E_COMMANDS:
		case EFFECT_SET_SPEED:
			return true;
	}

	return false;
}

// ----------------------------------------------------------------
// Function:	GetFineTune
// Description:	N/A
// ----------------------------------------------------------------
int32 FModuleChannel_PT::GetFineTune() const
{
	// Set Finetune Command
	if (m_Note.m_Effect == EFFECT_E_COMMANDS && m_Note.GetEffectParamX() == EFFECT_E_SET_FINETUNE)
		return m_Note.GetEffectParamY();
	else if (GetActiveSample() != nullptr)
		return GetActiveSample()->m_FineTune;

	return 0; // ?
}
