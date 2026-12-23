// ----------------------------------------------------------------
// File: mod_channel_pt.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/audio/mod/replayer/mod_util.h>
#include "mod_channel_pt.h"

// Amiga plays period 0 as the longest period
constexpr int PAULA_PERIOD_ZERO = 65536;

// Garbage periods after the Protracker period table
constexpr int16 PT_ARPEGGIO_OVERFLOW[] = {
	774, 1800, 2314, 3087, 4113, 4627, 5400, 6426, 6940, 7713, 8739, 9253, 24625, 12851, 13365
};

// EFx counter steps for each speed
constexpr uint8 PT_INVERT_LOOP_STEPS[16] = {
	0, 5, 6, 7, 8, 10, 11, 13, 16, 19, 22, 26, 32, 43, 64, 128
};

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
	// Play loop after the sample end when deferred
	const FModuleSample* pActiveSample = GetActiveSample();
	const bool bLoopDeferred = IsLoopDeferred(pActiveSample);
	SetTrigDeferLoop(bLoopDeferred);

	// Start at the 9xx sample offset
	if (HasSongFlag(FLAG_SAMPLE_OFFSET_ADD))
		SetTrigSampleStart();

	ClearPeriodOverride();

	m_bNoteTriggered = true;

	FModuleChannel::RetrigVoice();
}

// ----------------------------------------------------------------
// Function:	ApplyMixerChanges
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::ApplyMixerChanges(FModuleFrame& rFrame)
{
	// Add invert sample data events
	for (const LSampleInversion& Inversion : m_SampleInversions)
		rFrame.m_Events.PushBack(FModuleEvent(FModuleEvent::INVERT_SAMPLE_DATA, uint8(GetChannel()), uint16(GetVirtualChannel()), Inversion.m_iSample, Inversion.m_Position));

	m_SampleInversions.Clear();

	// Apply super class mixer changes
	FModuleChannel::ApplyMixerChanges(rFrame);
}

// ----------------------------------------------------------------
// Function:	ProcessRow
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::ProcessRow(FModuleState* pState, const FModuleNote& Note)
{
	m_Note = Note;
	m_NoteDelayTick = 0;

	// PT resets volume and usually period on tick 0 to end vibrato, arpeggio and tremolo
	if (!IsPeriodKept())
	{
		SetPeriodAdd(0);
		ClearPeriodOverride();
	}

	// Octalyser keeps the tremolo volume until the volume changes
	if (!IsSavedBy(LTracker::OCTALYSER))
		SetVolumeAdd(0);

	// Delayed note waits for the delay tick
	if (IsNoteDelay())
	{
		// PT keeps the old period until the next write
		const bool bDelayPeriod = HasSongFlag(FLAG_PT_NOTE_DELAY_PERIOD) && m_Note.m_NoteNumber != -1;
		if (bDelayPeriod && m_PeriodOverride == 0 && GetPeriod() > 0)
			m_PeriodOverride = ComputeFinalPeriod();

		// PT loads the instrument on tick 0 while the old sample keeps playing
		if (HasSongFlag(FLAG_PT_NOTE_DELAY_INSTRUMENT) && m_Note.m_iInstrument != -1)
		{
			HandleNewInstrument();
			ResetInstrument(false);
		}

		if (bDelayPeriod)
			SetPeriod(ComputeNotePeriod(m_Note.m_NoteNumber, GetFineTune()));

		return;
	}

	int NotePeriod = 0;

	// Instrument number
	const bool bLoadInstrument = m_Note.m_iInstrument != -1 && (pState->GetTick() == 0 || !HasSongFlag(FLAG_PT_NOTE_DELAY_INSTRUMENT));
	if (bLoadInstrument)
		HandleNewInstrument();

	// Apply E5x finetune after the instrument and before the note period
	if (m_Note.m_Effect == EFFECT_E_COMMANDS && m_Note.GetEffectParamX() == EFFECT_E_SET_FINETUNE)
		m_FineTune = m_Note.GetEffectParamY();

	// Note number
	bool bTrigger = false;
	if (m_Note.m_NoteNumber != -1 && (m_iLastInstrument != -1 || HasSongFlag(FLAG_NOTE_WITHOUT_INSTRUMENT)))
	{
		// Note after tick 0 is a delayed note
		NotePeriod = HandleNewNote(pState->GetTick() > 0);
		bTrigger = !IsTonePortamento();
	}

	// Reset instrument
	if (bLoadInstrument)
		ResetInstrument(bTrigger);

	// Effects
	InitEffects(pState, NotePeriod);
}

