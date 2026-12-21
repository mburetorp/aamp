// ----------------------------------------------------------------
// File: mod_channel_poly.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include "mod_channel_poly.h"

// GUS plays 14317056 / period Hz
constexpr uint32 PTM_PERIOD_SCALE = 14317056;
// Driver writes Hz * 512 / GUS rate to the 15 bits of the GUS frequency control
constexpr uint32 PTM_FREQUENCY_MASK = 0x7FFF;
// Volume from C0h plays 0 and one from 41h to BFh plays 64
constexpr uint8 PTM_VOLUME_NEGATIVE = 0xC0;

// Periods of octave 0 times 8363
constexpr uint32 PTM_NOTE_TABLE[12] = {
	14317456, 13514608, 12745212, 12042720, 11340228, 10704640, 10102504, 9533820, 8998588, 8496808, 8028480, 7576878
};

// C4 speeds of the finetunes of E5x
constexpr uint32 PTM_FINETUNE_TABLE[16] = {
	7895, 7941, 7985, 8046, 8107, 8169, 8232, 8280, 8363, 8413, 8463, 8529, 8581, 8651, 8723, 8757
};

// Vibrato and tremolo waves: sine, ramp down, square and a fixed random one
constexpr sint16 PTM_WAVE_TABLES[4][64] = {
	{
		0, 24, 49, 74, 97, 120, 141, 161, 180, 197, 212, 224, 235, 244, 250, 253,
		255, 253, 250, 244, 235, 224, 212, 197, 180, 161, 141, 120, 97, 74, 49, 24,
		0, -25, -50, -75, -98, -121, -142, -162, -181, -198, -213, -225, -236, -245, -251, -254,
		-255, -254, -251, -245, -236, -225, -213, -198, -181, -162, -142, -121, -98, -75, -50, -25
	},
	{
		-256, -248, -240, -232, -224, -216, -208, -200, -192, -184, -176, -168, -160, -152, -144, -136,
		-128, -120, -112, -104, -96, -88, -80, -72, -64, -56, -48, -40, -32, -24, -16, -8,
		0, 8, 16, 24, 32, 40, 48, 56, 64, 72, 80, 88, 96, 104, 112, 120,
		128, 136, 144, 152, 160, 168, 176, 184, 192, 200, 208, 216, 224, 232, 240, 248
	},
	{
		256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256,
		256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
	},
	{
		195, 10, -221, -22, 191, 166, 33, 253, -30, 174, 51, 198, -247, 44, -161, 212,
		174, 82, 43, -207, -49, 198, -56, -17, -169, -151, 181, -210, 5, 155, -21, -90,
		212, 11, 130, -85, -27, -8, -36, 185, -28, 252, 75, -133, -13, 84, 57, 81,
		15, 166, -46, 91, -6, -180, -217, 254, 163, 27, 223, -17, 13, -88, -172, -72
	},
};

// Linear amplitudes of the 65 logarithmic GUS volumes PolyTracker uses, 8192 at 64
constexpr int PTM_GUS_AMPLITUDES[65] = {
	7, 231, 417, 587, 760, 896, 1035, 1227, 1387, 1532, 1662, 1781, 1888,
	2017, 2201, 2369, 2529, 2675, 2820, 2950, 3080, 3202, 3317, 3424, 3531, 3630,
	3729, 3821, 3913, 4081, 4249, 4417, 4570, 4723, 4875, 5013, 5151, 5288, 5426,
	5548, 5670, 5792, 5915, 6037, 6144, 6251, 6373, 6480, 6572, 6679, 6786, 6878,
	6969, 7061, 7168, 7260, 7336, 7428, 7520, 7596, 7688, 7764, 7856, 8039, 8192,
};

// ----------------------------------------------------------------
// Function:	FModuleChannel_Poly
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel_Poly::FModuleChannel_Poly(FModuleSequencer_Poly* pSequencer)
{
	m_pSequencer = pSequencer;
}

// ----------------------------------------------------------------
// Function:	ProcessRow
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::ProcessRow(FModuleState* pState, const FModuleNote& Note)
{
	m_Flags = 0;
	ReadEvent(Note);
	ProcessTick(0, pState->GetRow());
}

// ----------------------------------------------------------------
// Function:	ProcessEffects
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::ProcessEffects(FModuleState* pState)
{
	m_Flags = 0;
	ProcessTick(pState->GetTick(), pState->GetLastRow());
}

