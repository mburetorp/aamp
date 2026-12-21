// ----------------------------------------------------------------
// File: mod_channel_dt.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include "mod_channel_dt.h"

constexpr uint64 DT_FREQUENCY_SCALE			= 0x357400;		// 3421 * 1024, the GUS frequency is C4 frequency * 3421 * 1024 / (period * GUS rate)
constexpr uint32 DT_FREQUENCY_MASK			= 0xFFFE;		// Driver writes the frequency without bit 0
constexpr uint16 DT_FADE_VOLUME				= 0xFFFF;		// Fadeout volume at the start of a note
constexpr uint16 DT_VOLUME_ENVELOPE_START	= 0x3F00;		// Volume envelope value at the start of a note
constexpr uint16 DT_CENTRE_ENVELOPE_START	= 0x2000;		// Pan and frequency envelope value at the start of a note
constexpr int DT_ENVELOPE_POINTS			= 15;			// Points of an envelope

// Periods of the notes from C-0, with the bytes Digitrakker reads past B-9
constexpr uint16 DT_PERIODS[254] = {
	54730, 51658, 48759, 46022, 43439, 41001, 38700, 36528, 34477, 32542, 30716, 28992, 27365, 25829, 24379, 23011,
	21719, 20500, 19350, 18264, 17239, 16271, 15358, 14496, 13682, 12914, 12190, 11505, 10860, 10250, 9675, 9132,
	8619, 8136, 7679, 7248, 6841, 6457, 6095, 5753, 5430, 5125, 4837, 4566, 4310, 4068, 3839, 3624,
	3421, 3229, 3047, 2876, 2715, 2563, 2419, 2283, 2155, 2034, 1920, 1812, 1710, 1614, 1524, 1438,
	1357, 1281, 1209, 1141, 1077, 1017, 960, 906, 855, 807, 762, 719, 679, 641, 605, 571,
	539, 508, 480, 453, 428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
	214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113, 107, 101, 95, 90,
	85, 80, 76, 71, 67, 64, 60, 57, 27145, 1, 25891, 1, 25159, 1, 24182, 1,
	23216, 1, 22260, 1, 21314, 1, 20379, 1, 19453, 1, 18538, 1, 17632, 1, 16736, 1,
	15850, 1, 14973, 1, 14105, 1, 13247, 1, 12391, 1, 11553, 1, 10731, 1, 9920, 1,
	9120, 1, 8331, 1, 7551, 1, 6779, 1, 6015, 1, 5257, 1, 4507, 1, 3765, 1,
	3027, 1, 2297, 1, 1572, 1, 851, 1, 0, 1, 64830, 0, 64131, 0, 63434, 0,
	62736, 0, 62034, 0, 61412, 0, 60713, 0, 60088, 0, 59434, 0, 58842, 0, 58247, 0,
	57656, 0, 57017, 0, 56505, 0, 55929, 0, 55433, 0, 54930, 0, 54400, 0, 53951, 0,
	53475, 0, 53023, 0, 52492, 0, 52102, 0, 51699, 0, 51276, 0, 50889, 0, 50456, 0,
	50059, 0, 49707, 0, 49336, 0, 48960, 0, 48629, 0, 48300, 0, 47869, 0,
};

// Period factors in 16.16 of the frequency envelope, from half an octave down at 0 to up at 63
constexpr uint32 DT_FREQUENCY_ENVELOPE_FACTORS[64] = {
	0x16A09, 0x16623, 0x16247, 0x15E76, 0x15AB0, 0x156F4, 0x15342, 0x14F9B,
	0x14BFD, 0x1486A, 0x144E0, 0x14160, 0x13DEA, 0x13A7D, 0x1371A, 0x133C0,
	0x1306F, 0x12D28, 0x129E9, 0x126B4, 0x12387, 0x12063, 0x11D48, 0x11A35,
	0x1172B, 0x11429, 0x11130, 0x10E3E, 0x10B55, 0x10874, 0x1059B, 0x102C9,
	0x10000, 0xFD3E, 0xFA83, 0xF7D0, 0xF525, 0xF281, 0xEFE4, 0xED4F,
	0xEAC0, 0xE839, 0xE5B9, 0xE33F, 0xE0CC, 0xDE60, 0xDBFB, 0xD99D,
	0xD744, 0xD4F3, 0xD2A8, 0xD063, 0xCE24, 0xCBEC, 0xC9B9, 0xC78D,
	0xC567, 0xC346, 0xC12C, 0xBF17, 0xBD08, 0xBAFF, 0xB8FB, 0xB6FD,
};

// C4 frequency factors in 16.16 of E5x, indexed by the finetune + 8
constexpr uint32 DT_FINETUNE_FACTORS[16] = {
	0xF1AC, 0xF315, 0xF46D, 0xF64B, 0xF829, 0xFA0F, 0xFBFD, 0xFD75,
	0x10000, 0x10187, 0x1030F, 0x10514, 0x106AC, 0x108D0, 0x10B05, 0x10C0F,
};

// Period factors in 0.16 of the arpeggio semitones
constexpr uint16 DT_ARPEGGIO_FACTORS[16] = {
	1548, 61852, 58375, 55094, 51997, 49074, 46315, 43712, 41255, 38936, 36747, 34682, 32732, 30892, 29156, 27517
};

// Half a sine of the vibrato and tremolo
constexpr uint8 DT_VIBRATO_SINE[32] = {
	0, 24, 49, 74, 97, 120, 141, 161, 180, 197, 212, 224, 235, 244, 250, 253,
	255, 253, 250, 244, 235, 224, 212, 197, 180, 161, 141, 120, 97, 74, 49, 24,
};