// ----------------------------------------------------------------
// Function:	ProcessEffects
// Description:	Run effects after tick 0 and on delayed repeats
// ----------------------------------------------------------------
void FModuleChannel_PT::ProcessEffects(FModuleState* pState)
{
	const int Tick = pState->GetTick();
	const uint8 Effect = m_Note.m_Effect;
	const uint8 EffectParam = m_Note.m_EffectParam;
	const uint8 EffectParamX = EffectParam >> 4;
	const uint8 EffectParamY = EffectParam & 0xF;

	UpdateInvertLoop();

	// Trigger again when the row repeats
	if (HasSongFlag(FLAG_PT_PATTERN_DELAY_RETRIG) && m_NoteDelayTick > 0 && pState->GetTick() == m_NoteDelayTick)
	{
		SetPeriodAdd(0);
		RetrigVoice();
	}

	// Octalyser resets the period on these ticks
	if (IsSavedBy(LTracker::OCTALYSER) && Effect != EFFECT_TONE_PORTA && Effect != EFFECT_VOLSLIDE_TONE_PORTA && Effect != EFFECT_E_COMMANDS)
	{
		ClearPeriodOverride();
		SetPeriodAdd(0);
	}

	if (Effect == 0 && EffectParam == 0)
		return;

	if (Effect != EFFECT_E_COMMANDS)
		ClearPeriodOverride();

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
			InitTonePorta(0, EffectParam);
			UpdateTonePorta();
			break;

		case EFFECT_VIBRATO:
			InitVibrato(EffectParamX, EffectParamY);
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
			InitTremolo(EffectParamX, EffectParamY);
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

				case EFFECT_E_INVERT_LOOP:
					if (Tick == 0)
						DoInvertLoop(EffectParamY);
					break;
			}
			break;

		default:
			if (!IsSavedBy(LTracker::CHIPTRACKER))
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
			Flags |= FLAG_PORTA_LIMITS | FLAG_PAULA_LIMITS | FLAG_SAMPLE_OFFSET_ADD;
			Flags |= FLAG_TONE_PORTA_DIRECTION | FLAG_NOTE_WITHOUT_INSTRUMENT;
			Flags |= FLAG_PT_PATTERN_DELAY_BREAK | FLAG_PT_PATTERN_DELAY_RETRIG | FLAG_PT_FINETUNE;
			Flags |= FLAG_PT_NOTE_DELAY_INSTRUMENT | FLAG_PT_NOTE_DELAY_PERIOD;
			Flags |= FLAG_SAMPLE_SWAP | FLAG_PT_INVERT_LOOP | FLAG_DEFERRED_LOOP;
			Flags |= FLAG_PT_TREMOLO_RAMP_VIBRATO | FLAG_PT_GLISSANDO;
			Flags |= FLAG_PORTA_WRAP;
			Flags |= FLAG_TONE_PORTA_TICK_SPEED | FLAG_VIBRATO_TICK_PARAM;
			break;
		case LTracker::SOUNDTRACKER_26:
		case LTracker::ICETRACKER:
			Flags |= FLAG_PORTA_LIMITS | FLAG_PAULA_LIMITS | FLAG_SAMPLE_OFFSET_ADD;
			Flags |= FLAG_TONE_PORTA_DIRECTION | FLAG_NOTE_WITHOUT_INSTRUMENT | FLAG_SAMPLE_SWAP;
			Flags |= FLAG_DEFERRED_LOOP | FLAG_PORTA_WRAP;
			Flags |= FLAG_TONE_PORTA_TICK_SPEED | FLAG_VIBRATO_TICK_PARAM;
			break;
		case LTracker::NOISETRACKER:
		case LTracker::HIS_MASTERS_NOISETRACKER:
		case LTracker::STARTREKKER:
			Flags |= FLAG_PORTA_LIMITS | FLAG_PAULA_LIMITS | FLAG_SAMPLE_OFFSET_ADD;
			Flags |= FLAG_TONE_PORTA_DIRECTION | FLAG_SAMPLE_SWAP | FLAG_DEFERRED_LOOP;
			Flags |= FLAG_TONE_PORTA_TICK_SPEED | FLAG_VIBRATO_TICK_PARAM;
			break;
		case LTracker::CHIPTRACKER:
			Flags |= FLAG_PAULA_LIMITS | FLAG_TONE_PORTA_DIRECTION;
			Flags |= FLAG_NOTE_WITHOUT_INSTRUMENT | FLAG_SAMPLE_SWAP | FLAG_DEFERRED_LOOP_ALL;
			Flags |= FLAG_TONE_PORTA_TICK_SPEED | FLAG_VIBRATO_TICK_PARAM;
			break;
		case LTracker::SOUNDTRACKER:
			Flags |= FLAG_PORTA_LIMITS | FLAG_PAULA_LIMITS | FLAG_SAMPLE_OFFSET_ADD;
			Flags |= FLAG_ST_SAMPLE_SWAP_LOOP_END;
			break;
		case LTracker::OCTALYSER:
			Flags |= FLAG_PORTA_LIMITS | FLAG_TONE_PORTA_DIRECTION | FLAG_NOTE_WITHOUT_INSTRUMENT;
			Flags |= FLAG_PT_PATTERN_DELAY_RETRIG | FLAG_PT_FINETUNE | FLAG_PT_NOTE_DELAY_INSTRUMENT;
			Flags |= FLAG_PT_NOTE_DELAY_PERIOD | FLAG_PT_GLISSANDO;
			Flags |= FLAG_TONE_PORTA_TICK_SPEED | FLAG_VIBRATO_TICK_PARAM;
			break;
		case LTracker::DIGITAL_TRACKER:
			Flags |= FLAG_PT_PATTERN_DELAY_BREAK | FLAG_PT_PATTERN_DELAY_RETRIG | FLAG_PT_FINETUNE;
			Flags |= FLAG_PT_NOTE_DELAY_PERIOD | FLAG_PT_INVERT_LOOP | FLAG_DEFERRED_LOOP;
			Flags |= FLAG_PT_TREMOLO_RAMP_VIBRATO | FLAG_PT_GLISSANDO;
			break;
		case LTracker::UNKNOWN:
			Flags |= FLAG_PT_PATTERN_DELAY_BREAK | FLAG_PT_PATTERN_DELAY_RETRIG | FLAG_PT_TREMOLO_RAMP_VIBRATO;
			Flags |= FLAG_PT_GLISSANDO | FLAG_VIBRATO_TICK_PARAM;
			break;
		case LTracker::ULTIMATE_SOUNDTRACKER:
			Flags |= FLAG_PAULA_LIMITS | FLAG_SAMPLE_OFFSET_ADD | FLAG_ST_SAMPLE_SWAP_LOOP_END;
			break;
		case LTracker::STARTREKKER_8:
			Flags |= FLAG_SAMPLE_OFFSET_ADD | FLAG_DEFERRED_LOOP_ALL;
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

	// Update finetune
	const FModuleSample* pInstrumentSample = GetSampleSafe(m_iLastInstrument);
	m_FineTune = pInstrumentSample != nullptr ? pInstrumentSample->m_FineTune : 0;

	// EFx only inverts looped samples
	const FModuleSample* pActiveSample = GetActiveSample();
	if (pActiveSample != nullptr && pActiveSample->m_LoopMode != FModuleWaveform::LLoopMode::NONE)
	{
		m_iInvertSample = m_iLastInstrument;
		m_InvertPosition = pActiveSample->m_LoopStart;
	}
	else
	{
		m_iInvertSample = -1;
	}
}