// ----------------------------------------------------------------
// Function:	ComputeFinalVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const
{
	const int Amplitude = PTM_GUS_AMPLITUDES[m_GusVolume];
	const int Pan = GetPanning() / 17; // GUS pans with 16 positions

	rVolumeL = Amplitude * (MAX_PAN - Pan) / MAX_PAN;
	rVolumeR = Amplitude * Pan / MAX_PAN;
}

// ----------------------------------------------------------------
// Function:	ReadEvent
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::ReadEvent(const FModuleNote& Note)
{
	const uint8 RawNote = Note.m_NoteNumber == F_MOD_NOTE_KEY_OFF ? NOTE_OFF : uint8(Note.m_NoteNumber + 1);
	const uint8 iInstrument = uint8(Note.m_iInstrument + 1);

	if (iInstrument != 0)
	{
		m_iInstrument = iInstrument;
		m_Offset = 0;
		SetVolume(GetInstrumentHeader().m_Volume);
		m_C4Speed = GetInstrumentHeader().m_C4Speed;
		m_Flags |= FLAG_VOLUME;

		// Instrument before the first note plays C#0
		if (m_Note == 0)
			m_Period = GetNotePeriod(1);
	}

	// Notes with 3xx or 5xx set only the slide target
	if (Note.m_Effect == EFFECT_TONE_PORTA || Note.m_Effect == EFFECT_TONE_PORTA_VOLUME_SLIDE)
	{
		if (RawNote != 0)
			m_PortaNote = RawNote;
	}
	else if (RawNote == NOTE_OFF)
	{
		m_Flags |= FLAG_STOP;
	}
	else if (RawNote != 0)
	{
		m_Note = RawNote;
		m_PortaNote = RawNote;
		m_Period = GetNotePeriod(uint8(RawNote - 1));
		m_BasePeriod = m_Period;
		m_Offset = 0;
		m_Flags |= FLAG_START;
	}

	if (Note.m_VolumeColumn > 0)
	{
		SetVolume(uint8(Note.m_VolumeColumn - 1));
		m_Flags |= FLAG_VOLUME;
	}

	const uint8 PrevEffect = m_Effect;
	m_Effect = Note.m_Effect != 0 || Note.m_EffectParam != 0 ? uint8(Note.m_Effect + 1) : 0;
	m_Param = Note.m_EffectParam;

	// Vibrato that ends goes back to the base period
	const bool bPrevVibrato = PrevEffect == EFFECT_VIBRATO + 1 || PrevEffect == EFFECT_VIBRATO_VOLUME_SLIDE + 1;
	if (bPrevVibrato && !IsEffect(EFFECT_VIBRATO) && !IsEffect(EFFECT_VIBRATO_VOLUME_SLIDE))
	{
		m_Period = m_BasePeriod;
		m_Flags |= FLAG_PERIOD;
	}

	// Note delay stops the voice on the row
	if (IsEffect(EFFECT_EXTENDED) && m_Param >> 4 == EXTENDED_NOTE_DELAY)
		m_Flags = FLAG_STOP;
}

// ----------------------------------------------------------------
// Function:	ProcessTick
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::ProcessTick(const int Tick, const int PlayingRow)
{
	if (!m_bPanLoaded)
	{
		m_bPanLoaded = true;
		m_Pan = uint8(GetPanning() / 17);
	}

	// Send pan before running the effect
	if (m_Pan != m_SentPan)
	{
		m_SentPan = m_Pan;
		SetGusPan(m_Pan);
	}

	RunEffect(Tick, PlayingRow);

	// Volume past 64 plays 64 and one an effect took below 0 plays 0
	if (m_Volume > MAX_VOLUME)
		m_Volume = m_Volume >= PTM_VOLUME_NEGATIVE ? 0 : MAX_VOLUME;

	UpdateVoice();
}