// Half a sine of the auto vibrato
constexpr uint8 DT_AUTO_VIBRATO_SINE[128] = {
	0, 6, 12, 18, 24, 31, 37, 43, 49, 55, 61, 68, 74, 79, 85, 91,
	97, 103, 109, 114, 120, 125, 131, 136, 141, 146, 151, 156, 161, 166, 171, 175,
	180, 184, 188, 193, 197, 201, 204, 208, 212, 215, 218, 221, 224, 227, 230, 233,
	235, 237, 240, 242, 244, 245, 247, 248, 250, 251, 252, 253, 253, 254, 254, 254,
	254, 254, 254, 254, 253, 253, 252, 251, 250, 248, 247, 245, 244, 242, 240, 237,
	235, 233, 230, 227, 224, 221, 218, 215, 212, 208, 204, 201, 197, 193, 188, 184,
	180, 175, 171, 166, 161, 156, 151, 146, 141, 136, 131, 125, 120, 114, 109, 103,
	97, 91, 85, 79, 74, 68, 61, 55, 49, 43, 37, 31, 24, 18, 12, 6,
};

// Linear amplitudes of the GUS volume table at master volume 50, 8192 at the top
constexpr uint16 DT_GUS_AMPLITUDES[256] = {
	32, 64, 96, 128, 160, 192, 224, 256, 289, 321, 353, 385, 417, 449, 481, 512,
	545, 577, 609, 641, 673, 705, 737, 770, 802, 834, 866, 898, 930, 962, 994, 1024,
	1058, 1090, 1122, 1154, 1186, 1218, 1250, 1283, 1315, 1347, 1379, 1411, 1443, 1475, 1507, 1539,
	1571, 1603, 1635, 1667, 1699, 1731, 1763, 1796, 1828, 1860, 1892, 1924, 1956, 1988, 2020, 2048,
	2084, 2116, 2148, 2180, 2212, 2244, 2276, 2309, 2341, 2373, 2405, 2437, 2469, 2501, 2533, 2565,
	2597, 2629, 2661, 2693, 2725, 2757, 2789, 2822, 2854, 2886, 2918, 2950, 2982, 3014, 3046, 3078,
	3110, 3142, 3174, 3206, 3238, 3270, 3302, 3335, 3367, 3399, 3431, 3463, 3495, 3527, 3559, 3591,
	3623, 3655, 3687, 3719, 3751, 3783, 3815, 3848, 3880, 3912, 3944, 3976, 4008, 4040, 4072, 4096,
	4136, 4168, 4200, 4232, 4264, 4296, 4328, 4361, 4393, 4425, 4457, 4489, 4521, 4553, 4585, 4617,
	4649, 4681, 4713, 4745, 4777, 4809, 4841, 4874, 4906, 4938, 4970, 5002, 5034, 5066, 5098, 5130,
	5162, 5194, 5226, 5258, 5290, 5322, 5354, 5387, 5419, 5451, 5483, 5515, 5547, 5579, 5611, 5643,
	5675, 5707, 5739, 5771, 5803, 5835, 5867, 5900, 5932, 5964, 5996, 6028, 6060, 6092, 6124, 6156,
	6188, 6220, 6252, 6284, 6316, 6348, 6380, 6413, 6445, 6477, 6509, 6541, 6573, 6605, 6637, 6669,
	6701, 6733, 6765, 6797, 6829, 6861, 6893, 6926, 6958, 6990, 7022, 7054, 7086, 7118, 7150, 7182,
	7214, 7246, 7278, 7310, 7342, 7374, 7406, 7439, 7471, 7503, 7535, 7567, 7599, 7631, 7663, 7695,
	7727, 7759, 7791, 7823, 7855, 7887, 7919, 7952, 7984, 8016, 8048, 8080, 8112, 8144, 8176, 8192,
};

// Instrument entry fields
enum
{
	DT_ENTRY_SAMPLE				= 0,
	DT_ENTRY_RANGE_END			= 1,
	DT_ENTRY_VOLUME				= 2,
	DT_ENTRY_VOLUME_FLAGS		= 3,
	DT_ENTRY_PAN				= 4,
	DT_ENTRY_PAN_FLAGS			= 5,
	DT_ENTRY_FADEOUT			= 6,
	DT_ENTRY_VIBRATO_SPEED		= 8,
	DT_ENTRY_VIBRATO_DEPTH		= 9,
	DT_ENTRY_VIBRATO_SWEEP		= 10,
	DT_ENTRY_VIBRATO_FORM		= 11,
	DT_ENTRY_FREQUENCY_FLAGS	= 13,
};

// ----------------------------------------------------------------
// Function:	DT_GetWave
// Description:	Returns the vibrato or tremolo value at the given position
// ----------------------------------------------------------------
static uint8 DT_GetWave(const uint8 Form, const uint8 Pos)
{
	if (Form == 0)
		return DT_VIBRATO_SINE[Pos & 0x1F];
	if (Form == 1)
		return uint8(Pos & 0x20 ? -((Pos & 0x1F) * 8) : (Pos & 0x1F) * 8);

	return 0xFF;
}

// ----------------------------------------------------------------
// Function:	DT_GetAutoVibratoWave
// Description:	Returns the auto vibrato value at the given position
// ----------------------------------------------------------------
static uint8 DT_GetAutoVibratoWave(const uint8 Form, const uint8 Pos)
{
	if (Form == 0)
		return DT_AUTO_VIBRATO_SINE[Pos & 0x7F];
	if (Form == 1)
		return uint8(Pos & 0x80 ? -((Pos & 0x7F) * 2) : (Pos & 0x7F) * 2);

	return 0xFF;
}

// ----------------------------------------------------------------
// Function:	FModuleChannel_DT
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel_DT::FModuleChannel_DT(FModuleSequencer_DT* pSequencer)
{
	m_pSequencer = pSequencer;
}

// ----------------------------------------------------------------
// Function:	ResetPattern
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::ResetPattern(FModuleState*)
{
	// Each new order clears the pattern loop row
	m_LoopRow = NO_LOOP_ROW;
}

// ----------------------------------------------------------------
// Function:	ProcessRow
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::ProcessRow(FModuleState* pState, const FModuleNote&)
{
	RunRow(pState->GetPattern(), pState->GetRow(), false);
}

// ----------------------------------------------------------------
// Function:	ProcessEffects
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::ProcessEffects(FModuleState* pState)
{
	if (pState->GetTick() == 0)
		RunRow(pState->GetPattern(), pState->GetLastRow(), true);
	else
		RunTick(pState->GetTick());
}