// ----------------------------------------------------------------
// Function:	HandleNewNote
// Description:	N/A
// ----------------------------------------------------------------
int FModuleChannel_PT::HandleNewNote(bool bDelayed)
{
	// Period & Sample
	const int NotePeriod = ComputeNotePeriod(m_Note.m_NoteNumber, GetFineTune());
	m_ArpeggioNote = m_Note.m_NoteNumber;

	if (!IsTonePortamento())
	{
		// PT keeps the vibrato and tremolo positions for a delayed note
		const bool bRetrigWaveforms = !bDelayed || !IsSavedBy(LTracker::PROTRACKER);

		// Retrig vibrato wave form
		if (bRetrigWaveforms && !(m_VibratoControl & 4))
			m_VibratoPosition = 32;

		// Retrig tremolo wave form
		if (bRetrigWaveforms && !(m_TremoloControl & 4))
			m_TremoloPosition = 32;

		SetPeriod(NotePeriod);

		// Empty sample also counts as a triggered note
		m_bNoteTriggered = true;

		if (IsValidInstrument(m_iLastInstrument))
		{
			RetrigVoice();

			// Delayed note ignores the offset in Octalyser
			if (IsSavedBy(LTracker::OCTALYSER) && !bDelayed)
				SetTrigPosition(m_SampleStart);
		}
		else if ((HasSongFlag(FLAG_SAMPLE_SWAP) || IsSavedBy(LTracker::OCTALYSER)) && m_iLastInstrument != -1)
		{
			StopVoice();
		}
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
			InitTonePorta(NotePeriod, HasSongFlag(FLAG_TONE_PORTA_TICK_SPEED) ? 0 : EffectParam);
			break;

		case EFFECT_VOLSLIDE_TONE_PORTA:
			// Octalyser plays the note without a slide
			if (!IsSavedBy(LTracker::OCTALYSER))
				InitTonePorta(NotePeriod, 0);
			break;

		case EFFECT_VIBRATO:
			if (!HasSongFlag(FLAG_VIBRATO_TICK_PARAM))
				InitVibrato(EffectParamX, EffectParamY);
			break;

		case EFFECT_TREMOLO:
			if (!HasSongFlag(FLAG_VIBRATO_TICK_PARAM))
				InitTremolo(EffectParamX, EffectParamY);
			break;

		case EFFECT_SET_PANNING:
			if (HasSongFlag(FLAG_ENABLE_PANNING))
				DoSetPanning(EffectParam);
			break;

		case EFFECT_SAMPLE_OFFSET:
			if (HasSongFlag(FLAG_SAMPLE_OFFSET_ADD))
				DoSampleOffsetAdd(int32(EffectParam) << 8);
			else if (IsSavedBy(LTracker::OCTALYSER))
				DoOctalyserSampleOffset(int32(EffectParam) << 8);
			else
				DoSampleOffset(int32(EffectParam) << 8);
			break;

		case EFFECT_PATTERN_JUMP:
			m_pSequencer->SetPatternJump(EffectParam);
			break;

		case EFFECT_SET_VOLUME:
			SetVolume(EffectParam);
			SetVolumeAdd(0);
			break;

		case EFFECT_PATTERN_BREAK:
		{
			// Row above 63 goes to row 0
			const int Row = EffectParamX * 10 + EffectParamY;
			m_pSequencer->SetPatternBreak(Row <= 63 ? Row : 0);
			break;
		}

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
					// Octalyser shares the loop between the channels
					if (IsSavedBy(LTracker::OCTALYSER))
						m_pSequencer->DoSharedPatternLoop(EffectParamY);
					else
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

				case EFFECT_E_INVERT_LOOP:
					DoInvertLoop(EffectParamY);
					break;
			}
			break;

		case EFFECT_SET_SPEED:
			// PT ignores F00
			if (EffectParam == 0)
				break;
			if (EffectParam <= 0x1F)
				pState->SetSpeed(EffectParam);
			else if (IsSavedBy(LTracker::PROTRACKER))
				pState->SetNextTempo(EffectParam);	// PT changes the tempo on the next tick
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
	if (m_PeriodOverride > 0)
		return m_PeriodOverride;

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
	// ChipTracker plays period 0 above B-3
	if (IsSavedBy(LTracker::CHIPTRACKER) && Note > NOTE_PT_MAX)
		return PAULA_PERIOD_ZERO;

	if (IsSavedBy(LTracker::PROTRACKER))
		Note = FMax(Note, NOTE_PT_MIN);

	return FModuleUtil::MOD_PERIOD_TABLE[FineTune][Note];
}