// ----------------------------------------------------------------
// Function:	RunEffect
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::RunEffect(const int Tick, const int PlayingRow)
{
	if (m_Effect == 0)
		return;

	switch (m_Effect - 1)
	{
		case EFFECT_ARPEGGIO:
		{
			if (Tick == 0)
			{
				m_aArpeggioNotes[0] = uint8(m_Note - 1);
				m_aArpeggioNotes[1] = uint8(m_Note - 1 + (m_Param >> 4));
				m_aArpeggioNotes[2] = uint8(m_Note - 1 + (m_Param & 0xF));
				m_ArpeggioStep = 0;
			}

			const uint8 Step = FMin(m_ArpeggioStep, uint8(2));
			m_ArpeggioStep = Step < 2 ? uint8(Step + 1) : 0;
			m_Period = GetNotePeriod(m_aArpeggioNotes[Step]);
			m_Flags |= FLAG_PERIOD;
			break;
		}
		case EFFECT_PORTA_UP:
			DoPortamento(Tick, -1);
			break;
		case EFFECT_PORTA_DOWN:
			DoPortamento(Tick, 1);
			break;
		case EFFECT_TONE_PORTA:
			DoTonePorta(Tick);
			break;
		case EFFECT_VIBRATO:
			DoVibrato(4);
			break;
		case EFFECT_TONE_PORTA_VOLUME_SLIDE:
		case EFFECT_VIBRATO_VOLUME_SLIDE:
		case EFFECT_VOLUME_SLIDE:
			DoVolumeSlide(Tick);
			break;
		case EFFECT_TREMOLO:
			DoTremolo();
			break;
		case EFFECT_SET_PAN:
			// GUS pan is param / 8 - 1, then the low nibble from the next tick
			m_Pan = m_Param;
			SetGusPan(m_Param >> 3 != 0 ? uint8((m_Param >> 3) - 1) : 0);
			break;
		case EFFECT_SAMPLE_OFFSET:
			if (Tick == 0)
			{
				m_Offset = uint32(m_Param) << 8;
				m_Flags |= FLAG_START;
			}
			break;
		case EFFECT_POSITION_JUMP:
			m_pSequencer->DoPositionJump(m_Param);
			break;
		case EFFECT_SET_VOLUME:
			if (Tick == 0)
			{
				SetVolume(FMin(m_Param, MAX_VOLUME));
				m_Flags |= FLAG_VOLUME;
			}
			break;
		case EFFECT_PATTERN_BREAK:
			if (Tick == 0)
				m_pSequencer->DoPatternBreak(m_Param, PlayingRow);
			break;
		case EFFECT_EXTENDED:
			RunExtended(Tick, PlayingRow);
			break;
		case EFFECT_SET_SPEED:
			if (Tick == 0)
				m_pSequencer->DoSetSpeed(m_Param);
			break;
		case EFFECT_GLOBAL_VOLUME:
			m_pSequencer->DoGlobalVolume(m_Param);
			break;
		case EFFECT_RETRIGGER:
			DoRetrigger(Tick);
			break;
		case EFFECT_FINE_VIBRATO:
			DoVibrato(1);
			break;
		case EFFECT_NOTE_SLIDE_UP:
			DoNoteSlide(Tick, 1, FLAG_PERIOD);
			break;
		case EFFECT_NOTE_SLIDE_DOWN:
			DoNoteSlide(Tick, -1, FLAG_PERIOD);
			break;
		case EFFECT_NOTE_SLIDE_UP_RETRIGGER:
			DoNoteSlide(Tick, 1, FLAG_PERIOD | FLAG_START);
			break;
		case EFFECT_NOTE_SLIDE_DOWN_RETRIGGER:
			DoNoteSlide(Tick, -1, FLAG_START);
			break;
		case EFFECT_REVERSE_OFFSET:
		{
			// Plays backwards from param * 256 bytes before the end and restarts on every tick
			const uint32 Length = GetInstrumentHeader().m_Length;
			const uint32 Back = uint32(m_Param) << 8;
			m_bReverse = true;
			m_Offset = Length >= Back ? Length - Back : 0;
			m_Flags |= FLAG_START;
			break;
		}
	}
}

