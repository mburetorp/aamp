// ----------------------------------------------------------------
// File: mod_channel_it.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/math/math.h>
#include "mod_channel_it.h"
#include "mod_virtualchannel_it.h"
#include "mod_sequencer_it.h"

// Note -> 16.16 frequency multiplier from the IT2 pitch table
// Formula: round(2^((i - 60) / 12) * 65536)
constexpr uint32 IT_PITCH_TABLE[120] = {
	   2048,    2170,    2299,    2435,    2580,    2734,    2896,    3069,    3251,    3444,    3649,    3866,
	   4096,    4340,    4598,    4871,    5161,    5468,    5793,    6137,    6502,    6889,    7298,    7732,
	   8192,    8679,    9195,    9742,   10321,   10935,   11585,   12274,   13004,   13777,   14596,   15464,
	  16384,   17358,   18390,   19484,   20643,   21870,   23170,   24548,   26008,   27554,   29193,   30929,
	  32768,   34716,   36781,   38968,   41285,   43740,   46341,   49097,   52016,   55109,   58386,   61858,
	  65536,   69433,   73562,   77936,   82570,   87480,   92682,   98193,  104032,  110218,  116772,  123715,
	 131072,  138866,  147123,  155872,  165140,  174960,  185364,  196386,  208064,  220436,  233544,  247431,
	 262144,  277732,  294247,  311744,  330281,  349920,  370728,  392772,  416128,  440872,  467088,  494862,
	 524288,  555464,  588493,  623487,  660561,  699841,  741455,  785544,  832255,  881744,  934175,  989724,
	1048576, 1110928, 1176987, 1246974, 1321123, 1399681, 1482910, 1571089, 1664511, 1763488, 1868350, 1979448
};

// Tone portamento speed of the volume column Gx (x = 1 - 9)
constexpr uint8 IT_SLIDE_TABLE[9] = { 1, 4, 8, 16, 32, 64, 96, 128, 255 };

// ----------------------------------------------------------------
// Function:	FModuleChannel_IT
// Description:	N/A
// ----------------------------------------------------------------
FModuleChannel_IT::FModuleChannel_IT(FModuleSequencer_IT* pSequencer, int iChannel)
{
	const FModuleSong_IT* pSong = pSequencer->GetSong();
	const int Panning = pSong->GetInitialPanning(iChannel);

	m_pSequencer = pSequencer;
	m_ChannelPan = uint8(Panning & 0x7F);
	m_ChannelVolume = uint8(pSong->GetInitialChannelVolume(iChannel));
	m_bMuted = (Panning & 0x80) != 0;
}

// ----------------------------------------------------------------
// Function:	ProcessRow
// Description:	UpdateNoteData in IT
// ----------------------------------------------------------------
void FModuleChannel_IT::ProcessRow(FModuleState*, const FModuleNote& Note)
{
	m_Flags &= ~(FLAG_UPDATE_EFFECT | FLAG_ALWAYS_UPDATE_EFFECT | FLAG_ROW_UPDATED | FLAG_UPDATE_VOLCOL);

	// IT runs a present empty cell but not an absent one
	if (!Note.HasMask(FModuleNote::MASK_PRESENT))
		return;

	SkipNote(Note);

	if (Note.HasMask(FModuleNote::MASK_EFFECT))
	{
		m_Cmd = Note.m_Effect;
		m_CmdValue = Note.m_EffectParam;
	}
	else
	{
		m_Cmd = 0;
		m_CmdValue = 0;
	}

	m_NotePackMask = 0;
	if (Note.HasMask(FModuleNote::MASK_NOTE))
		m_NotePackMask |= MASK_NOTE;
	if (Note.HasMask(FModuleNote::MASK_INSTRUMENT))
		m_NotePackMask |= MASK_INSTRUMENT;
	if (Note.HasMask(FModuleNote::MASK_VOLUME_COLUMN))
		m_NotePackMask |= MASK_VOLUME_COLUMN;
	if (Note.HasMask(FModuleNote::MASK_EFFECT))
		m_NotePackMask |= MASK_EFFECT;

	PreInitCommand();
}

// ----------------------------------------------------------------
// Function:	ProcessEffects
// Description:	UpdateData in IT
// ----------------------------------------------------------------
void FModuleChannel_IT::ProcessEffects(FModuleState* pState)
{
	if (pState->GetTick() == 0)
	{
		// Repeated row of a pattern delay runs the command again
		if ((m_Flags & FLAG_ROW_UPDATED) && (m_NotePackMask & MASK_EFFECT))
		{
			const uint8 NotePackMask = m_NotePackMask;
			m_NotePackMask &= MASK_EFFECT;
			InitCommand();
			m_NotePackMask = NotePackMask;
		}

		return;
	}

	if ((m_Flags & FLAG_CHANNEL_ON) && (m_Flags & FLAG_UPDATE_VOLCOL))
		UpdateVolumeEffect();

	if ((m_Flags & (FLAG_UPDATE_EFFECT | FLAG_ALWAYS_UPDATE_EFFECT)) && (m_Flags & (FLAG_ALWAYS_UPDATE_EFFECT | FLAG_CHANNEL_ON)))
		UpdateCommand();
}

// ----------------------------------------------------------------
// Function:	SkipNote
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::SkipNote(const FModuleNote& Note)
{
	if (Note.HasMask(FModuleNote::MASK_NOTE))
		m_RawNote = ToITNote(Note.m_NoteNumber);

	if (Note.HasMask(FModuleNote::MASK_INSTRUMENT))
		m_Instrument = uint8(Note.m_iInstrument + 1);
	if (Note.HasMask(FModuleNote::MASK_VOLUME_COLUMN))
		m_RawVolumeColumn = Note.m_VolumeColumn;
}

// ----------------------------------------------------------------
// Function:	PreInitCommand
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::PreInitCommand()
{
	if (m_NotePackMask & (MASK_NOTE | MASK_INSTRUMENT))
	{
		if (!m_pSequencer->IsInstrumentMode() || m_RawNote >= F_MOD_MAX_NOTES || m_Instrument == 0)
		{
			m_TranslatedNote = m_RawNote;
			m_Sample = m_Instrument;
		}
		else
		{
			// Instrument that is not in the song plays no sample
			const FModuleInstrument_IT* pInstrument = GetInstrument(m_Instrument);
			m_TranslatedNote = pInstrument != nullptr ? ToITNote(pInstrument->GetKeyboardNote(m_RawNote)) : 0;
			m_Sample = 0;

			// Play samples on MIDI channels above 128 even though IT2 sends them to MIDI
			const int MIDIChannel = pInstrument != nullptr ? pInstrument->m_MIDIChannel : 0;
			if (pInstrument != nullptr && (MIDIChannel == 0 || MIDIChannel > 128))
			{
				const int iSample = pInstrument->GetSampleIndexForNote(m_RawNote);
				m_Sample = iSample == FModuleInstrument::KEYBOARD_NO_SAMPLE ? 0 : uint8(iSample + 1);
			}

			if (m_Sample == 0)
				return;
		}
	}

	InitCommand();

	m_Flags |= FLAG_ROW_UPDATED;

	MuteSlave();
}

// ----------------------------------------------------------------
// Function:	MuteSlave
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::MuteSlave()
{
	if (m_bMuted && (m_Flags & FLAG_CHANNEL_ON))
		m_pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_CHANNEL_MUTED;
}

// ----------------------------------------------------------------
// Function:	InitCommand
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommand()
{
	switch (m_Cmd & 31)
	{
		case CMD_SET_SPEED:
			InitCommandA();
			break;
		case CMD_JUMP_TO_ORDER:
			InitCommandB();
			break;
		case CMD_BREAK_TO_ROW:
			InitCommandC();
			break;
		case CMD_VOLUME_SLIDE:
			InitCommandD();
			break;
		case CMD_PORTA_DOWN:
			InitCommandE();
			break;
		case CMD_PORTA_UP:
			InitCommandF();
			break;
		case CMD_TONE_PORTA:
			InitCommandG();
			break;
		case CMD_VIBRATO:
			InitCommandH();
			break;
		case CMD_TREMOR:
			InitCommandI();
			break;
		case CMD_ARPEGGIO:
			InitCommandJ();
			break;
		case CMD_VIBRATO_VOLUME_SLIDE:
			InitCommandK();
			break;
		case CMD_TONE_PORTA_VOLUME_SLIDE:
			InitCommandL();
			break;
		case CMD_SET_CHANNEL_VOLUME:
			InitCommandM();
			break;
		case CMD_CHANNEL_VOLUME_SLIDE:
			InitCommandN();
			break;
		case CMD_SAMPLE_OFFSET:
			InitCommandO();
			break;
		case CMD_PANNING_SLIDE:
			InitCommandP();
			break;
		case CMD_RETRIG:
			InitCommandQ();
			break;
		case CMD_TREMOLO:
			InitCommandR();
			break;
		case CMD_SPECIAL:
			InitCommandS();
			break;
		case CMD_TEMPO:
			InitCommandT();
			break;
		case CMD_FINE_VIBRATO:
			InitCommandU();
			break;
		case CMD_SET_GLOBAL_VOLUME:
			InitCommandV();
			break;
		case CMD_GLOBAL_VOLUME_SLIDE:
			InitCommandW();
			break;
		case CMD_SET_PANNING:
			InitCommandX();
			break;
		case CMD_PANBRELLO:
			InitCommandY();
			break;
		case CMD_MIDI_MACRO:
			InitCommandZ();
			break;
		default:
			InitNoCommand();
			break;
	}
}

// ----------------------------------------------------------------
// Function:	UpdateCommand
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::UpdateCommand()
{
	switch (m_Cmd & 31)
	{
		case CMD_VOLUME_SLIDE:
			CommandD();
			break;
		case CMD_PORTA_DOWN:
			CommandE();
			break;
		case CMD_PORTA_UP:
			CommandF();
			break;
		case CMD_TONE_PORTA:
			CommandG();
			break;
		case CMD_VIBRATO:
		case CMD_FINE_VIBRATO:
			CommandH();
			break;
		case CMD_TREMOR:
			CommandI();
			break;
		case CMD_ARPEGGIO:
			CommandJ();
			break;
		case CMD_VIBRATO_VOLUME_SLIDE:
			CommandK();
			break;
		case CMD_TONE_PORTA_VOLUME_SLIDE:
			CommandL();
			break;
		case CMD_CHANNEL_VOLUME_SLIDE:
			CommandN();
			break;
		case CMD_PANNING_SLIDE:
			CommandP();
			break;
		case CMD_RETRIG:
			CommandQ();
			break;
		case CMD_TREMOLO:
			CommandR();
			break;
		case CMD_SPECIAL:
			CommandS();
			break;
		case CMD_TEMPO:
			CommandT();
			break;
		case CMD_GLOBAL_VOLUME_SLIDE:
			CommandW();
			break;
		case CMD_PANBRELLO:
			CommandY();
			break;
		default:
			break;
	}
}