// ----------------------------------------------------------------
// Function:	ComputeArpeggioPeriod
// Description:	N/A
// ----------------------------------------------------------------
int FModuleChannel_PT::ComputeArpeggioPeriod(int nNotes) const
{
	const int FineTune = GetFineTune();
	const int nPeriods = FModuleUtil::MOD_PERIOD_NOTES;
	const int nNotesPT = NOTE_PT_MAX - NOTE_PT_MIN + 1;
	const int16* aPeriods = FModuleUtil::MOD_PERIOD_TABLE[FineTune];

	if (IsSavedBy(LTracker::PROTRACKER))
	{
		// Negative 16 bit period matches no note
		if (int16(GetPeriod()) < 0)
			return GetPeriod();

		// Arpeggio past B-3 reads into the next finetune
		int iNotePT = 0;
		while (iNotePT < nNotesPT && GetPeriod() < aPeriods[NOTE_PT_MIN + iNotePT])
			iNotePT++;

		const int iStep = iNotePT + nNotes;
		if (iStep < nNotesPT)
			return aPeriods[NOTE_PT_MIN + iStep];
		else if (iStep == nNotesPT)
			return PAULA_PERIOD_ZERO;
		else if (FineTune < 15)
			return FModuleUtil::MOD_PERIOD_TABLE[FineTune + 1][NOTE_PT_MIN + iStep - nNotesPT - 1];

		return PT_ARPEGGIO_OVERFLOW[iStep - nNotesPT - 1];
	}
	else if (IsSavedBy(LTracker::OCTALYSER))
	{
		// Octalyser reads one note too far for each finetune
		const int iLast = 16 * nNotesPT - 1;
		const auto GetTablePeriod = [&](int i) { return int(FModuleUtil::MOD_PERIOD_TABLE[i / nNotesPT][NOTE_PT_MIN + i % nNotesPT]); };

		int iNoteOT = FineTune * (nNotesPT + 1);
		while (iNoteOT < iLast && GetPeriod() < GetTablePeriod(iNoteOT))
			iNoteOT++;

		return GetTablePeriod(FMin(iNoteOT + nNotes, iLast));
	}
	else
	{
		int iNote = 0;
		while (iNote < nPeriods - 1 && GetPeriod() < aPeriods[iNote])
			iNote++;

		return aPeriods[FMin(iNote + nNotes, nPeriods - 1)];
	}
}