// ----------------------------------------------------------------
// Function:	RunExtended
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::RunExtended(const int Tick, const int PlayingRow)
{
	const uint8 Value = m_Param & 0xF;

	switch (m_Param >> 4)
	{
		case EXTENDED_FINE_PORTA_UP:
		case EXTENDED_FINE_PORTA_DOWN:
			if (Tick == 0)
			{
				m_Period = uint16(m_Period + (m_Param >> 4 == EXTENDED_FINE_PORTA_UP ? -4 : 4) * Value);
				m_BasePeriod = m_Period;
				m_Flags |= FLAG_PERIOD;
			}
			break;
		case EXTENDED_VIBRATO_WAVE:
			if (Value < 4)
				m_VibratoWave = Value;
			break;
		case EXTENDED_SET_FINETUNE:
			// Zero-based indexing raises the note one semitone
			m_C4Speed = PTM_FINETUNE_TABLE[Value];
			m_Period = GetNotePeriod(m_Note);
			m_Flags |= FLAG_PERIOD;
			break;
		case EXTENDED_PATTERN_LOOP:
			if (Tick == 0)
				m_pSequencer->DoPatternLoop(Value, PlayingRow);
			break;
		case EXTENDED_TREMOLO_WAVE:
			if (Value < 4)
				m_TremoloWave = Value;
			break;
		case EXTENDED_SET_PAN:
			if (Tick == 0)
			{
				m_Pan = Value;
				SetGusPan(Value);
			}
			break;
		case EXTENDED_RETRIGGER:
			if (Tick == 0)
			{
				m_RetrigTicks = Value;
				m_RetrigCounter = Value;
			}
			if (--m_RetrigCounter == 0)
			{
				m_Offset = 0;
				m_Flags |= FLAG_START;
				m_RetrigCounter = m_RetrigTicks;
			}
			break;
		case EXTENDED_FINE_VOLUME_UP:
			if (Tick == 0)
			{
				SetVolume(FMin(uint8(m_Volume + Value), MAX_VOLUME));
				m_Flags |= FLAG_VOLUME;
			}
			break;
		case EXTENDED_FINE_VOLUME_DOWN:
			if (Tick == 0)
			{
				SetVolume(m_Volume >= Value ? uint8(m_Volume - Value) : 0);
				m_Flags |= FLAG_VOLUME;
			}
			break;
		case EXTENDED_NOTE_CUT:
			if (Tick == 0)
			{
				m_CutTicks = Value;
			}
			else if (m_CutTicks != 0 && --m_CutTicks == 0)
			{
				m_Volume = 0;
				m_Flags |= FLAG_VOLUME;
			}
			break;
		case EXTENDED_NOTE_DELAY:
			// Restarts on tick x - 1 or on tick 0 for ED0 and ED1
			if (Tick == 0)
			{
				m_bDelay = true;
				m_DelayTicks = Value;
				m_Flags = FLAG_STOP;
			}
			if (m_bDelay && (m_DelayTicks == 0 || --m_DelayTicks == 0))
			{
				m_bDelay = false;
				m_Flags = FLAG_START;
			}
			break;
		case EXTENDED_PATTERN_DELAY:
			if (Tick == 0)
				m_pSequencer->DoPatternDelay(Value);
			break;
	}
}

// ----------------------------------------------------------------
// Function:	UpdateVoice
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::UpdateVoice()
{
	if (m_Flags & FLAG_STOP)
	{
		StopVoice();
	}
	else if (m_Flags & FLAG_START)
	{
		StartVoice();
	}
	else
	{
		// Only later channels see a global volume change on this tick
		if (m_Flags & FLAG_VOLUME || m_pSequencer->IsGlobalVolumeChanged())
			SetGusVolume(m_Volume);
		if (m_Flags & FLAG_PERIOD && m_Period != 0)
			SetGusFrequency(m_Period);
	}
}

// ----------------------------------------------------------------
// Function:	StartVoice
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::StartVoice()
{
	const bool bReverse = m_bReverse;
	m_bReverse = false;

	const FModuleSong_Poly::LInstrumentHeader& Header = GetInstrumentHeader();
	const int iSample = bReverse ? FModuleSong_Poly::REVERSED_SAMPLE : 0;
	if (!Header.HasSample() || !IsValidInstrumentSample(m_iInstrument - 1, iSample))
		return;

	const uint32 SampleSize = Header.GetSampleSize();
	const uint32 nSamples = Header.m_Length / SampleSize;
	uint32 Position = m_Offset / SampleSize;

	if (bReverse)
	{
		// Reversed copy plays from the other end
		Position = nSamples > Position ? nSamples - 1 - Position : 0;
	}
	else if (Header.IsLooped())
	{
		// Wrap offsets past the loop end
		const uint32 LoopStart = Header.m_LoopStart / SampleSize;
		const uint32 LoopEnd = Header.m_LoopEnd / SampleSize;
		if (Position >= LoopEnd && LoopEnd > LoopStart)
			Position = LoopStart + (Position - LoopStart) % (LoopEnd - LoopStart);
	}
	else if (Position >= nSamples)
	{
		StopVoice();
		return;
	}

	SetActiveInstrumentSample(m_iInstrument - 1, iSample);
	SetTrigPosition(int(Position));
	RetrigVoice();
	FlagMixerChange(F_MOD_MIXERCHANGE_PERIOD | F_MOD_MIXERCHANGE_VOLUME);

	if (m_Period != 0)
		SetGusFrequency(m_Period);
	SetGusVolume(m_Volume);
}