// ----------------------------------------------------------------
// Function:	InitNoCommand
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitNoCommand()
{
	uint8 Flags = uint8(m_Flags & 0xFF);

	if (!(m_NotePackMask & (MASK_NOTE | MASK_INSTRUMENT)))
	{
		NoOldEffect(Flags);
		return;
	}

	if (m_TranslatedNote >= F_MOD_MAX_NOTES)
	{
		if (Flags & FLAG_CHANNEL_ON)
		{
			FModuleVirtualChannel_IT* pSlave = m_pSlave;

			if (m_TranslatedNote == NOTE_OFF)
			{
				pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_NOTE_OFF;
				InitNoCommand11(pSlave, Flags);
				return;
			}
			else if (m_TranslatedNote == NOTE_CUT)
			{
				// Mix the slave once more for the IT2 volume ramp
				Flags &= ~FLAG_CHANNEL_ON;
				pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_NOTE_STOP;
			}
			else
			{
				pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_FADEOUT;
			}
		}

		NoOldEffect(Flags);
		return;
	}

	// Instrument without a note keeps playing the note
	if ((Flags & FLAG_CHANNEL_ON) && !(m_NotePackMask & MASK_NOTE) && m_pSlave->m_Note == m_RawNote && m_pSlave->m_Instrument == m_Instrument)
	{
		NoOldEffect(Flags);
		return;
	}

	// Tone portamento in the volume column slides to the note
	const bool bVolumeColumnPorta = m_RawVolumeColumn >= 193 && m_RawVolumeColumn <= 202;
	if ((m_NotePackMask & MASK_VOLUME_COLUMN) && bVolumeColumnPorta && (m_Flags & FLAG_CHANNEL_ON))
	{
		InitVolumeEffect();
		return;
	}

	FModuleVirtualChannel_IT* pSlave = AllocateChannel(Flags);
	if (pSlave == nullptr)
	{
		NoOldEffect(Flags);
		return;
	}

	const FModuleSample& Sample = *pSlave->m_pSample;

	pSlave->m_Volume = pSlave->m_VolumeSet = m_VolumeSet;

	// IT2 also sets the pan that effects return to
	if (!m_pSequencer->IsInstrumentMode() && Sample.m_bPanning)
		m_ChannelPan = pSlave->m_Pan = pSlave->m_PanSet = Sample.m_Panning;

	pSlave->m_SamplingPosition = 0;
	pSlave->m_Frac32 = 0;
	pSlave->m_Frequency = pSlave->m_FrequencySet = uint32(uint64(uint32(Sample.m_FineTune)) * IT_PITCH_TABLE[m_TranslatedNote] >> 16);

	Flags |= FLAG_CHANNEL_ON;
	Flags &= ~FLAG_PITCH_SLIDE_ONGOING;

	InitNoCommand11(pSlave, Flags);
}

// ----------------------------------------------------------------
// Function:	NoOldEffect
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::NoOldEffect(uint8 Flags)
{
	uint8 Volume = m_RawVolumeColumn;

	if (!(m_NotePackMask & MASK_VOLUME_COLUMN) || Volume > 64)
	{
		// 128 - 192 sets the pan
		if ((m_NotePackMask & MASK_VOLUME_COLUMN) && (Volume & 0x7F) < 65)
		{
			m_Flags = uint16((m_Flags & 0xFF00) | Flags);
			SetPan(Volume - 128);
		}

		const FModuleSong_IT* pSong = GetSong();
		if (!(m_NotePackMask & MASK_INSTRUMENT) || m_Sample == 0)
		{
			InitNoCommand3(Flags);
			return;
		}

		// Use the default sample volume or 64 if the sample is missing
		Volume = m_Sample <= pSong->GetNumSamples() ? pSong->GetSample(m_Sample - 1).m_Volume : 64;
	}

	m_VolumeSet = Volume;

	if (Flags & FLAG_CHANNEL_ON)
	{
		m_pSlave->m_Volume = m_pSlave->m_VolumeSet = Volume;
		m_pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_RECALC_VOLUME;
	}

	InitNoCommand3(Flags);
}

// ----------------------------------------------------------------
// Function:	InitNoCommand3
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitNoCommand3(uint8 Flags)
{
	// Flags of the row replace the flag that a new instrument note set
	const bool bApplyRandomVolume = (m_Flags & FLAG_APPLY_RANDOM_VOLUME) != 0;

	m_Flags = uint16((m_Flags & 0xFF00) | Flags);

	if (bApplyRandomVolume)
		ApplyRandomValues();

	InitVolumeEffect();
}

// ----------------------------------------------------------------
// Function:	InitNoCommand11
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitNoCommand11(FModuleVirtualChannel_IT* pSlave, uint8 Flags)
{
	pSlave->GetLoopInformation();

	if (!(m_NotePackMask & (MASK_INSTRUMENT | MASK_VOLUME_COLUMN)))
	{
		InitNoCommand3(Flags);
		return;
	}

	// Old effects restart the instrument of a note off with an instrument
	if (m_pSequencer->IsInstrumentMode() && HasSongFlag(SONG_FLAG_OLD_EFFECTS) && (m_NotePackMask & MASK_INSTRUMENT) && m_Instrument != 255)
	{
		const FModuleInstrument_IT* pInstrument = GetInstrument(m_Instrument);
		if (pInstrument != nullptr)
		{
			pSlave->m_FadeOut = 1024;
			InitPlayInstrument(pSlave, pInstrument);
		}
	}

	NoOldEffect(Flags);
}

// ----------------------------------------------------------------
// Function:	SetPan
// Description:	InitCommandX2 in IT
// ----------------------------------------------------------------
void FModuleChannel_IT::SetPan(int Pan)
{
	if (m_Flags & FLAG_CHANNEL_ON)
	{
		m_pSlave->m_Pan = m_pSlave->m_PanSet = uint8(Pan);
		m_pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_RECALC_PAN | FModuleVirtualChannel_IT::FLAG_UPDATE_MIXER_VOLUME;
	}

	m_ChannelPan = uint8(Pan);
}

// ----------------------------------------------------------------
// Function:	SetVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::SetVolume(FModuleVirtualChannel_IT* pSlave, int Volume)
{
	pSlave->m_Volume = pSlave->m_VolumeSet = m_VolumeSet = uint8(Volume);
	pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_RECALC_VOLUME;
}

// ----------------------------------------------------------------
// Function:	SetChannelVolume
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::SetChannelVolume(int Volume)
{
	if (m_Flags & FLAG_CHANNEL_ON)
	{
		m_pSlave->m_ChannelVolume = uint8(Volume);
		m_pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_RECALC_VOLUME;
	}

	m_ChannelVolume = uint8(Volume);
}