// ----------------------------------------------------------------
// Function:	ComputeFinalVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const
{
	const int Amplitude = DT_GUS_AMPLITUDES[m_GusVolume];
	const int Pan = m_VoicePan >> 3; // GUS pans with 16 positions

	rVolumeL = Amplitude * (15 - Pan) / 15;
	rVolumeR = Amplitude * Pan / 15;
}

// ----------------------------------------------------------------
// Function:	UpdateChannel
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::UpdateChannel()
{
	if (m_VoicePan == NO_VOICE_PAN)
		m_VoicePan = m_pSequencer->GetSong()->GetPan(GetChannel()) & 0x7F;

	m_FadeVolume = m_FadeVolume >= m_FadeStep ? uint16(m_FadeVolume - m_FadeStep) : 0;

	RunEnvelope(m_aEnvelopes[FModuleSong_DT::ENVELOPE_VOLUME], FModuleSong_DT::ENVELOPE_VOLUME);
	RunEnvelope(m_aEnvelopes[FModuleSong_DT::ENVELOPE_PAN], FModuleSong_DT::ENVELOPE_PAN);
	RunEnvelope(m_aEnvelopes[FModuleSong_DT::ENVELOPE_FREQUENCY], FModuleSong_DT::ENVELOPE_FREQUENCY);

	// Limit the pan envelope to the distance to the nearer side
	const uint8 Pan = m_pSequencer->GetPan(GetChannel()) & 0x7F;
	const int Range = Pan < 0x40 ? Pan : 0x80 - Pan;
	const int EnvelopePan = (m_aEnvelopes[FModuleSong_DT::ENVELOPE_PAN].m_Value >> 8) - 0x20;
	const uint8 GusPan = uint8(Pan + (sint8(EnvelopePan) * Range >> 5));
	if (GusPan != m_GusPan)
	{
		m_GusPan = GusPan;
		m_VoicePan = GusPan;
		FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
	}

	m_AutoVibratoSweep = uint8(FMin(m_AutoVibratoSweep + m_AutoVibratoSweepStep, 0xFF));
	m_AutoVibratoPos = uint8(m_AutoVibratoPos + m_AutoVibratoSpeed);

	const uint8 Wave = DT_GetAutoVibratoWave(m_AutoVibratoForm, m_AutoVibratoPos);
	const int Value = m_AutoVibratoDepth * (Wave * m_AutoVibratoSweep >> 8) >> 8;
	m_AutoVibrato = int16(m_AutoVibratoPos & 0x80 ? Value : -Value);
}

// ----------------------------------------------------------------
// Function:	UpdateVoice
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::UpdateVoice()
{
	const FModuleSong_DT* pSong = m_pSequencer->GetSong();

	if (m_bStart)
	{
		// Retrigger starts the voice with the loop E8x set
		m_iVoiceInstrument = m_iInstrument;
		m_iVoiceSample = m_iSample;
		m_Variant = m_iSample < FModuleSong_DT::MAX_SAMPLES ? GetControlVariant(m_iSample) : FModuleSong_DT::SAMPLE_VARIANT_NONE;

		const int iSongSample = GetSongSample(m_iSample, m_Variant);
		if (m_iSample < FModuleSong_DT::MAX_SAMPLES && m_iInstrument > 0 && IsValidInstrumentSample(m_iInstrument - 1, iSongSample))
		{
			SetActiveInstrumentSample(m_iInstrument - 1, iSongSample);
			SetTrigPosition(int(m_Offset / pSong->GetSampleHeader(m_iSample).GetSampleSize()));
			RetrigVoice();
		}
		else
		{
			StopVoice();
		}
	}
	else if (m_Offset != 0)
	{
		// Offset without a start stops the voice
		StopVoice();
	}
	else if (m_Control & CONTROL_CHANGED && IsPlaying())
	{
		// E8x changes the loop of the playing sample without a start
		const FModuleSong_DT::LSampleVariant Variant = GetControlVariant(m_iVoiceSample);
		const int iSongSample = GetSongSample(m_iVoiceSample, Variant);
		if (Variant != m_Variant && IsValidInstrumentSample(m_iVoiceInstrument - 1, iSongSample))
		{
			m_Variant = Variant;
			SwapActiveInstrumentSample(m_iVoiceInstrument - 1, iSongSample);
		}
	}

	m_bStart = false;
	m_Offset = 0;
	m_Control &= ~CONTROL_CHANGED;

	const uint32 Volume = m_pSequencer->GetPan(GetChannel()) & FModuleSong_DT::PAN_OFF ? 0 : m_Volume;
	const uint32 Faded = (Volume * m_pSequencer->GetMainVolume() * m_FadeVolume) >> 22;
	const uint8 GusVolume = uint8((m_aEnvelopes[FModuleSong_DT::ENVELOPE_VOLUME].m_Value >> 8) * Faded >> 8);
	if (GusVolume != m_GusVolume)
	{
		m_GusVolume = GusVolume;
		FlagMixerChange(F_MOD_MIXERCHANGE_VOLUME);
	}

	// Frequency envelope scales the period and the auto vibrato adds to it
	const uint32 GusRate = pSong->GetGusRate();
	const uint32 FrequencyEnvelope = m_aEnvelopes[FModuleSong_DT::ENVELOPE_FREQUENCY].m_Value >> 8;
	const uint32 Scaled = uint32(uint64(m_Period) * DT_FREQUENCY_ENVELOPE_FACTORS[FrequencyEnvelope & 0x3F]) >> 16;
	const uint32 Period = uint16(Scaled + uint16(m_AutoVibrato));
	const uint32 Frequency = Period != 0 ? uint32(DT_FREQUENCY_SCALE * m_C4Frequency / (Period * GusRate)) & DT_FREQUENCY_MASK : 0;
	const uint32 Rate = Frequency * GusRate / 1024;
	if (Rate != m_Rate)
	{
		m_Rate = Rate;
		FlagMixerChange(F_MOD_MIXERCHANGE_PERIOD);
	}

	const int Panning = (m_VoicePan >> 3) * 17;
	if (Panning != GetPanning())
		SetPanning(Panning);
}