// ----------------------------------------------------------------
// Function:	GetNotePeriod
// Description:	N/A
// ----------------------------------------------------------------
uint16 FModuleChannel_Poly::GetNotePeriod(const uint8 Note) const
{
	if (m_C4Speed == 0)
		return 0;

	return uint16((PTM_NOTE_TABLE[Note % 12] << 4 >> (Note / 12)) / m_C4Speed);
}

// ----------------------------------------------------------------
// Function:	DoPortamento
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::DoPortamento(const int Tick, const int Direction)
{
	// 1xx and 2xx share slide memory
	if (m_Param != 0)
		m_SlideParam = m_Param;

	const bool bFine = m_SlideParam >= 0xE0;
	if (bFine != (Tick == 0))
		return;

	const int Slide = m_SlideParam >= 0xF0 ? (m_SlideParam & 0xF) * 4 : bFine ? m_SlideParam & 0xF : m_SlideParam * 4;
	m_Period = uint16(m_Period + Direction * Slide);
	m_BasePeriod = m_Period;
	m_Flags |= FLAG_PERIOD;
}

// ----------------------------------------------------------------
// Function:	DoTonePorta
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::DoTonePorta(const int Tick)
{
	if (!IsEffect(EFFECT_TONE_PORTA_VOLUME_SLIDE) && m_Param != 0)
		m_PortaSpeed = uint16(m_Param * 4);

	if (Tick == 0)
		return;

	// Recompute the target at the current C4 speed
	const uint16 Target = GetNotePeriod(uint8(m_PortaNote - 1));
	uint16 Period;

	if (Target < m_Period)
	{
		Period = m_Period >= m_PortaSpeed ? uint16(m_Period - m_PortaSpeed) : Target;
		if (Period < Target)
			Period = Target;
	}
	else if (Target > m_Period)
	{
		Period = uint16(m_Period + m_PortaSpeed);
		if (Target <= Period)
			Period = Target;
	}
	else
	{
		return;
	}

	m_Period = Period;
	m_BasePeriod = Period;
	m_Flags |= FLAG_PERIOD;
}

// ----------------------------------------------------------------
// Function:	DoVibrato
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::DoVibrato(const int DepthScale)
{
	if (!IsEffect(EFFECT_VIBRATO_VOLUME_SLIDE))
	{
		if (m_Param >> 4)
			m_VibratoSpeed = m_Param >> 4;
		if (m_Param & 0xF)
			m_VibratoDepth = m_Param & 0xF;
	}

	// Advance vibrato even on tick 0
	m_VibratoPos = uint8((m_VibratoPos + m_VibratoSpeed) & 63);
	const int Delta = PTM_WAVE_TABLES[m_VibratoWave][m_VibratoPos] * m_VibratoDepth * DepthScale >> 7;

	m_Period = uint16(m_BasePeriod + Delta);
	m_Flags |= FLAG_PERIOD;
}

// ----------------------------------------------------------------
// Function:	DoTremolo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::DoTremolo()
{
	if (m_Param >> 4)
		m_TremoloSpeed = m_Param >> 4;
	if (m_Param & 0xF)
		m_TremoloDepth = m_Param & 0xF;

	m_TremoloPos = uint8((m_TremoloPos + m_TremoloSpeed) & 63);
	const int Delta = PTM_WAVE_TABLES[m_TremoloWave][m_TremoloPos] * m_TremoloDepth >> 7;

	// Clamp volume later in the tick
	m_Volume = uint8(m_BaseVolume + Delta);
	m_Flags |= FLAG_VOLUME;
}