// ----------------------------------------------------------------
// Function:	AllocateChannel
// Description:	N/A
// ----------------------------------------------------------------
FModuleVirtualChannel_IT* FModuleChannel_IT::AllocateChannel(uint8& rFlags)
{
	m_pSequencer->SetLastSlave(nullptr);

	if (!m_pSequencer->IsInstrumentMode() || m_Instrument == 255)
		return AllocateChannelSample(rFlags);

	const FModuleInstrument_IT* pInstrument = GetInstrument(m_Instrument);
	if (pInstrument == nullptr)
		return nullptr;

	const int nSlaves = m_pSequencer->GetNumSlaves();
	FModuleVirtualChannel_IT* pSlave = nullptr;
	uint8 NNA = 0;

	// Carry envelopes to the next note on the same instrument and release the slave unless the new note action cuts it
	if (rFlags & FLAG_CHANNEL_ON)
	{
		pSlave = m_pSlave;
		if (pSlave->m_pInstrument == pInstrument)
			m_pSequencer->SetLastSlave(pSlave);

		NNA = pSlave->m_NNA;
		if (NNA != FModuleInstrument_IT::NNA_CUT)
			pSlave->m_HostChannelNum |= FModuleVirtualChannel_IT::HOST_DISOWNED;
	}

	// Check for duplicates because a match can trigger another new note action
	for (;;)
	{
		if (pSlave != nullptr)
		{
			if (NNA != FModuleInstrument_IT::NNA_CUT && pSlave->m_VolumeSet > 0 && pSlave->m_ChannelVolume > 0 && pSlave->m_SampleVolume > 0)
			{
				if (NNA == FModuleInstrument_IT::NNA_NOTE_OFF)
				{
					pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_NOTE_OFF;
					pSlave->GetLoopInformation();
				}
				else if (NNA >= FModuleInstrument_IT::NNA_NOTE_FADE)
				{
					pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_FADEOUT;
				}
			}
			else
			{
				// Mix the cut slave once more for the IT2 volume ramp
				pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_NOTE_STOP;
				pSlave->m_HostChannelNum |= FModuleVirtualChannel_IT::HOST_DISOWNED;
				break;
			}
		}

		const FModuleInstrument_IT::LDuplicateCheckType DCT = pInstrument->m_DuplicateCheckType;
		if (DCT == FModuleInstrument_IT::DCT_OFF)
			break;

		// Note compare uses the pattern note, not the note of the keyboard
		uint8 DCValue;
		if (DCT == FModuleInstrument_IT::DCT_NOTE)
		{
			DCValue = m_RawNote;
		}
		else if (DCT == FModuleInstrument_IT::DCT_INSTRUMENT)
		{
			DCValue = m_Instrument;
		}
		else
		{
			DCValue = uint8(m_Sample - 1);
			if (int8(DCValue) < 0)
				break;
		}

		pSlave = DuplicateCheck(pInstrument, DCValue);
		if (pSlave == nullptr)
			break;

		// Duplicate note gets the action of the duplicate check and is not checked again
		if (pInstrument->m_DuplicateCheckAction == FModuleInstrument_IT::DCA_CUT)
		{
			NNA = FModuleInstrument_IT::NNA_CUT;
		}
		else
		{
			pSlave->m_DCT = FModuleInstrument_IT::DCT_OFF;
			pSlave->m_DCA = FModuleInstrument_IT::DCA_CUT;
			NNA = uint8(pInstrument->m_DuplicateCheckAction + 1);
		}
	}

	// Slave that is off
	for (int i = 0; i < nSlaves; i++)
	{
		FModuleVirtualChannel_IT* pFree = m_pSequencer->GetSlave(i);
		if (!(pFree->m_Flags & FModuleVirtualChannel_IT::FLAG_CHAN_ON))
			return AllocateChannelInstrument(pFree, pInstrument, rFlags);
	}

	// Prefer the quietest released slave of the most widely shared sample (3+ voices)
	constexpr int MAX_TRACKED_SAMPLES = 100;
	uint8 aCount[MAX_TRACKED_SAMPLES] = {};
	uint8 aVolume[MAX_TRACKED_SAMPLES];
	FModuleVirtualChannel_IT* apLocation[MAX_TRACKED_SAMPLES] = {};
	FMemory::Fill(aVolume, sizeof(aVolume), 255);

	for (int i = 0; i < nSlaves; i++)
	{
		FModuleVirtualChannel_IT* pTest = m_pSequencer->GetSlave(i);
		if (pTest->m_iSample < 0 || pTest->m_iSample >= MAX_TRACKED_SAMPLES)
			continue;

		aCount[pTest->m_iSample]++;
		if ((pTest->m_HostChannelNum & FModuleVirtualChannel_IT::HOST_DISOWNED) && pTest->m_FinalVolume128 < aVolume[pTest->m_iSample])
		{
			apLocation[pTest->m_iSample] = pTest;
			aVolume[pTest->m_iSample] = pTest->m_FinalVolume128;
		}
	}

	pSlave = nullptr;
	uint8 Count = 2;
	for (int i = 0; i < MAX_TRACKED_SAMPLES; i++)
	{
		if (aCount[i] > Count)
		{
			Count = aCount[i];
			pSlave = apLocation[i];
		}
	}

	if (pSlave != nullptr)
		return AllocateChannelInstrument(pSlave, pInstrument, rFlags);

	// Try hosts with the most slaves first and reuse a quiet slave with a shared sample
	uint8 aHostCount[F_MOD_MAX_CHANNELS] = {};
	for (int i = 0; i < nSlaves; i++)
		aHostCount[m_pSequencer->GetSlave(i)->m_HostChannelNum & 63]++;

	uint8 LowestVolume;
	for (;;)
	{
		uint8 HostChannelNum = 0;
		Count = 1;
		for (int i = 0; i < F_MOD_MAX_CHANNELS; i++)
		{
			if (aHostCount[i] > Count)
			{
				Count = aHostCount[i];
				HostChannelNum = uint8(i);
			}
		}

		// Otherwise the softest slave that has been let go
		if (Count <= 1)
		{
			pSlave = nullptr;
			LowestVolume = 255;
			for (int i = 0; i < nSlaves; i++)
			{
				FModuleVirtualChannel_IT* pTest = m_pSequencer->GetSlave(i);
				if ((pTest->m_HostChannelNum & FModuleVirtualChannel_IT::HOST_DISOWNED) && pTest->m_FinalVolume128 <= LowestVolume)
				{
					pSlave = pTest;
					LowestVolume = pTest->m_FinalVolume128;
				}
			}

			if (pSlave == nullptr)
			{
				rFlags &= ~FLAG_CHANNEL_ON;
				return nullptr;
			}

			return AllocateChannelInstrument(pSlave, pInstrument, rFlags);
		}

		HostChannelNum |= FModuleVirtualChannel_IT::HOST_DISOWNED;
		pSlave = nullptr;
		LowestVolume = 255;
		const int16 TargetSample = uint8(m_Sample - 1);

		for (int i = 0; i < nSlaves; i++)
		{
			FModuleVirtualChannel_IT* pTest = m_pSequencer->GetSlave(i);
			if (pTest->m_HostChannelNum != HostChannelNum || pTest->m_FinalVolume128 >= LowestVolume)
				continue;

			if (pTest->m_iSample == TargetSample)
			{
				pSlave = pTest;
				LowestVolume = pTest->m_FinalVolume128;
				continue;
			}

			// Sample of the slave is hidden while the other slaves are searched for it
			const int16 iSample = pTest->m_iSample;
			pTest->m_iSample = 255;

			for (int j = 0; j < nSlaves; j++)
			{
				const FModuleVirtualChannel_IT* pOther = m_pSequencer->GetSlave(j);
				if (pOther->m_iSample == TargetSample || pOther->m_iSample == iSample)
				{
					pSlave = pTest;
					LowestVolume = pTest->m_FinalVolume128;
					break;
				}
			}

			pTest->m_iSample = iSample;
		}

		if (pSlave != nullptr)
			break;

		aHostCount[HostChannelNum & 63] = 0;
	}

	// Softest slave that has been let go of the same sample
	LowestVolume = 255;
	for (int i = 0; i < nSlaves; i++)
	{
		FModuleVirtualChannel_IT* pTest = m_pSequencer->GetSlave(i);
		if (pTest->m_iSample == pSlave->m_iSample && (pTest->m_HostChannelNum & FModuleVirtualChannel_IT::HOST_DISOWNED) && pTest->m_FinalVolume128 < LowestVolume)
		{
			pSlave = pTest;
			LowestVolume = pTest->m_FinalVolume128;
		}
	}

	return AllocateChannelInstrument(pSlave, pInstrument, rFlags);
}

// ----------------------------------------------------------------
// Function:	AllocateChannelSample
// Description:	N/A
// ----------------------------------------------------------------
FModuleVirtualChannel_IT* FModuleChannel_IT::AllocateChannelSample(uint8& rFlags)
{
	// Two voices of the audio player fade out the old note in place of the slave copy of IT2
	FModuleVirtualChannel_IT* pSlave = m_pSequencer->GetSlave(GetChannel());

	m_pSlave = pSlave;
	pSlave->m_pHost = this;
	pSlave->m_HostChannelNum = uint8(GetChannel());
	pSlave->SetChannel(GetChannel());
	pSlave->m_ChannelVolume = m_ChannelVolume;
	pSlave->m_Pan = pSlave->m_PanSet = m_ChannelPan;
	pSlave->m_FadeOut = 1024;
	pSlave->m_VolumeEnv.m_Value = (64 << 16) | (pSlave->m_VolumeEnv.m_Value & 0xFFFF);
	pSlave->m_MIDIBank = 0x00FF;
	pSlave->m_Note = m_RawNote;
	pSlave->m_Instrument = m_Instrument;
	pSlave->m_Flags = FModuleVirtualChannel_IT::FLAG_CHAN_ON | FModuleVirtualChannel_IT::FLAG_RECALC_PAN | FModuleVirtualChannel_IT::FLAG_RECALC_VOLUME | FModuleVirtualChannel_IT::FLAG_FREQ_CHANGE | FModuleVirtualChannel_IT::FLAG_NEW_NOTE;

	if (m_Sample > 0)
	{
		pSlave->m_AutoVibratoDepth = 0;
		pSlave->m_AutoVibratoPos = 0;
		pSlave->m_PanEnv.m_Value &= 0xFFFF;
		pSlave->m_PitchEnv.m_Value &= 0xFFFF;
		pSlave->m_bLoopBackwards = false;

		const FModuleSample* pSample = GetPlayableSample(m_Sample);
		if (pSample != nullptr)
		{
			pSlave->m_iSample = int16(m_Sample - 1);
			pSlave->m_pSample = pSample;
			pSlave->m_SampleVolume = uint8(pSample->m_GlobalVolume * 2);

			return pSlave;
		}
	}

	pSlave->m_Flags = FModuleVirtualChannel_IT::FLAG_NOTE_STOP;
	rFlags &= ~FLAG_CHANNEL_ON;

	return nullptr;
}

// ----------------------------------------------------------------
// Function:	AllocateChannelInstrument
// Description:	N/A
// ----------------------------------------------------------------
FModuleVirtualChannel_IT* FModuleChannel_IT::AllocateChannelInstrument(FModuleVirtualChannel_IT* pSlave, const FModuleInstrument_IT* pInstrument, uint8& rFlags)
{
	m_pSlave = pSlave;
	pSlave->m_HostChannelNum = uint8(GetChannel());
	pSlave->m_pHost = this;
	pSlave->SetChannel(GetChannel());

	pSlave->m_AutoVibratoDepth = 0;
	pSlave->m_AutoVibratoPos = 0;
	pSlave->m_bLoopBackwards = false;

	InitPlayInstrument(pSlave, pInstrument);

	pSlave->m_SampleVolume = pInstrument->m_GlobalVolume;
	pSlave->m_FadeOut = 1024;
	pSlave->m_Note = m_RawNote;
	pSlave->m_Instrument = m_Instrument;

	if (m_Sample == 0)
	{
		pSlave->m_Flags = FModuleVirtualChannel_IT::FLAG_NOTE_STOP;
		rFlags &= ~FLAG_CHANNEL_ON;
		return nullptr;
	}

	pSlave->m_iSample = int16(m_Sample - 1);

	const FModuleSample* pSample = GetPlayableSample(m_Sample);
	if (pSample == nullptr)
	{
		pSlave->m_Flags = FModuleVirtualChannel_IT::FLAG_NOTE_STOP;
		rFlags &= ~FLAG_CHANNEL_ON;
		return nullptr;
	}

	pSlave->m_pSample = pSample;
	pSlave->m_SampleVolume = uint8((pSample->m_GlobalVolume * pSlave->m_SampleVolume) >> 6);

	return pSlave;
}

// ----------------------------------------------------------------
// Function:	DuplicateCheck
// Description:	N/A
// ----------------------------------------------------------------
FModuleVirtualChannel_IT* FModuleChannel_IT::DuplicateCheck(const FModuleInstrument_IT* pInstrument, uint8 DCValue) const
{
	// Only the slaves of the channel that it has let go are checked
	const uint8 HostChannelNum = uint8(GetChannel() | FModuleVirtualChannel_IT::HOST_DISOWNED);
	const FModuleInstrument_IT::LDuplicateCheckType DCT = pInstrument->m_DuplicateCheckType;

	for (int i = 0; i < m_pSequencer->GetNumSlaves(); i++)
	{
		FModuleVirtualChannel_IT* pSlave = m_pSequencer->GetSlave(i);

		if (!(pSlave->m_Flags & FModuleVirtualChannel_IT::FLAG_CHAN_ON) || pSlave->m_HostChannelNum != HostChannelNum || pSlave->m_Instrument != m_Instrument)
			continue;

		if (DCT == FModuleInstrument_IT::DCT_NOTE && pSlave->m_Note != DCValue)
			continue;
		if (DCT == FModuleInstrument_IT::DCT_SAMPLE && pSlave->m_iSample != DCValue)
			continue;
		if (DCT == FModuleInstrument_IT::DCT_INSTRUMENT && pSlave->m_Instrument != DCValue)
			continue;

		if (pSlave->m_DCA == pInstrument->m_DuplicateCheckAction)
			return pSlave;
	}

	return nullptr;
}