// ----------------------------------------------------------------
// Function:	ResetInstrument
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::ResetInstrument(bool bTrigger)
{
	SetVolumeAdd(0);

	const FModuleSample* pSample = GetSampleSafe(m_iLastInstrument);
	if (pSample != nullptr)
		SetVolume(pSample->m_Volume);

	if (!bTrigger && HasSongFlag(FLAG_SAMPLE_SWAP | FLAG_ST_SAMPLE_SWAP_LOOP_END))
		SwapSample();
	else if (!IsValidInstrument(m_iLastInstrument) && (bTrigger || !IsSavedBy(LTracker::OCTALYSER)))
		StopVoice();
}

// ----------------------------------------------------------------
// Function:	SwapSample
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::SwapSample()
{
	if (m_bNoteTriggered)
	{
		const FModuleSample* pSample = GetActiveSample();
		if (HasSongFlag(FLAG_SAMPLE_SWAP) || pSample == nullptr || pSample->m_LoopMode == FModuleWaveform::LLoopMode::NONE)
			QueueSampleSwap();
	}
}

// ----------------------------------------------------------------
// Function:	ClearPeriodOverride
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::ClearPeriodOverride()
{
	if (m_PeriodOverride > 0)
	{
		m_PeriodOverride = 0;
		FlagMixerChange(F_MOD_MIXERCHANGE_PERIOD);
	}
}