// ----------------------------------------------------------------
// Function:	DoVolumeSlide
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::DoVolumeSlide(const int Tick)
{
	if (m_Param != 0)
		m_VolumeSlideParam = m_Param;

	const uint8 Param = m_VolumeSlideParam;
	const uint8 Up = Param >> 4;
	const uint8 Down = Param & 0xF;
	const bool bFineDown = Param > 0xF0 && Param != 0xFF;
	const bool bFineUp = !bFineDown && Param != 0xF0 && Param != 0x0F && Down == 0xF;

	if (!bFineUp && !bFineDown)
	{
		// 5xy and 6xy skip their tone portamento and vibrato on tick 0 of a normal slide
		if (Tick == 0)
			return;

		if (Up != 0)
			SetVolume(FMin(uint8(m_Volume + Up), MAX_VOLUME));
		else
			SetVolume(m_Volume >= Down ? uint8(m_Volume - Down) : 0);
		m_Flags |= FLAG_VOLUME;
	}
	else if (Tick == 0)
	{
		if (bFineUp)
			SetVolume(FMin(uint8(m_Volume + Up), MAX_VOLUME));
		else
			SetVolume(m_Volume >= Down ? uint8(m_Volume - Down) : 0);
		m_Flags |= FLAG_VOLUME;
	}

	if (IsEffect(EFFECT_TONE_PORTA_VOLUME_SLIDE))
		DoTonePorta(Tick);
	else if (IsEffect(EFFECT_VIBRATO_VOLUME_SLIDE))
		DoVibrato(4);
}

// ----------------------------------------------------------------
// Function:	DoRetrigger
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::DoRetrigger(const int Tick)
{
	if (Tick == 0 && m_Param != 0)
	{
		m_RetrigTicks = m_Param & 0xF;
		m_RetrigCounter = m_RetrigTicks;
		m_RetrigVolume = m_Param >> 4;
	}

	if (--m_RetrigCounter != 0)
		return;

	m_Offset = 0;
	m_Flags |= FLAG_START;
	m_RetrigCounter = m_RetrigTicks;

	const uint8 Change = m_RetrigVolume & 7;
	if (Change == 0)
		return;

	// Volume steps range from 1 to 5
	if (Change <= 5)
		m_Volume = uint8(m_RetrigVolume & 8 ? m_Volume + Change : m_Volume - Change);
	else if (m_RetrigVolume == 6)
		m_Volume = uint8(uint8(m_Volume << 1) / 3);
	else if (m_RetrigVolume == 7)
		m_Volume = uint8(m_Volume >> 1);
	else if (m_RetrigVolume == 0xE)
		m_Volume = uint8(uint8(m_Volume * 3) >> 1);
	else
		m_Volume = uint8(m_Volume << 1);

	m_Flags |= FLAG_VOLUME;
}

// ----------------------------------------------------------------
// Function:	DoNoteSlide
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::DoNoteSlide(const int Tick, const int Direction, const uint8 Flags)
{
	if (Tick == 0)
	{
		if (m_Param >> 4)
			m_NoteSlideSpeed = m_Param >> 4;
		if (m_Param & 0xF)
			m_NoteSlideStep = m_Param & 0xF;
		m_NoteSlideCounter = m_NoteSlideSpeed;
	}

	if (--m_NoteSlideCounter != 0)
		return;

	m_NoteSlideCounter = m_NoteSlideSpeed;
	m_Note = uint8(m_Note + Direction * m_NoteSlideStep);
	m_Period = GetNotePeriod(m_Note);
	m_Flags |= Flags;
}

// ----------------------------------------------------------------
// Function:	SetVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::SetVolume(const uint8 Volume)
{
	m_Volume = Volume;
	m_BaseVolume = Volume;
}

// ----------------------------------------------------------------
// Function:	SetGusVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::SetGusVolume(const uint8 Volume)
{
	const uint8 GusVolume = uint8(Volume * m_pSequencer->GetGlobalVolume() >> 6);
	if (GusVolume != m_GusVolume)
	{
		m_GusVolume = GusVolume;
		FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
	}
}

// ----------------------------------------------------------------
// Function:	SetGusFrequency
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::SetGusFrequency(const uint16 Period)
{
	const uint32 GusRate = m_pSequencer->GetSong()->GetGusRate();
	const uint32 Frequency = PTM_PERIOD_SCALE / Period;
	const uint32 Control = (Frequency << 9) / GusRate & PTM_FREQUENCY_MASK;
	const uint32 Rate = Control * GusRate / 512; // GUS rate steps are 1/512 of a sample

	if (Rate != m_Rate)
	{
		m_Rate = Rate;
		FlagMixerChange(F_MOD_MIXERCHANGE_PERIOD);
	}
}

// ----------------------------------------------------------------
// Function:	SetGusPan
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_Poly::SetGusPan(const uint8 Pan)
{
	SetPanning((Pan & MAX_PAN) * 17);
}