// ----------------------------------------------------------------
// Function:	RunRow
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::RunRow(const int iPattern, const int Row, const bool bRepeat)
{
	LColumn& rColumn1 = m_aColumns[0];
	LColumn& rColumn2 = m_aColumns[1];

	m_TickVolume = m_Volume;

	// Restore period and volume before applying the new row effects
	if (rColumn1.m_Effect == EFFECT_VIBRATO || rColumn1.m_Effect == EFFECT_ARPEGGIO)
		m_Period = rColumn1.GetWord(0);
	if (rColumn2.m_Effect == EFFECT_TREMOLO || rColumn2.m_Effect == EFFECT_TREMOR)
		m_Volume = rColumn2.m_aData[0];

	const uint8* pCell = m_pSequencer->GetSong()->GetCell(iPattern, Row, GetChannel());
	if (bRepeat)
	{
		rColumn1.m_Effect = rColumn1.m_RowEffect;
		rColumn2.m_Effect = rColumn2.m_RowEffect;
	}
	else
	{
		ReadNote(pCell);
		rColumn1.m_Param = pCell[4];
		rColumn2.m_Param = pCell[5];
		rColumn1.m_Effect = rColumn1.m_RowEffect = pCell[3] & 0xF;
		rColumn2.m_Effect = rColumn2.m_RowEffect = pCell[3] >> 4;
	}

	RunRowEffect1(pCell);
	RunRowEffect2(pCell);

	if (m_NotePeriod != 0)
	{
		m_Period = m_NotePeriod;
		m_NotePeriod = 0;
	}
}

// ----------------------------------------------------------------
// Function:	RunTick
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::RunTick(const int Tick)
{
	m_TickVolume = m_Volume;
	RunTickEffect1(Tick);
	RunTickEffect2();
}

// ----------------------------------------------------------------
// Function:	ReadNote
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::ReadNote(const uint8* pCell)
{
	const FModuleSong_DT* pSong = m_pSequencer->GetSong();
	const uint8 Note = pCell[0];
	const uint8 iInstrument = pCell[1];

	if (iInstrument != 0)
	{
		m_iInstrument = iInstrument;
		uint16 Entry = uint16((iInstrument - 1) * FModuleSong_DT::INSTRUMENT_SIZE + FModuleSong_DT::INSTRUMENT_ENTRIES);
		if (Note != 0 && Note != NOTE_OFF && pSong->GetInstrumentByte(Entry) != 0)
		{
			while (pSong->GetInstrumentByte(uint16(Entry + DT_ENTRY_RANGE_END)) < Note - 1)
				Entry = uint16(Entry + FModuleSong_DT::INSTRUMENT_ENTRY_SIZE);
		}

		const auto Byte = [pSong, Entry](const int Field) { return pSong->GetInstrumentByte(uint16(Entry + Field)); };

		m_FadeSpeed = uint16(Byte(DT_ENTRY_FADEOUT) | Byte(DT_ENTRY_FADEOUT + 1) << 8);
		m_FadeVolume = DT_FADE_VOLUME;
		m_FadeStep = 0;
		m_AutoVibratoSpeed = Byte(DT_ENTRY_VIBRATO_SPEED);
		m_AutoVibratoDepth = Byte(DT_ENTRY_VIBRATO_DEPTH);
		m_AutoVibratoSweepStep = uint8(0xFF / FMax(1, FMin(Byte(DT_ENTRY_VIBRATO_SWEEP) + 1, 0xFF)));
		m_AutoVibratoForm = Byte(DT_ENTRY_VIBRATO_FORM);
		m_AutoVibratoPos = 0;
		m_AutoVibratoSweep = 0;

		LEnvelope& rVolume = m_aEnvelopes[FModuleSong_DT::ENVELOPE_VOLUME];
		LEnvelope& rPan = m_aEnvelopes[FModuleSong_DT::ENVELOPE_PAN];
		LEnvelope& rFrequency = m_aEnvelopes[FModuleSong_DT::ENVELOPE_FREQUENCY];
		rVolume.m_Value = uint16((rVolume.m_Value & 0xFF) | DT_VOLUME_ENVELOPE_START);
		rVolume.m_Step &= 0xFF00;
		rVolume.m_Ticks = 0;
		rPan.m_Value = uint16((rPan.m_Value & 0xFF) | DT_CENTRE_ENVELOPE_START);
		rPan.m_Step &= 0xFF00;
		rPan.m_Ticks = 0;
		rFrequency.m_Value = uint16((rFrequency.m_Value & 0xFF) | DT_CENTRE_ENVELOPE_START);
		rFrequency.m_Step &= 0xFF00;
		rFrequency.m_Ticks = 0;

		// Entry without a sample plays volume 0
		const uint8 VolumeFlags = Byte(DT_ENTRY_VOLUME_FLAGS);
		if (VolumeFlags & ENTRY_USED)
		{
			m_Volume = Byte(DT_ENTRY_SAMPLE) != 0 ? uint8(Byte(DT_ENTRY_VOLUME) - 1) : 0;
		}
		if (VolumeFlags & ENTRY_ENVELOPE)
			StartEnvelope(rVolume, VolumeFlags & ENTRY_ENVELOPE_MASK);

		// Pan of the entry becomes the pan of the channel
		const uint8 PanFlags = Byte(DT_ENTRY_PAN_FLAGS);
		if (PanFlags & ENTRY_USED)
			m_pSequencer->SetInstrumentPan(GetChannel(), Byte(DT_ENTRY_PAN));
		if (PanFlags & ENTRY_ENVELOPE)
			StartEnvelope(rPan, PanFlags & ENTRY_ENVELOPE_MASK);

		const uint8 FrequencyFlags = Byte(DT_ENTRY_FREQUENCY_FLAGS);
		if (FrequencyFlags & ENTRY_ENVELOPE)
			StartEnvelope(rFrequency, FrequencyFlags & ENTRY_ENVELOPE_MASK);

		m_iSample = uint8(Byte(DT_ENTRY_SAMPLE) - 1);
	}

	if (Note == NOTE_OFF)
	{
		for (LEnvelope& rEnvelope : m_aEnvelopes)
			rEnvelope.m_State = ENVELOPE_RELEASED;
		m_FadeStep = m_FadeSpeed;
		m_Note = 0;
	}
	else if (Note != 0)
	{
		// Note with tone portamento only sets the target
		m_Note = Note;
		m_NotePeriod = DT_PERIODS[Note - 1];
		if ((pCell[3] & 0xF) == EFFECT_TONE_PORTA)
			m_PortaTarget = m_NotePeriod;
		else
			StartSample();
	}

	if (pCell[2] != 0)
		m_Volume = uint8(pCell[2] - 1);
}