// ----------------------------------------------------------------
// Function:	InitPlayInstrument
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitPlayInstrument(FModuleVirtualChannel_IT* pSlave, const FModuleInstrument_IT* pInstrument)
{
	pSlave->m_pInstrument = pInstrument;
	pSlave->m_NNA = pInstrument->m_NewNoteAction;
	pSlave->m_DCT = pInstrument->m_DuplicateCheckType;
	pSlave->m_DCA = pInstrument->m_DuplicateCheckAction;
	pSlave->m_ChannelVolume = m_ChannelVolume;

	// Apply pitch pan separation after choosing sample pan over instrument pan
	int Pan = pInstrument->m_bPanning ? pInstrument->m_Panning : m_ChannelPan;
	if (m_Sample != 0 && m_Sample <= GetSong()->GetNumSamples())
	{
		const FModuleSample& Sample = GetSong()->GetSample(m_Sample - 1);
		if (Sample.m_bPanning)
			Pan = Sample.m_Panning;
	}

	if (Pan != FModuleVirtualChannel_IT::PAN_SURROUND)
		Pan = FClamp(Pan + ((int8(m_RawNote - pInstrument->m_PitchPanCenter) * pInstrument->m_PitchPanSeparation) >> 3), 0, 64);

	pSlave->m_Pan = pSlave->m_PanSet = uint8(Pan);

	// Envelopes restart and keep their delta
	pSlave->m_VolumeEnv.m_Value = 64 << 16;
	pSlave->m_VolumeEnv.m_Tick = pSlave->m_VolumeEnv.m_NextTick = 0;
	pSlave->m_VolumeEnv.m_CurNode = 0;
	pSlave->m_PanEnv.m_Value = 0;
	pSlave->m_PanEnv.m_Tick = pSlave->m_PanEnv.m_NextTick = 0;
	pSlave->m_PanEnv.m_CurNode = 0;
	pSlave->m_PitchEnv.m_Value = 0;
	pSlave->m_PitchEnv.m_Tick = pSlave->m_PitchEnv.m_NextTick = 0;
	pSlave->m_PitchEnv.m_CurNode = 0;

	pSlave->m_Flags = FModuleVirtualChannel_IT::FLAG_CHAN_ON | FModuleVirtualChannel_IT::FLAG_RECALC_PAN | FModuleVirtualChannel_IT::FLAG_RECALC_VOLUME | FModuleVirtualChannel_IT::FLAG_FREQ_CHANGE | FModuleVirtualChannel_IT::FLAG_NEW_NOTE;

	if (pInstrument->m_VolumeEnvelope.m_Flags & FModuleInstrument::ENVELOPE_FLAG_ON)
		pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_VOLUME_ENV_ON;
	if (pInstrument->m_PanningEnvelope.m_Flags & FModuleInstrument::ENVELOPE_FLAG_ON)
		pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_PANENV_ON;
	if (pInstrument->m_PitchEnvelope.m_Flags & FModuleInstrument::ENVELOPE_FLAG_ON)
		pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_PITCHENV_ON;

	// Envelope with carry continues from the last slave of the channel that played the same instrument
	const FModuleVirtualChannel_IT* pLastSlave = m_pSequencer->GetLastSlave();
	if (pLastSlave != nullptr)
	{
		constexpr uint8 CarryFlags = FModuleInstrument::ENVELOPE_FLAG_ON | FModuleInstrument::ENVELOPE_FLAG_CARRY;

		if ((pInstrument->m_VolumeEnvelope.m_Flags & CarryFlags) == CarryFlags)
			pSlave->m_VolumeEnv = pLastSlave->m_VolumeEnv;
		if ((pInstrument->m_PanningEnvelope.m_Flags & CarryFlags) == CarryFlags)
			pSlave->m_PanEnv = pLastSlave->m_PanEnv;
		if ((pInstrument->m_PitchEnvelope.m_Flags & CarryFlags) == CarryFlags)
			pSlave->m_PitchEnv = pLastSlave->m_PitchEnv;
	}

	m_Flags |= FLAG_APPLY_RANDOM_VOLUME;

	// Cutoff of the filter envelope fully open and the default filter of the instrument
	pSlave->m_MIDIBank = 0x00FF;

	if (pInstrument->m_FilterCutoff & 0x80)
		m_pSequencer->SetFilter(this, pSlave, 0, pInstrument->m_FilterCutoff & 0x7F);

	if (pInstrument->m_FilterResonance & 0x80)
	{
		const int FilterQ = pInstrument->m_FilterResonance & 0x7F;
		pSlave->m_MIDIBank = uint16((FilterQ << 8) | (pSlave->m_MIDIBank & 0x00FF));
		m_pSequencer->SetFilter(this, pSlave, 1, FilterQ);
	}
}

// ----------------------------------------------------------------
// Function:	ApplyRandomValues
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::ApplyRandomValues()
{
	m_Flags &= ~FLAG_APPLY_RANDOM_VOLUME;

	FModuleVirtualChannel_IT* pSlave = m_pSlave;
	const FModuleInstrument_IT* pInstrument = pSlave->m_pInstrument;
	if (pInstrument == nullptr)
		return;

	// Both random values are taken also when the instrument has no random volume or pan
	int8 Value = int8(m_pSequencer->GenerateRandom());
	if (pInstrument->m_RandomVolume != 0)
	{
		int Volume = ((int8(pInstrument->m_RandomVolume) * Value) >> 6) + 1;
		Volume = pSlave->m_SampleVolume + (Volume * pSlave->m_SampleVolume) / 199;
		pSlave->m_SampleVolume = uint8(FClamp(Volume, 0, 128));
	}

	Value = int8(m_pSequencer->GenerateRandom());
	if (pInstrument->m_RandomPanning != 0 && pSlave->m_Pan != FModuleVirtualChannel_IT::PAN_SURROUND)
	{
		const int Pan = FClamp(pSlave->m_Pan + ((int8(pInstrument->m_RandomPanning) * Value) >> 7), 0, 64);
		pSlave->m_Pan = pSlave->m_PanSet = uint8(Pan);
	}
}

// ----------------------------------------------------------------
// Function:	GetPlayableSample
// Description:	N/A
// ----------------------------------------------------------------
const FModuleSample* FModuleChannel_IT::GetPlayableSample(int SampleNumber) const
{
	const FModuleSong_IT* pSong = GetSong();
	const int iSample = SampleNumber - 1;

	if (iSample < 0 || iSample >= pSong->GetNumSamples())
		return nullptr;

	const FModuleSample& Sample = pSong->GetSample(iSample);
	if (!Sample.m_bValid || Sample.m_nSamples == 0)
		return nullptr;

	return &Sample;
}

// ----------------------------------------------------------------
// Function:	GetInstrument
// Description:	N/A
// ----------------------------------------------------------------
const FModuleInstrument_IT* FModuleChannel_IT::GetInstrument(int InstrumentNumber) const
{
	const int iInstrument = InstrumentNumber - 1;
	if (iInstrument < 0 || iInstrument >= GetSong()->GetNumInstruments() || !GetSong()->GetInstrument(iInstrument).m_bValid)
		return nullptr;

	return &GetSong()->GetInstrument(iInstrument);
}

// ----------------------------------------------------------------
// Function:	InitVolumeEffect
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitVolumeEffect()
{
	if (!(m_NotePackMask & MASK_VOLUME_COLUMN))
		return;

	// 65 - 124 and 193 - 212
	int VolumeCmd = (m_RawVolumeColumn & 0x7F) - 65;
	if (VolumeCmd < 0)
		return;

	if (m_RawVolumeColumn & 0x80)
		VolumeCmd += 60;

	const uint8 Cmd = uint8(VolumeCmd / 10);
	const uint8 Value = uint8(VolumeCmd % 10);

	m_VolumeCmd = Cmd;

	// Volume slides share their memory and the pitch slides share the memory of Exx, Fxx and Gxx
	if (Value > 0)
	{
		if (Cmd <= VOLCMD_VOLUME_SLIDE_DOWN)
			m_VolumeCmdValue = Value;
		else if (Cmd <= VOLCMD_PORTA_UP)
			m_EffectMem_EFG = uint8(Value << 2);
		else if (Cmd == VOLCMD_TONE_PORTA && HasSongFlag(SONG_FLAG_COMPATIBLE_GXX))
			m_EffectMem_G_Compat = IT_SLIDE_TABLE[Value - 1];
		else if (Cmd == VOLCMD_TONE_PORTA)
			m_EffectMem_EFG = IT_SLIDE_TABLE[Value - 1];
	}

	if (Cmd == VOLCMD_VIBRATO && Value != 0)
		m_VibratoDepth = uint8(Value << 2);

	if (!(m_Flags & FLAG_CHANNEL_ON))
		return;

	FModuleVirtualChannel_IT* pSlave = m_pSlave;

	if (Cmd > VOLCMD_FINE_VOLUME_SLIDE_DOWN)
	{
		m_Flags |= FLAG_UPDATE_VOLCOL;

		if (Cmd == VOLCMD_VIBRATO)
			InitVibrato();
		else if (Cmd == VOLCMD_TONE_PORTA)
			InitCommandG11();
	}
	else if (Cmd == VOLCMD_FINE_VOLUME_SLIDE_DOWN)
		SetVolume(pSlave, FMax(pSlave->m_VolumeSet - m_VolumeCmdValue, 0));
	else
		SetVolume(pSlave, FMin(pSlave->m_VolumeSet + m_VolumeCmdValue, 64));
}

// ----------------------------------------------------------------
// Function:	UpdateVolumeEffect
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::UpdateVolumeEffect()
{
	switch (m_VolumeCmd & 7)
	{
		case VOLCMD_VOLUME_SLIDE_UP:
			VolumeCommandC();
			break;
		case VOLCMD_VOLUME_SLIDE_DOWN:
			VolumeCommandD();
			break;
		case VOLCMD_PORTA_DOWN:
			VolumeCommandE();
			break;
		case VOLCMD_PORTA_UP:
			VolumeCommandF();
			break;
		case VOLCMD_TONE_PORTA:
			VolumeCommandG();
			break;
		case VOLCMD_VIBRATO:
			CommandH();
			break;
		default:
			break;
	}
}

// ----------------------------------------------------------------
// Function:	VolumeCommandC
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::VolumeCommandC()
{
	int Volume = m_pSlave->m_VolumeSet + m_VolumeCmdValue;
	if (Volume > 64)
	{
		m_Flags &= ~FLAG_UPDATE_VOLCOL;
		Volume = 64;
	}

	SetVolume(m_pSlave, Volume);
}

// ----------------------------------------------------------------
// Function:	VolumeCommandD
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::VolumeCommandD()
{
	int Volume = m_pSlave->m_VolumeSet - m_VolumeCmdValue;
	if (Volume < 0)
	{
		m_Flags &= ~FLAG_UPDATE_VOLCOL;
		Volume = 0;
	}

	SetVolume(m_pSlave, Volume);
}

// ----------------------------------------------------------------
// Function:	VolumeCommandE
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::VolumeCommandE()
{
	SlideDown(m_EffectMem_EFG << 2);
}

// ----------------------------------------------------------------
// Function:	VolumeCommandF
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::VolumeCommandF()
{
	SlideUp(m_EffectMem_EFG << 2);
}