// ----------------------------------------------------------------
// Function:	SetPortaPeriod
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::SetPortaPeriod(int Period)
{
	SetPeriod(Period);
	SetPeriodAdd((Period & 0xFFF) - Period);
}

// ----------------------------------------------------------------
// Function:	DoVolumeSlide
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::DoVolumeSlide(int UpSpeed, int DownSpeed)
{
	SetVolumeAdd(0);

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
	ClearPeriodOverride();

	if (GetPeriod() == 0)
		return;

	if (HasSongFlag(FLAG_PORTA_WRAP))
	{
		const int Period = (GetPeriod() - Speed) & 0xFFFF;
		SetPortaPeriod((Period & 0xF000) | FMax(Period & 0xFFF, PORTA_PERIOD_MIN));
	}
	else if (IsSavedBy(LTracker::CHIPTRACKER))
	{
		SetPeriod(FMax((GetPeriod() - Speed) & 0xFFFF, PORTA_PERIOD_MIN));
	}
	else if (HasSongFlag(FLAG_PORTA_LIMITS) && GetPeriod() >= PORTA_PERIOD_MIN)
	{
		SetPeriod(FMax(GetPeriod() - Speed, PORTA_PERIOD_MIN));
	}
	else
	{
		SetPeriod(FMax(1, GetPeriod() - Speed));
	}
}

// ----------------------------------------------------------------
// Function:	DoPortaDown
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::DoPortaDown(int Speed)
{
	SetPeriodAdd(0);
	ClearPeriodOverride();

	if (GetPeriod() == 0)
		return;

	if (HasSongFlag(FLAG_PORTA_WRAP))
	{
		const int Period = (GetPeriod() + Speed) & 0xFFFF;
		SetPortaPeriod((Period & 0xF000) | FMin(Period & 0xFFF, PORTA_PERIOD_MAX));
	}
	else if (IsSavedBy(LTracker::CHIPTRACKER))
	{
		// Limit starts with the next slide
		const int Period = (GetPeriod() + Speed) & 0xFFFF;
		SetPeriod(int16(Period - PORTA_PERIOD_MAX) >= 0 ? (Period & 0xF000) | PORTA_PERIOD_MAX : Period);
		SetPeriodAdd(Period - GetPeriod());
	}
	else if (HasSongFlag(FLAG_PORTA_LIMITS) && GetPeriod() <= PORTA_PERIOD_MAX)
	{
		// Notes below C-1 slide without a limit
		SetPeriod(FMin(GetPeriod() + Speed, PORTA_PERIOD_MAX));
	}
	else
	{
		SetPeriod(GetPeriod() + Speed);
	}
}

// ----------------------------------------------------------------
// Function:	InitTonePorta
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::InitTonePorta(int NotePeriod, uint8 Speed)
{
	if (NotePeriod)
	{
		// Octalyser ignores the finetune
		m_TonePortaPeriod = (IsSavedBy(LTracker::OCTALYSER) ? ComputeNotePeriod(m_Note.m_NoteNumber, 0) : NotePeriod) & 0xFFFF;

		if (HasSongFlag(FLAG_TONE_PORTA_DIRECTION))
		{
			const int Period = GetTonePortaPeriod();
			m_bTonePortaLower = Period > m_TonePortaPeriod;

			if (Period == m_TonePortaPeriod)
				m_TonePortaPeriod = 0;
		}
	}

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

	const int Period = GetTonePortaPeriod();
	const bool bLower = HasSongFlag(FLAG_TONE_PORTA_DIRECTION) ? m_bTonePortaLower : Period >= m_TonePortaPeriod;
	const int NewPeriod = bLower ? FMax(1, Period - m_TonePortaSpeed) : Period + m_TonePortaSpeed;

	if (bLower ? NewPeriod <= m_TonePortaPeriod : NewPeriod >= m_TonePortaPeriod)
	{
		SetPeriod(m_TonePortaPeriod);
		m_TonePortaPeriod = 0;
	}
	else
	{
		SetPeriod(NewPeriod & 0xFFFF);
	}

	// Glissando plays only semitones
	const bool bGlissando = HasSongFlag(FLAG_PT_GLISSANDO) && m_GlissandoControl > 0;
	SetPeriodAdd(bGlissando ? ComputeArpeggioPeriod(0) - GetPeriod() : 0);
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
	{
		SetVolume(0);
		SetVolumeAdd(0);
	}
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

		if (m_Note.m_NoteNumber != -1)
			m_NoteDelayTick = uint8(Delay);
	}
}