// ----------------------------------------------------------------
// Function:	StartSample
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::StartSample()
{
	m_Offset = 0;
	m_bStart = true;

	if (m_iSample >= FModuleSong_DT::MAX_SAMPLES)
	{
		m_Control = 0;
		m_C4Frequency = 0;
		m_SampleEnd = 0;
		return;
	}

	const FModuleSong_DT::LSampleHeader& Header = m_pSequencer->GetSong()->GetSampleHeader(m_iSample);
	m_Control = Header.Is16Bit() ? CONTROL_16BIT : 0;
	m_C4Frequency = Header.m_C4Frequency;
	m_SampleEnd = Header.m_Length != 0 ? Header.m_Length - 1 : 0;
	if (Header.m_LoopLength != 0)
	{
		m_Control |= Header.IsBidirectional() ? CONTROL_LOOP | CONTROL_BIDIRECTIONAL : CONTROL_LOOP;
		m_SampleEnd = FMin(m_SampleEnd, Header.m_LoopStart + Header.m_LoopLength);
	}
}

// ----------------------------------------------------------------
// Function:	RunRowEffect1
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::RunRowEffect1(const uint8* pCell)
{
	LColumn& rColumn = m_aColumns[0];
	const uint8 Param = rColumn.m_Param;

	switch (rColumn.m_Effect)
	{
		case EFFECT_PORTA_UP:
			DoPortamento(rColumn, Param, -1);
			break;
		case EFFECT_PORTA_DOWN:
			DoPortamento(rColumn, Param, 1);
			break;
		case EFFECT_TONE_PORTA:
		{
			// Speed is negative for a target below the period
			const uint8 Speed = GetMemory(m_PortaParam, Param);
			m_NotePeriod = 0;
			rColumn.SetWord(0, uint16(m_Period >= m_PortaTarget ? -(Speed << 3) : Speed << 3));
			break;
		}
		case EFFECT_VIBRATO:
		{
			// Vibrato also plays on the row and keeps the period for the row
			const uint8 Value = GetNibbleMemory(m_VibratoParam, Param);
			rColumn.m_aData[2] = Value >> 4;
			rColumn.m_aData[3] = Value & 0xF;
			rColumn.SetWord(0, m_NotePeriod != 0 ? m_NotePeriod : m_Period);
			DoVibrato(rColumn);
			m_NotePeriod = m_Period;
			break;
		}
		case EFFECT_ARPEGGIO:
		{
			const uint8 Value = GetMemory(m_ArpeggioParam, Param);
			const uint16 Period = m_NotePeriod != 0 ? m_NotePeriod : m_Period;
			rColumn.SetWord(0, Period);
			rColumn.SetWord(2, Value >> 4 != 0 ? uint16(Period * DT_ARPEGGIO_FACTORS[Value >> 4] >> 16) : Period);
			rColumn.SetWord(4, Value & 0xF ? uint16(Period * DT_ARPEGGIO_FACTORS[Value & 0xF] >> 16) : Period);
			break;
		}
		default:
			RunRowSharedEffect(rColumn, Param, pCell);
			break;
	}
}

// ----------------------------------------------------------------
// Function:	RunRowEffect2
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::RunRowEffect2(const uint8* pCell)
{
	LColumn& rColumn = m_aColumns[1];
	const uint8 Param = rColumn.m_Param;

	switch (rColumn.m_Effect)
	{
		case EFFECT_VOLUME_UP:
		case EFFECT_VOLUME_DOWN:
		{
			// E and F in the high nibble slide extra fine and fine on the row only
			const uint8 Value = GetMemory(m_VolumeSlideParam, Param);
			if (Value < 0xE0)
			{
				rColumn.m_aData[0] = Value;
				break;
			}

			const uint8 Step = uint8(Value >= 0xF0 ? (Value & 0xF) << 2 : Value & 0xF);
			if (rColumn.m_Effect == EFFECT_VOLUME_UP)
				AddVolume(Step);
			else
				SubtractVolume(Step);
			rColumn.m_Effect = EFFECT_NONE;
			break;
		}
		case EFFECT_MULTI_RETRIGGER:
			// Restarts the voice on the row, where I00 takes the last ticks
			rColumn.m_aData[3] = Param >> 4;
			rColumn.m_aData[1] = rColumn.m_aData[2] = GetMemory(m_RetriggerParam, Param & 0xF);
			m_bStart = true;
			break;
		case EFFECT_TREMOLO:
		{
			const uint8 Value = GetNibbleMemory(m_TremoloParam, Param);
			rColumn.m_aData[2] = Value >> 4;
			rColumn.m_aData[3] = Value & 0xF;
			rColumn.m_aData[0] = m_Volume;
			DoTremolo(rColumn);
			break;
		}
		case EFFECT_TREMOR:
		{
			const uint8 Value = GetMemory(m_TremorParam, Param);
			rColumn.m_aData[2] = Value >> 4;
			rColumn.m_aData[3] = uint8((Value & 0xF) + (Value >> 4));
			rColumn.m_aData[0] = m_Volume;
			rColumn.m_aData[1] = 0;
			break;
		}
		case EFFECT_TREMOR + 1:
			break;
		default:
			RunRowSharedEffect(rColumn, Param, pCell);
			break;
	}
}