// ----------------------------------------------------------------
// Function:	VolumeCommandG
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::VolumeCommandG()
{
	if (!(m_Flags & FLAG_PITCH_SLIDE_ONGOING))
		return;

	const int SlideValue = (HasSongFlag(SONG_FLAG_COMPATIBLE_GXX) ? m_EffectMem_G_Compat : m_EffectMem_EFG) << 2;
	if (SlideValue == 0)
		return;

	FModuleVirtualChannel_IT* pSlave = m_pSlave;

	if (m_aMiscEffectData[2] == 1)
	{
		pSlave->PitchSlideUp(SlideValue);
		pSlave->m_FrequencySet = pSlave->m_Frequency;

		// Slide up that cut the note ends at the target
		if ((pSlave->m_Flags & FModuleVirtualChannel_IT::FLAG_NOTE_STOP) || pSlave->m_Frequency >= m_PortaFreq)
		{
			pSlave->m_Flags &= ~FModuleVirtualChannel_IT::FLAG_NOTE_STOP;
			m_Flags |= FLAG_CHANNEL_ON;
			pSlave->m_FrequencySet = pSlave->m_Frequency = m_PortaFreq;
			m_Flags &= ~(FLAG_PITCH_SLIDE_ONGOING | FLAG_UPDATE_VOLCOL);
		}
	}
	else
	{
		pSlave->PitchSlideDown(SlideValue);

		if (pSlave->m_Frequency <= m_PortaFreq)
		{
			pSlave->m_Frequency = m_PortaFreq;
			m_Flags &= ~(FLAG_PITCH_SLIDE_ONGOING | FLAG_UPDATE_VOLCOL);
		}

		pSlave->m_FrequencySet = pSlave->m_Frequency;
	}
}

// ----------------------------------------------------------------
// Function:	InitVibrato
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitVibrato()
{
	// Old effects repeat the last vibrato value on the first tick
	if (HasSongFlag(SONG_FLAG_OLD_EFFECTS))
	{
		m_pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_FREQ_CHANGE;
		CommandH5(m_LastVibratoData);
	}
	else
		CommandH();
}

// ----------------------------------------------------------------
// Function:	InitCommandA
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandA()
{
	// Extra ticks of S6x stay on the row
	if (m_CmdValue != 0)
		m_pSequencer->SetSpeed(m_CmdValue);

	InitNoCommand();
}

// ----------------------------------------------------------------
// Function:	InitCommandB
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandB()
{
	m_pSequencer->SetPatternJump(m_CmdValue);

	InitNoCommand();
}

// ----------------------------------------------------------------
// Function:	InitCommandC
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandC()
{
	m_pSequencer->SetPatternBreak(m_CmdValue);

	InitNoCommand();
}

// ----------------------------------------------------------------
// Function:	InitCommandD
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandD()
{
	InitNoCommand();

	if (m_CmdValue != 0)
		m_EffectMem_DKL = m_CmdValue;

	if (m_Flags & FLAG_CHANNEL_ON)
		InitCommandD7(m_pSlave);
}

// ----------------------------------------------------------------
// Function:	InitCommandD7
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandD7(FModuleVirtualChannel_IT* pSlave)
{
	pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_RECALC_VOLUME;

	const uint8 Hi = m_EffectMem_DKL & 0xF0;
	const uint8 Lo = m_EffectMem_DKL & 0x0F;

	if (Lo == 0)
	{
		// Slide up, DF0 also slides on the first tick
		m_VolumeSlideDelta = int8(Hi >> 4);
		m_Flags |= FLAG_UPDATE_EFFECT;

		if (m_VolumeSlideDelta == 15)
			CommandD();
	}
	else if (Hi == 0)
	{
		// Slide down, D0F also slides on the first tick
		m_VolumeSlideDelta = int8(-Lo);
		m_Flags |= FLAG_UPDATE_EFFECT;

		if (m_VolumeSlideDelta == -15)
			CommandD();
	}
	else if (Lo == 0x0F)
	{
		// Fine slide up
		m_VolumeSlideDelta = 0;
		pSlave->m_Volume = pSlave->m_VolumeSet = m_VolumeSet = uint8(FMin(pSlave->m_VolumeSet + (Hi >> 4), 64));
	}
	else if (Hi == 0xF0)
	{
		// Fine slide down
		m_VolumeSlideDelta = 0;
		pSlave->m_Volume = pSlave->m_VolumeSet = m_VolumeSet = uint8(FMax(pSlave->m_VolumeSet - Lo, 0));
	}
}

// ----------------------------------------------------------------
// Function:	CommandD
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandD()
{
	int Volume = m_pSlave->m_VolumeSet + m_VolumeSlideDelta;
	if (Volume < 0)
	{
		m_Flags &= ~FLAG_UPDATE_EFFECT;
		Volume = 0;
	}
	else if (Volume > 64)
	{
		m_Flags &= ~FLAG_UPDATE_EFFECT;
		Volume = 64;
	}

	SetVolume(m_pSlave, Volume);
}

// ----------------------------------------------------------------
// Function:	InitCommandE
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandE()
{
	InitNoCommand();

	if (m_CmdValue != 0)
		m_EffectMem_EFG = m_CmdValue;

	if (!(m_Flags & FLAG_CHANNEL_ON) || m_EffectMem_EFG == 0)
		return;

	if ((m_EffectMem_EFG & 0xF0) < 0xE0)
	{
		SetSlideValue(m_EffectMem_EFG << 2);
		m_Flags |= FLAG_UPDATE_EFFECT;
		return;
	}

	// EEx is an extra fine slide and EFx a fine slide
	if ((m_EffectMem_EFG & 0x0F) == 0)
		return;

	int SlideValue = m_EffectMem_EFG & 0x0F;
	if ((m_EffectMem_EFG & 0xF0) != 0xE0)
		SlideValue <<= 2;

	SlideDown(SlideValue);
}

// ----------------------------------------------------------------
// Function:	InitCommandF
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandF()
{
	InitNoCommand();

	if (m_CmdValue != 0)
		m_EffectMem_EFG = m_CmdValue;

	if (!(m_Flags & FLAG_CHANNEL_ON) || m_EffectMem_EFG == 0)
		return;

	if ((m_EffectMem_EFG & 0xF0) < 0xE0)
	{
		SetSlideValue(m_EffectMem_EFG << 2);
		m_Flags |= FLAG_UPDATE_EFFECT;
		return;
	}

	// FEx is an extra fine slide and FFx a fine slide
	if ((m_EffectMem_EFG & 0x0F) == 0)
		return;

	int SlideValue = m_EffectMem_EFG & 0x0F;
	if ((m_EffectMem_EFG & 0xF0) != 0xE0)
		SlideValue <<= 2;

	SlideUp(SlideValue);
}

// ----------------------------------------------------------------
// Function:	InitCommandG
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandG()
{
	if (m_CmdValue != 0)
	{
		if (HasSongFlag(SONG_FLAG_COMPATIBLE_GXX))
			m_EffectMem_G_Compat = m_CmdValue;
		else
			m_EffectMem_EFG = m_CmdValue;
	}

	if (m_Flags & FLAG_CHANNEL_ON)
		InitCommandG11();
	else
		InitNoCommand();
}

// ----------------------------------------------------------------
// Function:	InitCommandG11
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandG11()
{
	FModuleVirtualChannel_IT* pSlave = m_pSlave;
	bool bChangeInstrument = false;

	if ((m_NotePackMask & MASK_INSTRUMENT) && m_Sample > 0)
	{
		if (HasSongFlag(SONG_FLAG_COMPATIBLE_GXX))
		{
			// Compatible Gxx keeps the sample that plays
			m_Sample = uint8(pSlave->m_iSample + 1);
			pSlave->m_SampleVolume = uint8(pSlave->m_pSample->m_GlobalVolume * 2);
			bChangeInstrument = true;
		}
		else
		{
			const int iSample = m_Sample - 1;
			const uint8 OldInstrument = pSlave->m_Instrument;

			pSlave->m_Note = m_RawNote;
			pSlave->m_Instrument = m_Instrument;

			if (pSlave->m_Instrument != OldInstrument || pSlave->m_iSample != iSample)
			{
				if (pSlave->m_iSample != iSample && !ChangeSample(pSlave, iSample))
					return;

				bChangeInstrument = true;
			}
		}

		// New instrument restarts the envelopes but keeps a slave that plays
		const FModuleInstrument_IT* pInstrument = GetInstrument(m_Instrument);
		if (m_pSequencer->IsInstrumentMode() && bChangeInstrument && pInstrument != nullptr)
		{
			pSlave->m_FadeOut = 1024;

			const uint16 OldFlags = pSlave->m_Flags;
			InitPlayInstrument(pSlave, pInstrument);
			if (OldFlags & FModuleVirtualChannel_IT::FLAG_CHAN_ON)
				pSlave->m_Flags &= ~FModuleVirtualChannel_IT::FLAG_NEW_NOTE;

			pSlave->m_SampleVolume = uint8((pInstrument->m_GlobalVolume * pSlave->m_SampleVolume) >> 7);
		}
	}

	// IT2 also sets the target after a change of instrument or sample without a note
	if (bChangeInstrument || (m_NotePackMask & MASK_NOTE))
	{
		if (m_TranslatedNote < F_MOD_MAX_NOTES)
		{
			pSlave->m_Note = m_TranslatedNote;
			m_PortaFreq = uint32(uint64(uint32(pSlave->m_pSample->m_FineTune)) * IT_PITCH_TABLE[m_TranslatedNote] >> 16);
			m_Flags |= FLAG_PITCH_SLIDE_ONGOING;
		}
		else if (m_Flags & FLAG_CHANNEL_ON)
		{
			if (m_TranslatedNote == NOTE_OFF)
			{
				pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_NOTE_OFF;
				pSlave->GetLoopInformation();
			}
			else if (m_TranslatedNote == NOTE_CUT)
			{
				m_Flags &= ~FLAG_CHANNEL_ON;
				pSlave->m_Flags = FModuleVirtualChannel_IT::FLAG_NOTE_STOP;
			}
			else
			{
				pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_FADEOUT;
			}
		}
	}

	bool bVolumeColumnVolume = false;
	uint8 Volume = 0;
	if (m_NotePackMask & MASK_VOLUME_COLUMN)
	{
		if (m_RawVolumeColumn <= 64)
		{
			Volume = m_RawVolumeColumn;
			bVolumeColumnVolume = true;
		}
		else if ((m_RawVolumeColumn & 0x7F) < 65)
		{
			SetPan(m_RawVolumeColumn - 128);
		}
	}

	if (bVolumeColumnVolume || (m_NotePackMask & MASK_INSTRUMENT))
	{
		if (!bVolumeColumnVolume)
			Volume = pSlave->m_pSample->m_Volume;

		pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_RECALC_VOLUME;
		pSlave->m_Volume = pSlave->m_VolumeSet = m_VolumeSet = Volume;
	}

	if (m_Flags & FLAG_PITCH_SLIDE_ONGOING)
	{
		const int SlideSpeed = (HasSongFlag(SONG_FLAG_COMPATIBLE_GXX) ? m_EffectMem_G_Compat : m_EffectMem_EFG) << 2;
		if (SlideSpeed > 0)
		{
			SetSlideValue(SlideSpeed);

			if (pSlave->m_FrequencySet != m_PortaFreq)
			{
				// 1 slides up
				m_aMiscEffectData[2] = pSlave->m_FrequencySet > m_PortaFreq ? 0 : 1;

				if (!(m_Flags & FLAG_UPDATE_VOLCOL))
					m_Flags |= FLAG_UPDATE_EFFECT;
			}
		}
	}

	// Tone portamento in the volume column runs no other volume column command
	if (!(m_Flags & FLAG_UPDATE_VOLCOL))
		InitVolumeEffect();
}