// ----------------------------------------------------------------
// Function:	DoArpeggio
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::DoArpeggio(int Tick)
{
	const int Note0 = m_Note.GetEffectParamX();
	const int Note1 = m_Note.GetEffectParamY();

	if (IsSavedBy(LTracker::CHIPTRACKER))
	{
		// Every third tick keeps the last note
		if (Tick % 3 != 0 && m_ArpeggioNote != -1)
		{
			SetPeriod(ComputeNotePeriod(m_ArpeggioNote + (Tick % 3 == 1 ? Note0 : Note1), GetFineTune()));
			SetPeriodAdd(0);
		}

		return;
	}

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
	// ChipTracker keeps the last speed and depth only when both are 0
	const bool bSetBoth = IsSavedBy(LTracker::CHIPTRACKER) && (Speed || Depth);

	if (Speed || bSetBoth)
		m_VibratoSpeed = Speed;

	if (Depth || bSetBoth)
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
		{
			Tremolo = (m_TremoloPosition & 31) << 3;

			// PT takes the ramp half from the vibrato position
			const uint8 HalfPosition = HasSongFlag(FLAG_PT_TREMOLO_RAMP_VIBRATO) ? m_VibratoPosition : m_TremoloPosition;
			if (HalfPosition < 32)
				Tremolo = 255 - Tremolo;
			break;
		}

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

	if (m_SampleOffset >= GetSamplePlayEnd(*GetActiveSample()))
	{
		StopVoice();
		return;
	}

	SetTrigPosition(m_SampleOffset);
}

// ----------------------------------------------------------------
// Function:	DoSampleOffsetAdd
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::DoSampleOffsetAdd(int SampleOffset)
{
	if (GetActiveSample() == nullptr)
		return;

	if (SampleOffset)
		m_SampleOffset = SampleOffset;

	AddSampleOffset();

	if (m_Note.m_NoteNumber != -1)
	{
		SetTrigSampleStart();
		AddSampleOffset();
	}
}

// ----------------------------------------------------------------
// Function:	DoOctalyserSampleOffset
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::DoOctalyserSampleOffset(int SampleOffset)
{
	if (SampleOffset)
		m_SampleOffset = SampleOffset;

	// Offset past the end is ignored
	if (GetActiveSample() != nullptr && m_SampleOffset < GetSamplePlayEnd(*GetActiveSample()))
	{
		AddSampleOffset();

		if (m_Note.m_NoteNumber != -1)
			SetTrigPosition(m_SampleOffset);
	}
}

// ----------------------------------------------------------------
// Function:	AddSampleOffset
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::AddSampleOffset()
{
	m_SampleStart = FMin(m_SampleStart + m_SampleOffset, GetSamplePlayEnd(*GetActiveSample()));
}