// ----------------------------------------------------------------
// Function:	RunRowSharedEffect
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::RunRowSharedEffect(LColumn& rColumn, const uint8 Param, const uint8* pCell)
{
	// Pattern delay skips B, D and 9xx
	switch (rColumn.m_Effect)
	{
		case EFFECT_SET_BPM:
			m_pSequencer->DoSetTempo(Param);
			break;
		case EFFECT_SET_PAN:
			m_pSequencer->SetPan(GetChannel(), Param);
			break;
		case EFFECT_SET_ENVELOPE:
		{
			// 00 - 3F set the volume envelope, 40 - 7F the pan envelope and from 80 the frequency envelope
			rColumn.m_RowEffect = EFFECT_NONE;
			const int Kind = FMin(Param >> 6, 2);
			LEnvelope& rEnvelope = m_aEnvelopes[Kind];
			StartEnvelope(rEnvelope, uint8(Param - Kind * 0x40));
			rEnvelope.m_Value = uint16((rEnvelope.m_Value & 0xFF) | (Kind == FModuleSong_DT::ENVELOPE_VOLUME ? DT_VOLUME_ENVELOPE_START : DT_CENTRE_ENVELOPE_START));
			rEnvelope.m_Step &= 0xFF00;
			break;
		}
		case EFFECT_POSITION_JUMP:
			rColumn.m_RowEffect = EFFECT_NONE;
			m_pSequencer->DoPositionJump(Param);
			break;
		case EFFECT_MAIN_VOLUME:
			m_pSequencer->SetMainVolume(Param != 0 ? Param : 1);
			break;
		case EFFECT_PATTERN_BREAK:
			rColumn.m_RowEffect = EFFECT_NONE;
			m_pSequencer->DoPatternBreak(Param);
			break;
		case EFFECT_EXTENDED:
			rColumn.m_aData[0] = uint8((Param >> 4) * 2);
			RunRowExtended(rColumn, Param, pCell);
			break;
		case EFFECT_SET_SPEED:
			m_pSequencer->DoSetSpeed(Param);
			break;
	}
}

// ----------------------------------------------------------------
// Function:	RunRowExtended
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::RunRowExtended(LColumn& rColumn, const uint8 Param, const uint8* pCell)
{
	const uint8 Value = Param & 0xF;

	switch (Param >> 4)
	{
		case EXTENDED_PAN_LEFT:
		case EXTENDED_PAN_RIGHT:
			rColumn.m_aData[1] = GetMemory(m_PanSlideParam, Value);
			break;
		case EXTENDED_VIBRATO_WAVE:
			m_pSequencer->SetVibratoWave(Value & 3);
			break;
		case EXTENDED_SET_FINETUNE:
		{
			// Tunes the C4 frequency until the next start
			if (m_iSample < FModuleSong_DT::MAX_SAMPLES)
			{
				const uint32 C4Frequency = m_pSequencer->GetSong()->GetSampleHeader(m_iSample).m_C4Frequency;
				m_C4Frequency = uint32(uint64(C4Frequency) * DT_FINETUNE_FACTORS[(Value + 8) & 0xF]) >> 16;
			}
			break;
		}
		case EXTENDED_PATTERN_LOOP:
			// E60 sets the loop row to the row before the row variable
			rColumn.m_RowEffect = EFFECT_NONE;
			if (Value == 0)
			{
				m_LoopRow = uint16(m_pSequencer->GetRowVariable() - 1);
				break;
			}
			if (m_LoopCount == 0)
				m_LoopCount = uint8(Value + 1);
			if (--m_LoopCount != 0)
				m_pSequencer->DoPatternLoop(m_LoopRow);
			break;
		case EXTENDED_TREMOLO_WAVE:
			m_pSequencer->SetTremoloWave(Value & 3);
			break;
		case EXTENDED_SAMPLE_STATUS:
			// Without the loop the voice plays to the length of the sample
			m_Control = uint8((m_Control & CONTROL_16BIT) | (Value & 3) << 3 | CONTROL_CHANGED);
			if (!(m_Control & CONTROL_LOOP) && m_iSample < FModuleSong_DT::MAX_SAMPLES)
				m_SampleEnd = m_pSequencer->GetSong()->GetSampleHeader(m_iSample).m_Length;
			break;
		case EXTENDED_RETRIGGER:
			rColumn.m_aData[1] = rColumn.m_aData[2] = GetMemory(m_RetriggerParam, Value);
			m_bStart = true;
			break;
		case EXTENDED_MAIN_VOLUME_UP:
		case EXTENDED_MAIN_VOLUME_DOWN:
			rColumn.m_aData[1] = GetMemory(m_MainVolumeParam, Value);
			break;
		case EXTENDED_NOTE_CUT:
			SetNoteCut(rColumn, Value);
			break;
		case EXTENDED_NOTE_DELAY:
			// Delays the note with the period and volume, nothing without a note
			if (Value == 0 || m_NotePeriod == 0)
				break;
			rColumn.SetWord(2, m_NotePeriod);
			m_NotePeriod = 0;
			m_bStart = false;
			rColumn.m_aData[4] = m_Volume;
			m_Volume = m_TickVolume;
			SetNoteCut(rColumn, Value);
			break;
		case EXTENDED_PATTERN_DELAY:
			rColumn.m_RowEffect = EFFECT_NONE;
			m_pSequencer->DoPatternDelay(Value);
			break;
		case EXTENDED_SAMPLE_OFFSET:
		{
			// Offset is (param 1 & 0Fh) << 16 | param 2 << 8, up to the sample end
			const uint32 Offset = uint32(pCell[4] & 0xF) << 16 | uint32(pCell[5]) << 8;
			m_Offset = Offset < m_SampleEnd ? Offset : m_SampleEnd - 1;
			m_bStart = true;
			break;
		}
	}
}

// ----------------------------------------------------------------
// Function:	RunTickEffect1
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::RunTickEffect1(const int Tick)
{
	LColumn& rColumn = m_aColumns[0];

	switch (rColumn.m_Effect)
	{
		case EFFECT_PORTA_UP:
			if (m_Period != 0)
				m_Period = m_Period > rColumn.GetWord(0) ? uint16(m_Period - rColumn.GetWord(0)) : 1;
			break;
		case EFFECT_PORTA_DOWN:
			if (m_Period != 0)
				m_Period = uint16(FMin(m_Period + rColumn.GetWord(0), 0xFFFF));
			break;
		case EFFECT_TONE_PORTA:
		{
			// Period wraps in 16 bits and the slide ends at the target
			const uint16 Speed = rColumn.GetWord(0);
			if (Speed == 0)
				break;

			const uint16 Period = uint16(m_Period + Speed);
			const bool bReached = Speed & 0x8000 ? m_Period + Speed < 0x10000 || Period <= m_PortaTarget : Period >= m_PortaTarget;

			if (bReached)
			{
				rColumn.SetWord(0, 0);
				m_Period = m_PortaTarget;
			}
			else
			{
				m_Period = Period;
			}
			break;
		}
		case EFFECT_VIBRATO:
			DoVibrato(rColumn);
			break;
		case EFFECT_ARPEGGIO:
			m_Period = rColumn.GetWord((Tick % 3) * 2);
			break;
		case EFFECT_EXTENDED:
			RunTickExtended(rColumn);
			break;
	}
}