// ----------------------------------------------------------------
// Function:	ChangeSample
// Description:	Change the sample of a slave for Gxx
// ----------------------------------------------------------------
bool FModuleChannel_IT::ChangeSample(FModuleVirtualChannel_IT* pSlave, int iSample)
{
	pSlave->m_Flags &= ~(FModuleVirtualChannel_IT::FLAG_NOTE_STOP | FModuleVirtualChannel_IT::FLAG_LOOP_CHANGED | FModuleVirtualChannel_IT::FLAG_CHANNEL_MUTED | FModuleVirtualChannel_IT::FLAG_VOLUME_ENV_ON | FModuleVirtualChannel_IT::FLAG_PANENV_ON | FModuleVirtualChannel_IT::FLAG_PITCHENV_ON | FModuleVirtualChannel_IT::FLAG_PAN_CHANGED);
	pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_NEW_NOTE;

	pSlave->m_iSample = int16(iSample);
	pSlave->m_AutoVibratoDepth = 0;
	pSlave->m_bLoopBackwards = false;
	pSlave->m_Frac32 = 0;
	pSlave->m_SamplingPosition = 0;

	// Stop empty samples even when IT2 would play them based on the header alone
	const FModuleSample* pSample = GetPlayableSample(iSample + 1);
	if (pSample == nullptr)
	{
		pSlave->m_SampleVolume = iSample < GetSong()->GetNumSamples() ? uint8(GetSong()->GetSample(iSample).m_GlobalVolume * 2) : 0;
		pSlave->m_Flags = FModuleVirtualChannel_IT::FLAG_NOTE_STOP;
		m_Flags &= ~FLAG_CHANNEL_ON;
		return false;
	}

	pSlave->m_pSample = pSample;
	pSlave->m_SampleVolume = uint8(pSample->m_GlobalVolume * 2);
	pSlave->GetLoopInformation();

	return true;
}

// ----------------------------------------------------------------
// Function:	InitCommandH
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandH()
{
	if ((m_NotePackMask & MASK_NOTE) && m_RawNote < F_MOD_MAX_NOTES)
	{
		m_VibratoPos = 0;
		m_LastVibratoData = 0;
	}

	const uint8 Speed = uint8((m_CmdValue >> 4) << 2);
	uint8 Depth = uint8((m_CmdValue & 0x0F) << 2);

	if (Speed > 0)
		m_VibratoSpeed = Speed;

	if (Depth > 0)
	{
		if (HasSongFlag(SONG_FLAG_OLD_EFFECTS))
			Depth <<= 1;

		m_VibratoDepth = Depth;
	}

	InitNoCommand();

	if (m_Flags & FLAG_CHANNEL_ON)
	{
		m_Flags |= FLAG_UPDATE_EFFECT;
		InitVibrato();
	}
}

// ----------------------------------------------------------------
// Function:	InitCommandK
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandK()
{
	if (m_CmdValue > 0)
		m_EffectMem_DKL = m_CmdValue;

	InitNoCommand();

	if (m_Flags & FLAG_CHANNEL_ON)
	{
		InitVibrato();
		InitCommandD7(m_pSlave);
		m_Flags |= FLAG_ALWAYS_UPDATE_EFFECT;
	}
}

// ----------------------------------------------------------------
// Function:	InitCommandL
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandL()
{
	if (m_CmdValue > 0)
		m_EffectMem_DKL = m_CmdValue;

	// Channel that is off plays no note
	if (m_Flags & FLAG_CHANNEL_ON)
	{
		InitCommandG11();
		InitCommandD7(m_pSlave);

		// IT2 always updates Lxy
		m_Flags |= FLAG_ALWAYS_UPDATE_EFFECT;
	}
}

// ----------------------------------------------------------------
// Function:	InitCommandM
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandM()
{
	InitNoCommand();

	if (m_CmdValue <= 0x40)
		SetChannelVolume(m_CmdValue);
}

// ----------------------------------------------------------------
// Function:	InitCommandN
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandN()
{
	if (m_CmdValue != 0)
		m_EffectMem_N = m_CmdValue;

	InitNoCommand();

	const uint8 Hi = m_EffectMem_N & 0xF0;
	const uint8 Lo = m_EffectMem_N & 0x0F;

	if (Lo == 0)
	{
		m_aMiscEffectData[0] = uint8(Hi >> 4);
		m_Flags |= FLAG_ALWAYS_UPDATE_EFFECT;
	}
	else if (Hi == 0)
	{
		m_aMiscEffectData[0] = uint8(-Lo);
		m_Flags |= FLAG_ALWAYS_UPDATE_EFFECT;
	}
	else if (Lo == 0x0F)
	{
		SetChannelVolume(FMin(m_ChannelVolume + (Hi >> 4), 64));
	}
	else if (Hi == 0xF0)
	{
		SetChannelVolume(FMax(m_ChannelVolume - Lo, 0));
	}
}

// ----------------------------------------------------------------
// Function:	CommandN
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandN()
{
	SetChannelVolume(FClamp(m_ChannelVolume + int8(m_aMiscEffectData[0]), 0, 64));
}

// ----------------------------------------------------------------
// Function:	InitCommandO
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandO()
{
	if (m_CmdValue != 0)
		m_EffectMem_O = m_CmdValue;

	InitNoCommand();

	if ((m_NotePackMask & (MASK_NOTE | MASK_INSTRUMENT)) && m_TranslatedNote < F_MOD_MAX_NOTES && (m_Flags & FLAG_CHANNEL_ON))
	{
		FModuleVirtualChannel_IT* pSlave = m_pSlave;

		// Offset past the end is ignored, or plays the last sample with old effects
		int32 Offset = ((m_HighSampleOffset << 8) | m_EffectMem_O) << 8;
		if (Offset >= pSlave->m_LoopEnd)
		{
			if (!HasSongFlag(SONG_FLAG_OLD_EFFECTS))
				return;

			Offset = pSlave->m_LoopEnd - 1;
		}

		pSlave->m_SamplingPosition = Offset;
		pSlave->m_Frac32 = 0;
	}
}

// ----------------------------------------------------------------
// Function:	InitCommandP
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandP()
{
	if (m_CmdValue > 0)
		m_EffectMem_P = m_CmdValue;

	InitNoCommand();

	const int Pan = (m_Flags & FLAG_CHANNEL_ON) ? m_pSlave->m_PanSet : m_ChannelPan;
	if (Pan == FModuleVirtualChannel_IT::PAN_SURROUND)
		return;

	const uint8 Hi = m_EffectMem_P & 0xF0;
	const uint8 Lo = m_EffectMem_P & 0x0F;

	if (Lo == 0)
	{
		m_aMiscEffectData[0] = uint8(-(Hi >> 4));
		m_Flags |= FLAG_ALWAYS_UPDATE_EFFECT;
	}
	else if (Hi == 0)
	{
		m_aMiscEffectData[0] = Lo;
		m_Flags |= FLAG_ALWAYS_UPDATE_EFFECT;
	}
	else if (Lo == 0x0F)
	{
		SetPan(FMax(Pan - (Hi >> 4), 0));
	}
	else if (Hi == 0xF0)
	{
		SetPan(FMin(Pan + Lo, 64));
	}
}

// ----------------------------------------------------------------
// Function:	CommandE
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandE()
{
	SlideDown(GetSlideValue());
}

// ----------------------------------------------------------------
// Function:	CommandF
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandF()
{
	SlideUp(GetSlideValue());
}

// ----------------------------------------------------------------
// Function:	CommandG
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandG()
{
	if (!(m_Flags & FLAG_PITCH_SLIDE_ONGOING))
		return;

	const int SlideValue = GetSlideValue();
	FModuleVirtualChannel_IT* pSlave = m_pSlave;

	if (m_aMiscEffectData[2] == 1)
	{
		pSlave->PitchSlideUp(SlideValue);

		// Slide up that cut the note ends at the target
		if (!(pSlave->m_Flags & FModuleVirtualChannel_IT::FLAG_NOTE_STOP) && pSlave->m_Frequency < m_PortaFreq)
		{
			pSlave->m_FrequencySet = pSlave->m_Frequency;
		}
		else
		{
			pSlave->m_Flags &= ~FModuleVirtualChannel_IT::FLAG_NOTE_STOP;
			m_Flags |= FLAG_CHANNEL_ON;
			pSlave->m_Frequency = pSlave->m_FrequencySet = m_PortaFreq;
			m_Flags &= ~(FLAG_UPDATE_EFFECT | FLAG_ALWAYS_UPDATE_EFFECT | FLAG_PITCH_SLIDE_ONGOING);
		}
	}
	else
	{
		pSlave->PitchSlideDown(SlideValue);

		if (pSlave->m_Frequency > m_PortaFreq)
		{
			pSlave->m_FrequencySet = pSlave->m_Frequency;
		}
		else
		{
			pSlave->m_Frequency = pSlave->m_FrequencySet = m_PortaFreq;
			m_Flags &= ~(FLAG_UPDATE_EFFECT | FLAG_ALWAYS_UPDATE_EFFECT | FLAG_PITCH_SLIDE_ONGOING);
		}
	}
}

// ----------------------------------------------------------------
// Function:	CommandH
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandH()
{
	m_pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_FREQ_CHANGE;

	m_VibratoPos = uint8(m_VibratoPos + m_VibratoSpeed);

	int8 VibratoData;
	if (m_VibratoWaveform == 3)
		VibratoData = int8((m_pSequencer->GenerateRandom() & 127) - 64);
	else
		VibratoData = FModuleVirtualChannel_IT::GetFineWaveform(m_VibratoWaveform, m_VibratoPos);

	m_LastVibratoData = VibratoData;
	CommandH5(VibratoData);
}

// ----------------------------------------------------------------
// Function:	CommandH5
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandH5(int VibratoData)
{
	VibratoData = int8((((VibratoData * int8(m_VibratoDepth)) << 2) + 128) >> 8);
	if (HasSongFlag(SONG_FLAG_OLD_EFFECTS))
		VibratoData = -VibratoData;

	if (VibratoData < 0)
		m_pSlave->PitchSlideDown(-VibratoData);
	else
		m_pSlave->PitchSlideUp(VibratoData);
}

// ----------------------------------------------------------------
// Function:	CommandK
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandK()
{
	CommandH();
	CommandD();
}

// ----------------------------------------------------------------
// Function:	CommandL
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandL()
{
	if (m_Flags & FLAG_PITCH_SLIDE_ONGOING)
	{
		CommandG();
		m_Flags |= FLAG_UPDATE_EFFECT;
	}

	CommandD();
}