// ----------------------------------------------------------------
// Function:	SetTrigSampleStart
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::SetTrigSampleStart()
{
	const FModuleSample* pSample = GetActiveSample();

	if (pSample != nullptr && m_SampleStart >= GetSamplePlayEnd(*pSample) && pSample->m_LoopMode != FModuleWaveform::LLoopMode::NONE)
	{
		SetTrigPosition(pSample->m_LoopStart);
		SetTrigDeferLoop(false);
	}
	else
	{
		SetTrigPosition(m_SampleStart);
	}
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
// Function:	DoInvertLoop
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::DoInvertLoop(const int Speed)
{
	if (HasSongFlag(FLAG_PT_INVERT_LOOP))
	{
		m_InvertSpeed = uint8(Speed);
		UpdateInvertLoop();
	}
}

// ----------------------------------------------------------------
// Function:	UpdateInvertLoop
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_PT::UpdateInvertLoop()
{
	m_InvertDelay += PT_INVERT_LOOP_STEPS[m_InvertSpeed];

	if (m_InvertDelay >= 128)
	{
		m_InvertDelay = 0;

		const FModuleSample* pSample = GetSampleSafe(m_iInvertSample);
		if (pSample != nullptr)
		{
			if (++m_InvertPosition >= pSample->m_LoopEnd)
				m_InvertPosition = pSample->m_LoopStart;

			m_SampleInversions.PushBack({ m_iInvertSample, m_InvertPosition });
		}
	}
}

// ----------------------------------------------------------------
// Function:	IsTonePortamento
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleChannel_PT::IsTonePortamento() const
{
	const int c = m_Note.m_Effect;
	return c == EFFECT_TONE_PORTA || (c == EFFECT_VOLSLIDE_TONE_PORTA && !IsSavedBy(LTracker::OCTALYSER));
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
	if (IsSavedBy(LTracker::CHIPTRACKER) || IsSavedBy(LTracker::OCTALYSER))
		return m_Note.m_NoteNumber == -1 || IsTonePortamento();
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
// Function:	IsLoopDeferred
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleChannel_PT::IsLoopDeferred(const FModuleSample* pSample) const
{
	if (pSample == nullptr || pSample->m_LoopMode == FModuleWaveform::LLoopMode::NONE)
		return false;

	return HasSongFlag(FLAG_DEFERRED_LOOP_ALL) || (HasSongFlag(FLAG_DEFERRED_LOOP) && pSample->m_LoopStart == 0);
}

// ----------------------------------------------------------------
// Function:	GetTonePortaPeriod
// Description:	N/A
// ----------------------------------------------------------------
int32 FModuleChannel_PT::GetTonePortaPeriod() const
{
	return HasSongFlag(FLAG_PORTA_WRAP) || IsSavedBy(LTracker::CHIPTRACKER) ? int16(GetPeriod()) : GetPeriod();
}

// ----------------------------------------------------------------
// Function:	GetSamplePlayEnd
// Description:	N/A
// ----------------------------------------------------------------
int32 FModuleChannel_PT::GetSamplePlayEnd(const FModuleSample& Sample) const
{
	const bool bLoopEnd = Sample.m_LoopMode != FModuleWaveform::LLoopMode::NONE && !IsLoopDeferred(&Sample);
	return bLoopEnd ? Sample.m_LoopEnd : Sample.m_nSamples;
}

// ----------------------------------------------------------------
// Function:	GetFineTune
// Description:	N/A
// ----------------------------------------------------------------
int32 FModuleChannel_PT::GetFineTune() const
{
	if (HasSongFlag(FLAG_PT_FINETUNE))
		return m_FineTune;

	// Set Finetune Command
	if (m_Note.m_Effect == EFFECT_E_COMMANDS && m_Note.GetEffectParamX() == EFFECT_E_SET_FINETUNE)
		return m_Note.GetEffectParamY();
	else if (GetActiveSample() != nullptr)
		return GetActiveSample()->m_FineTune;

	return 0; // ?
}

// ----------------------------------------------------------------
// Function:	GetSampleSafe
// Description:	N/A
// ----------------------------------------------------------------
const FModuleSample* FModuleChannel_PT::GetSampleSafe(const int iSample) const
{
	const FModuleSong_PT* pSong = GetSong();

	return iSample >= 0 && iSample < pSong->GetNumSamples() ? &pSong->GetSample(iSample) : nullptr;
}