// ----------------------------------------------------------------
// Function:	RunTickEffect2
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::RunTickEffect2()
{
	LColumn& rColumn = m_aColumns[1];

	switch (rColumn.m_Effect)
	{
		case EFFECT_VOLUME_UP:
			AddVolume(rColumn.m_aData[0]);
			break;
		case EFFECT_VOLUME_DOWN:
			SubtractVolume(rColumn.m_aData[0]);
			break;
		case EFFECT_MULTI_RETRIGGER:
		{
			if (--rColumn.m_aData[2] != 0)
				break;

			rColumn.m_aData[2] = rColumn.m_aData[1];
			m_bStart = true;

			const uint8 Change = rColumn.m_aData[3];
			const uint8 Step = Change & 7;
			if (Step == 0)
				break;

			if (Step < 6)
			{
				if (Change < 8)
					SubtractVolume(uint8(2 << Step));
				else
					AddVolume(uint8(2 << Step));
			}
			else
			{
				// 6 and 7 are * 2/3 and * 1/2, E and F * 3/2 and * 2
				const int Small = Step == 6 ? 2 : 1;
				const int Large = Step == 6 ? 3 : 2;
				const int Multiplier = Change < 8 ? Small : Large;
				const int Divisor = Change < 8 ? Large : Small;
				const int Volume = m_Volume * Multiplier / Divisor;
				m_Volume = Volume < 0xFF ? uint8(Volume) : MAX_VOLUME;
			}
			break;
		}
		case EFFECT_TREMOLO:
			DoTremolo(rColumn);
			break;
		case EFFECT_TREMOR:
		{
			// On for x ticks and off up to x + y ticks
			const uint8 Count = uint8(rColumn.m_aData[1] + 1);
			if (Count < rColumn.m_aData[2])
			{
				rColumn.m_aData[1] = Count;
				m_Volume = rColumn.m_aData[0];
			}
			else if (Count < rColumn.m_aData[3])
			{
				rColumn.m_aData[1] = Count;
				m_Volume = 0;
			}
			else
			{
				rColumn.m_aData[1] = 0;
				m_Volume = rColumn.m_aData[0];
			}
			break;
		}
		case EFFECT_EXTENDED:
			RunTickExtended(rColumn);
			break;
	}
}

// ----------------------------------------------------------------
// Function:	RunTickExtended
// Description:	Run the E command selected on this row
// ----------------------------------------------------------------
void FModuleChannel_DT::RunTickExtended(LColumn& rColumn)
{
	switch (rColumn.m_aData[0] >> 1)
	{
		case EXTENDED_PAN_LEFT:
		{
			const uint8 Pan = m_pSequencer->GetPan(GetChannel()) & 0x7F;
			m_pSequencer->SetPan(GetChannel(), Pan > rColumn.m_aData[1] ? uint8(Pan - rColumn.m_aData[1]) : 0);
			break;
		}
		case EXTENDED_PAN_RIGHT:
		{
			const uint8 Pan = m_pSequencer->GetPan(GetChannel()) & 0x7F;
			m_pSequencer->SetPan(GetChannel(), uint8(FMin(Pan + rColumn.m_aData[1], 0x7F)));
			break;
		}
		case EXTENDED_RETRIGGER:
			if (--rColumn.m_aData[2] == 0)
			{
				rColumn.m_aData[2] = rColumn.m_aData[1];
				m_bStart = true;
			}
			break;
		case EXTENDED_MAIN_VOLUME_UP:
			m_pSequencer->SetMainVolume(uint8(FMin(m_pSequencer->GetMainVolume() + rColumn.m_aData[1], 0xFF)));
			break;
		case EXTENDED_MAIN_VOLUME_DOWN:
		{
			const uint8 Volume = m_pSequencer->GetMainVolume();
			m_pSequencer->SetMainVolume(Volume > rColumn.m_aData[1] ? uint8(Volume - rColumn.m_aData[1]) : 1);
			break;
		}
		case EXTENDED_NOTE_CUT:
			if (--rColumn.m_aData[1] == 0)
				m_Volume = 0;
			break;
		case EXTENDED_NOTE_DELAY:
			if (--rColumn.m_aData[1] == 0)
			{
				m_Period = rColumn.GetWord(2);
				m_Volume = rColumn.m_aData[4];
				m_bStart = true;
				m_Offset = 0;
			}
			break;
	}
}

// ----------------------------------------------------------------
// Function:	DoPortamento
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::DoPortamento(LColumn& rColumn, const uint8 Param, const int Direction)
{
	const uint8 Value = GetMemory(m_SlideParam, Param);
	if (Value < 0xE0)
	{
		rColumn.SetWord(0, uint16(Value << 3));
		return;
	}

	// E and F in the high nibble slide extra fine and fine on the row
	rColumn.m_Effect = EFFECT_NONE;
	const int Step = (Value >= 0xF0 ? (Value & 0xF) << 2 : Value & 0xF) * 2;
	uint16& rPeriod = m_NotePeriod != 0 ? m_NotePeriod : m_Period;
	if (rPeriod == 0)
		return;

	// Limit periods to 1 - FFFFh
	if (Direction < 0)
		rPeriod = rPeriod > Step ? uint16(rPeriod - Step) : 1;
	else
		rPeriod = uint16(FMin(rPeriod + Step, 0xFFFF));
}