// ----------------------------------------------------------------
// Function:	CommandP
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandP()
{
	const int Pan = (m_Flags & FLAG_CHANNEL_ON) ? m_pSlave->m_PanSet : m_ChannelPan;

	SetPan(FClamp(Pan + int8(m_aMiscEffectData[0]), 0, 64));
}

// ----------------------------------------------------------------
// Function:	SlideDown
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::SlideDown(int SlideValue)
{
	m_pSlave->PitchSlideDown(SlideValue);
	m_pSlave->m_FrequencySet = m_pSlave->m_Frequency;
}

// ----------------------------------------------------------------
// Function:	SlideUp
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::SlideUp(int SlideValue)
{
	m_pSlave->PitchSlideUp(SlideValue);
	m_pSlave->m_FrequencySet = m_pSlave->m_Frequency;
}

// ----------------------------------------------------------------
// Function:	SetSlideValue
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::SetSlideValue(int SlideValue)
{
	m_aMiscEffectData[0] = uint8(SlideValue);
	m_aMiscEffectData[1] = uint8(SlideValue >> 8);
}

// ----------------------------------------------------------------
// Function:	InitCommandS
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandS()
{
	uint8 CmdValue = m_CmdValue;
	if (CmdValue == 0)
		CmdValue = m_EffectMem_S;

	m_EffectMem_S = CmdValue;

	const uint8 Cmd = CmdValue & 0xF0;
	const uint8 Value = CmdValue & 0x0F;

	m_aMiscEffectData[0] = Cmd;
	m_aMiscEffectData[1] = Value;

	switch (Cmd)
	{
		case SPECIAL_VIBRATO_WAVEFORM:
			if (Value <= 3)
				m_VibratoWaveform = Value;

			InitNoCommand();
			break;
		case SPECIAL_TREMOLO_WAVEFORM:
			if (Value <= 3)
				m_TremoloWaveform = Value;

			InitNoCommand();
			break;
		case SPECIAL_PANBRELLO_WAVEFORM:
			if (Value <= 3)
			{
				m_PanbrelloWaveform = Value;
				m_PanbrelloPos = 0;
			}

			InitNoCommand();
			break;
		case SPECIAL_EXTRA_TICKS:
			m_pSequencer->AddExtraTicks(Value);
			InitNoCommand();
			break;
		case SPECIAL_INSTRUMENT:
			InitNoCommand();

			if (Value <= 2)
			{
				// S70 - S72 cut, release or fade the slaves the channel has let go
				const uint8 HostChannelNum = uint8(GetChannel() | FModuleVirtualChannel_IT::HOST_DISOWNED);
				static constexpr uint16 FLAGS[3] = { FModuleVirtualChannel_IT::FLAG_NOTE_STOP, FModuleVirtualChannel_IT::FLAG_NOTE_OFF, FModuleVirtualChannel_IT::FLAG_FADEOUT };

				for (int i = 0; i < m_pSequencer->GetNumSlaves(); i++)
				{
					FModuleVirtualChannel_IT* pSlave = m_pSequencer->GetSlave(i);
					if (pSlave->m_HostChannelNum == HostChannelNum)
						pSlave->m_Flags |= FLAGS[Value];
				}
			}
			else if (Value <= 0xC && (m_Flags & FLAG_CHANNEL_ON))
			{
				// S73 - S76 set the new note action and S77 - S7C turn the envelopes off and on
				static constexpr uint16 ENVELOPE_FLAGS[3] = { FModuleVirtualChannel_IT::FLAG_VOLUME_ENV_ON, FModuleVirtualChannel_IT::FLAG_PANENV_ON, FModuleVirtualChannel_IT::FLAG_PITCHENV_ON };

				if (Value <= 6)
					m_pSlave->m_NNA = uint8(Value - 3);
				else if (Value & 1)
					m_pSlave->m_Flags &= ~ENVELOPE_FLAGS[(Value - 7) >> 1];
				else
					m_pSlave->m_Flags |= ENVELOPE_FLAGS[(Value - 7) >> 1];
			}
			break;
		case SPECIAL_SET_PANNING:
			InitNoCommand();
			SetPan((((Value << 4) | Value) + 2) >> 2);
			break;
		case SPECIAL_SURROUND:
			InitNoCommand();

			// S91 is the only surround command
			if (Value == 1)
				SetPan(FModuleVirtualChannel_IT::PAN_SURROUND);
			break;
		case SPECIAL_HIGH_OFFSET:
			m_HighSampleOffset = Value;
			InitNoCommand();
			break;
		case SPECIAL_PATTERN_LOOP:
			InitNoCommand();

			if (Value == 0)
			{
				m_PattLoopStartRow = uint8(m_pSequencer->GetCurrentRow());
			}
			else if (m_PattLoopCount == 0)
			{
				m_PattLoopCount = Value;
				m_pSequencer->SetPatternRepeatPos(m_PattLoopStartRow);
			}
			else if (--m_PattLoopCount != 0)
			{
				m_pSequencer->SetPatternRepeatPos(m_PattLoopStartRow);
			}
			else
			{
				m_PattLoopStartRow = uint8(m_pSequencer->GetCurrentRow() + 1);
			}
			break;
		case SPECIAL_NOTE_CUT:
			m_Flags |= FLAG_UPDATE_EFFECT;
			InitNoCommand();
			break;
		case SPECIAL_NOTE_DELAY:
			// Note plays when the delay runs out
			m_Flags |= FLAG_ALWAYS_UPDATE_EFFECT;
			break;
		case SPECIAL_PATTERN_DELAY:
			m_pSequencer->SetPatternDelay(Value);
			InitNoCommand();
			break;
		case SPECIAL_MIDI_MACRO:
			m_EffectMem_SFx = Value;
			InitNoCommand();
			break;
		default:
			InitNoCommand();
			break;
	}
}

// ----------------------------------------------------------------
// Function:	CommandS
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandS()
{
	const uint8 Cmd = m_aMiscEffectData[0];

	if (Cmd == SPECIAL_NOTE_DELAY)
	{
		m_aMiscEffectData[1]--;
		if (int8(m_aMiscEffectData[1]) > 0)
			return;

		m_Flags &= ~(FLAG_UPDATE_EFFECT | FLAG_ALWAYS_UPDATE_EFFECT);
		InitNoCommand();
		m_Flags |= FLAG_ROW_UPDATED;

		MuteSlave();
	}
	else if (Cmd == SPECIAL_NOTE_CUT)
	{
		if (!(m_Flags & FLAG_CHANNEL_ON))
			return;

		m_aMiscEffectData[1]--;
		if (int8(m_aMiscEffectData[1]) > 0)
			return;

		// Mix the slave once more for the IT2 volume ramp
		m_Flags &= ~FLAG_CHANNEL_ON;
		m_pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_NOTE_STOP;
	}
}

// ----------------------------------------------------------------
// Function:	InitCommandT
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandT()
{
	uint8 CmdValue = m_CmdValue;
	if (CmdValue == 0)
		CmdValue = m_EffectMem_T;

	m_EffectMem_T = CmdValue;

	// T0x and T1x slide the tempo on the other ticks
	if (CmdValue >= 0x20)
	{
		m_pSequencer->SetTempo(CmdValue);
		InitNoCommand();
	}
	else
	{
		InitNoCommand();
		m_Flags |= FLAG_ALWAYS_UPDATE_EFFECT;
	}
}

// ----------------------------------------------------------------
// Function:	CommandT
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandT()
{
	int Tempo = m_pSequencer->GetTempo();

	if (m_EffectMem_T & 0xF0)
		Tempo = FMin(Tempo + m_EffectMem_T - 16, 255);
	else
		Tempo = FMax(Tempo - m_EffectMem_T, 32);

	m_pSequencer->SetTempo(Tempo);
}

// ----------------------------------------------------------------
// Function:	InitCommandU
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandU()
{
	if (m_NotePackMask & MASK_NOTE)
	{
		m_VibratoPos = 0;
		m_LastVibratoData = 0;
	}

	const uint8 Speed = uint8((m_CmdValue >> 4) << 2);
	uint8 Depth = m_CmdValue & 0x0F;

	if (Speed > 0)
		m_VibratoSpeed = Speed;

	if (Depth > 0)
	{
		if (HasSongFlag(SONG_FLAG_OLD_EFFECTS))
			Depth <<= 1;

		m_VibratoDepth = Depth;
	}

	InitNoCommand();

	if (m_Flags & FLAG_CHANNEL_ON)
	{
		m_Flags |= FLAG_UPDATE_EFFECT;
		InitVibrato();
	}
}

// ----------------------------------------------------------------
// Function:	InitCommandX
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandX()
{
	InitNoCommand();

	// 0 - 255 to 0 - 64
	SetPan((m_CmdValue + 2) >> 2);
}

// ----------------------------------------------------------------
// Function:	InitCommandI
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandI()
{
	InitNoCommand();

	if (m_CmdValue > 0)
		m_EffectMem_I = m_CmdValue;

	if (m_Flags & FLAG_CHANNEL_ON)
	{
		m_Flags |= FLAG_UPDATE_EFFECT;

		uint8 OffTime = m_EffectMem_I & 0x0F;
		uint8 OnTime = m_EffectMem_I >> 4;

		// Old effects count from 1
		if (HasSongFlag(SONG_FLAG_OLD_EFFECTS))
		{
			OffTime++;
			OnTime++;
		}

		m_aMiscEffectData[0] = OffTime;
		m_aMiscEffectData[1] = OnTime;

		CommandI();
	}
}

// ----------------------------------------------------------------
// Function:	InitCommandJ
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandJ()
{
	InitNoCommand();

	// Tick counter in the first two bytes and the notes of the second and third tick after it
	m_aMiscEffectData[0] = 0;
	m_aMiscEffectData[1] = 0;

	if (m_CmdValue != 0)
		m_EffectMem_J = m_CmdValue;

	if (m_Flags & FLAG_CHANNEL_ON)
	{
		m_Flags |= FLAG_UPDATE_EFFECT;

		m_aMiscEffectData[2] = uint8(60 + (m_EffectMem_J >> 4));
		m_aMiscEffectData[3] = 0;
		m_aMiscEffectData[4] = uint8(60 + (m_EffectMem_J & 0x0F));
		m_aMiscEffectData[5] = 0;
	}
}

// ----------------------------------------------------------------
// Function:	InitCommandQ
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandQ()
{
	InitNoCommand();

	if (m_CmdValue > 0)
		m_EffectMem_Q = m_CmdValue;

	if (m_Flags & FLAG_CHANNEL_ON)
	{
		m_Flags |= FLAG_UPDATE_EFFECT;

		// Note restarts the count, otherwise the count goes on from the last row
		if (m_NotePackMask & MASK_NOTE)
			m_RetrigCount = m_EffectMem_Q & 0x0F;
		else
			CommandQ();
	}
}