// ----------------------------------------------------------------
// Function:	DoVibrato
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::DoVibrato(LColumn& rColumn)
{
	m_VibratoPos = uint8((m_VibratoPos + rColumn.m_aData[2]) & 0x3F);

	const uint8 Wave = DT_GetWave(m_pSequencer->GetVibratoWave(), m_VibratoPos);
	const uint16 Delta = uint16(Wave * rColumn.m_aData[3] >> 4);
	const uint16 Base = rColumn.GetWord(0);
	m_Period = uint16(m_VibratoPos & 0x20 ? Base - Delta : Base + Delta);
}

// ----------------------------------------------------------------
// Function:	DoTremolo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::DoTremolo(LColumn& rColumn)
{
	m_TremoloPos = uint8((m_TremoloPos + rColumn.m_aData[2]) & 0x3F);

	const uint8 Wave = DT_GetWave(m_pSequencer->GetTremoloWave(), m_TremoloPos);
	const int Delta = uint8(Wave * rColumn.m_aData[3] >> 5);
	const int Base = rColumn.m_aData[0];
	if (m_TremoloPos & 0x20)
		m_Volume = uint8(Base > Delta ? Base - Delta : 1);
	else
		m_Volume = uint8(FMin(Base + Delta, 0xFF));
}

// ----------------------------------------------------------------
// Function:	AddVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::AddVolume(const uint8 Value)
{
	m_Volume = uint8(FMin(m_Volume + Value, int(MAX_VOLUME)));
}

// ----------------------------------------------------------------
// Function:	SubtractVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::SubtractVolume(const uint8 Value)
{
	m_Volume = m_Volume > Value ? uint8(m_Volume - Value) : 0;
}

// ----------------------------------------------------------------
// Function:	SetNoteCut
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::SetNoteCut(LColumn& rColumn, const uint8 Ticks)
{
	const uint8 Speed = m_pSequencer->GetSpeed();
	const uint8 CutTicks = Ticks >= Speed ? uint8(Speed - 1) : Ticks;

	// At speed 1 cut silences delayed notes
	if (CutTicks < 1)
		m_Volume = 0;
	else
		rColumn.m_aData[1] = CutTicks;
}

// ----------------------------------------------------------------
// Function:	RunEnvelope
// Description:	Advance the envelope one tick and hold sustain until key off
// ----------------------------------------------------------------
void FModuleChannel_DT::RunEnvelope(LEnvelope& rEnvelope, const FModuleSong_DT::LEnvelope Kind)
{
	if (rEnvelope.m_State == ENVELOPE_SUSTAINED || rEnvelope.m_Ticks == 0)
		return;

	if (rEnvelope.m_Ticks > 1)
	{
		rEnvelope.m_Ticks--;
		rEnvelope.m_Value = uint16(rEnvelope.m_Value + rEnvelope.m_Step);
		return;
	}

	const uint8* pEnvelope = m_pSequencer->GetSong()->GetEnvelope(Kind, rEnvelope.m_iEnvelope);
	const uint8 Flags = pEnvelope[30];
	const uint8 Loop = pEnvelope[31];
	const uint8 LastPoint = rEnvelope.m_Point;

	if (Flags & 0x10 && LastPoint == (Flags & 0xF) && rEnvelope.m_State != ENVELOPE_RELEASED)
		rEnvelope.m_State = ENVELOPE_SUSTAINED;

	// Loop goes back from the end point to the start point
	const uint8 Point = uint8((Flags & 0x20 && LastPoint == Loop >> 4 ? Loop & 0xF : LastPoint) + 1);
	rEnvelope.m_Point = Point;
	rEnvelope.m_Value = uint16(pEnvelope[Point * 2 - 1] << 8);

	if (Point >= DT_ENVELOPE_POINTS || pEnvelope[Point * 2] == 0)
	{
		rEnvelope.m_Ticks = 0;
		return;
	}

	const int Ticks = pEnvelope[Point * 2];
	const int Distance = int16(uint16((pEnvelope[Point * 2 + 1] << 8) - rEnvelope.m_Value));
	rEnvelope.m_Ticks = uint8(Ticks);
	rEnvelope.m_Step = uint16(Distance / Ticks);
}

// ----------------------------------------------------------------
// Function:	StartEnvelope
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_DT::StartEnvelope(LEnvelope& rEnvelope, const uint8 iEnvelope)
{
	rEnvelope.m_iEnvelope = iEnvelope;
	rEnvelope.m_State = 0;
	rEnvelope.m_Point = 0;
	rEnvelope.m_Ticks = 1;
}

// ----------------------------------------------------------------
// Function:	GetControlVariant
// Description:	N/A
// ----------------------------------------------------------------
FModuleSong_DT::LSampleVariant FModuleChannel_DT::GetControlVariant(const int iSample) const
{
	const FModuleSong_DT::LSampleHeader& Header = m_pSequencer->GetSong()->GetSampleHeader(iSample);
	const bool bLoop = (m_Control & CONTROL_LOOP) != 0;
	const bool bBidirectional = bLoop && (m_Control & CONTROL_BIDIRECTIONAL) != 0;
	if (bLoop == (Header.m_LoopLength != 0) && bBidirectional == (bLoop && Header.IsBidirectional()))
		return FModuleSong_DT::SAMPLE_VARIANT_NONE;
	if (!bLoop)
		return FModuleSong_DT::SAMPLE_VARIANT_NO_LOOP;

	return bBidirectional ? FModuleSong_DT::SAMPLE_VARIANT_BIDIRECTIONAL : FModuleSong_DT::SAMPLE_VARIANT_FORWARD;
}

// ----------------------------------------------------------------
// Function:	GetMemory
// Description:	N/A
// ----------------------------------------------------------------
uint8 FModuleChannel_DT::GetMemory(uint8& rMemory, const uint8 Param)
{
	if (Param != 0)
		rMemory = Param;

	return rMemory;
}

// ----------------------------------------------------------------
// Function:	GetNibbleMemory
// Description:	N/A
// ----------------------------------------------------------------
uint8 FModuleChannel_DT::GetNibbleMemory(uint8& rMemory, const uint8 Param)
{
	const uint8 Low = Param & 0x0F ? Param & 0x0F : rMemory & 0x0F;
	const uint8 High = Param & 0xF0 ? Param & 0xF0 : rMemory & 0xF0;
	const uint8 Value = uint8(High | Low);

	rMemory = Value;

	return Value;
}