// ----------------------------------------------------------------
// Function:	InitCommandR
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandR()
{
	const uint8 Speed = m_CmdValue >> 4;
	const uint8 Depth = m_CmdValue & 0x0F;

	if (Speed > 0)
		m_TremoloSpeed = uint8(Speed << 2);

	if (Depth > 0)
		m_TremoloDepth = uint8(Depth << 1);

	InitNoCommand();

	if (m_Flags & FLAG_CHANNEL_ON)
	{
		m_Flags |= FLAG_UPDATE_EFFECT;
		InitTremolo();
	}
}

// ----------------------------------------------------------------
// Function:	InitCommandV
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandV()
{
	if (m_CmdValue <= 0x80)
		m_pSequencer->SetGlobalVolume(m_CmdValue);

	InitNoCommand();
}

// ----------------------------------------------------------------
// Function:	InitCommandW
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandW()
{
	InitNoCommand();

	if (m_CmdValue > 0)
		m_EffectMem_W = m_CmdValue;

	if (m_EffectMem_W == 0)
		return;

	const uint8 Hi = m_EffectMem_W & 0xF0;
	const uint8 Lo = m_EffectMem_W & 0x0F;

	// IT2 checks the high nibble first and slides WFF down
	if (Hi == 0)
	{
		m_aMiscEffectData[0] = uint8(-Lo);
		m_Flags |= FLAG_ALWAYS_UPDATE_EFFECT;
	}
	else if (Lo == 0)
	{
		m_aMiscEffectData[0] = uint8(Hi >> 4);
		m_Flags |= FLAG_ALWAYS_UPDATE_EFFECT;
	}
	else if (Hi == 0xF0)
	{
		m_pSequencer->SetGlobalVolume(FMax(m_pSequencer->GetGlobalVolume() - Lo, 0));
	}
	else if (Lo == 0x0F)
	{
		m_pSequencer->SetGlobalVolume(FMin(m_pSequencer->GetGlobalVolume() + (Hi >> 4), 128));
	}
}

// ----------------------------------------------------------------
// Function:	InitCommandY
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandY()
{
	const uint8 Speed = m_CmdValue >> 4;
	const uint8 Depth = m_CmdValue & 0x0F;

	if (Speed > 0)
		m_PanbrelloSpeed = Speed;

	if (Depth > 0)
		m_PanbrelloDepth = uint8(Depth << 1);

	InitNoCommand();

	if (m_Flags & FLAG_CHANNEL_ON)
	{
		m_Flags |= FLAG_UPDATE_EFFECT;
		CommandY();
	}
}

// ----------------------------------------------------------------
// Function:	InitTremolo
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitTremolo()
{
	// Old effects repeat the last tremolo value on the first tick
	if (HasSongFlag(SONG_FLAG_OLD_EFFECTS))
	{
		m_pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_UPDATE_MIXER_VOLUME;
		CommandR2(m_LastTremoloData);
	}
	else
		CommandR();
}

// ----------------------------------------------------------------
// Function:	CommandI
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandI()
{
	FModuleVirtualChannel_IT* pSlave = m_pSlave;
	pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_RECALC_VOLUME;

	m_TremorCount--;
	if (int8(m_TremorCount) <= 0)
	{
		m_TremorOnOff ^= 1;
		m_TremorCount = m_aMiscEffectData[m_TremorOnOff];
	}

	if (m_TremorOnOff != 1)
		pSlave->m_Volume = 0;
}

// ----------------------------------------------------------------
// Function:	CommandJ
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandJ()
{
	FModuleVirtualChannel_IT* pSlave = m_pSlave;
	pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_FREQ_CHANGE;

	// IT2 steps the counter by 2 through a table of 16-bit entries
	const int Tick = GetSlideValue() + 2;
	if (Tick >= 6)
	{
		SetSlideValue(0);
		return;
	}

	SetSlideValue(Tick);

	const int Note = m_aMiscEffectData[Tick] | (m_aMiscEffectData[Tick + 1] << 8);
	const uint64 Frequency = uint64(pSlave->m_Frequency) * IT_PITCH_TABLE[Note];
	if (Frequency & 0xFFFF000000000000)
		pSlave->m_Frequency = 0;
	else
		pSlave->m_Frequency = uint32(Frequency >> 16);
}

// ----------------------------------------------------------------
// Function:	CommandQ
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandQ()
{
	m_RetrigCount--;
	if (int8(m_RetrigCount) > 0)
		return;

	m_RetrigCount = m_EffectMem_Q & 0x0F;

	// Fade the old note on a spare slave in instrument mode or on the second mixer voice in sample mode
	FModuleVirtualChannel_IT* pSlave = m_pSlave;
	if (m_pSequencer->IsInstrumentMode())
	{
		for (int i = 0; i < m_pSequencer->GetNumSlaves(); i++)
		{
			FModuleVirtualChannel_IT* pFree = m_pSequencer->GetSlave(i);
			if (!(pFree->m_Flags & FModuleVirtualChannel_IT::FLAG_CHAN_ON))
			{
				pFree->CopySlave(*pSlave);
				pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_NOTE_STOP;
				pSlave->m_HostChannelNum |= FModuleVirtualChannel_IT::HOST_DISOWNED;

				pSlave = pFree;
				m_pSlave = pFree;
				break;
			}
		}
	}
	pSlave->m_Frac32 = 0;
	pSlave->m_SamplingPosition = 0;
	pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_UPDATE_MIXER_VOLUME | FModuleVirtualChannel_IT::FLAG_NEW_NOTE | FModuleVirtualChannel_IT::FLAG_LOOP_CHANGED;

	// IT2 clamps 1x - 5x at 0 and 9x - Fx at 64
	int Volume = pSlave->m_VolumeSet;
	switch (m_EffectMem_Q >> 4)
	{
		case 0x1:
			Volume = FMax(Volume - 1, 0);
			break;
		case 0x2:
			Volume = FMax(Volume - 2, 0);
			break;
		case 0x3:
			Volume = FMax(Volume - 4, 0);
			break;
		case 0x4:
			Volume = FMax(Volume - 8, 0);
			break;
		case 0x5:
			Volume = FMax(Volume - 16, 0);
			break;
		case 0x6:
			Volume = (Volume << 1) / 3;
			break;
		case 0x7:
			Volume >>= 1;
			break;
		case 0x9:
			Volume = FMin(Volume + 1, 64);
			break;
		case 0xA:
			Volume = FMin(Volume + 2, 64);
			break;
		case 0xB:
			Volume = FMin(Volume + 4, 64);
			break;
		case 0xC:
			Volume = FMin(Volume + 8, 64);
			break;
		case 0xD:
			Volume = FMin(Volume + 16, 64);
			break;
		case 0xE:
			Volume = FMin((Volume * 3) >> 1, 64);
			break;
		case 0xF:
			Volume = FMin(Volume << 1, 64);
			break;
		default:
			// 0x and 8x keep the volume
			return;
	}

	SetVolume(pSlave, Volume);
}

// ----------------------------------------------------------------
// Function:	CommandR
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandR()
{
	m_pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_RECALC_VOLUME;

	m_TremoloPos = uint8(m_TremoloPos + m_TremoloSpeed);

	int8 TremoloData;
	if (m_TremoloWaveform == 3)
		TremoloData = int8((m_pSequencer->GenerateRandom() & 127) - 64);
	else
		TremoloData = FModuleVirtualChannel_IT::GetFineWaveform(m_TremoloWaveform, m_TremoloPos);

	m_LastTremoloData = TremoloData;
	CommandR2(TremoloData);
}

// ----------------------------------------------------------------
// Function:	CommandR2
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandR2(int TremoloData)
{
	TremoloData = int8((((TremoloData * int8(m_TremoloDepth)) << 2) + 128) >> 8);

	m_pSlave->m_Volume = uint8(FClamp(m_pSlave->m_Volume + TremoloData, 0, 64));
}

// ----------------------------------------------------------------
// Function:	CommandW
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandW()
{
	m_pSequencer->SetGlobalVolume(FClamp(m_pSequencer->GetGlobalVolume() + int8(m_aMiscEffectData[0]), 0, 128));
}

// ----------------------------------------------------------------
// Function:	CommandY
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::CommandY()
{
	if (!(m_Flags & FLAG_CHANNEL_ON))
		return;

	FModuleVirtualChannel_IT* pSlave = m_pSlave;

	int8 PanData;
	if (m_PanbrelloWaveform >= 3)
	{
		// Random waveform holds a value for the speed in ticks
		m_PanbrelloPos--;
		if (int8(m_PanbrelloPos) <= 0)
		{
			m_PanbrelloPos = m_PanbrelloSpeed;
			m_LastPanbrelloData = PanData = int8((m_pSequencer->GenerateRandom() & 127) - 64);
		}
		else
		{
			PanData = m_LastPanbrelloData;
		}
	}
	else
	{
		m_PanbrelloPos = uint8(m_PanbrelloPos + m_PanbrelloSpeed);
		PanData = FModuleVirtualChannel_IT::GetFineWaveform(m_PanbrelloWaveform, m_PanbrelloPos);
	}

	if (pSlave->m_PanSet != FModuleVirtualChannel_IT::PAN_SURROUND)
	{
		const int Pan = int8((((PanData * int8(m_PanbrelloDepth)) << 2) + 128) >> 8) + pSlave->m_PanSet;

		pSlave->m_Flags |= FModuleVirtualChannel_IT::FLAG_RECALC_PAN;
		pSlave->m_Pan = uint8(FClamp(Pan, 0, 64));
	}
}

// ----------------------------------------------------------------
// Function:	InitCommandZ
// Description:	N/A
// ----------------------------------------------------------------
void FModuleChannel_IT::InitCommandZ()
{
	InitNoCommand();

	// Z80 - ZFF run their own macro and Z00 - Z7F the macro that SFx selects with the value as z
	if (m_CmdValue >= 0x80)
		m_pSequencer->SendMIDIMacro(this, m_pSlave, FModuleSequencer_IT::MIDI_MACRO_ZXX + ((m_CmdValue & 0x7F) << 5));
	else
		m_pSequencer->SendMIDIMacro(this, m_pSlave, FModuleSequencer_IT::MIDI_MACRO_SFX + ((m_EffectMem_SFx & 0xF) << 5));
}

// ----------------------------------------------------------------
// Function:	GetSong
// Description:	N/A
// ----------------------------------------------------------------
const FModuleSong_IT* FModuleChannel_IT::GetSong() const
{
	return m_pSequencer->GetSong();
}

// ----------------------------------------------------------------
// Function:	HasSongFlag
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleChannel_IT::HasSongFlag(int Flag) const
{
	return GetSong()->HasFlag(Flag);
}

// ----------------------------------------------------------------
// Function:	ToITNote
// Description:	N/A
// ----------------------------------------------------------------
uint8 FModuleChannel_IT::ToITNote(int Note)
{
	switch (Note)
	{
		case F_MOD_NOTE_KEY_OFF:
			return NOTE_OFF;
		case F_MOD_NOTE_CUT:
			return NOTE_CUT;
		case F_MOD_NOTE_FADE:
			return NOTE_FADE;
		default:
			return uint8(Note);
	}
}
