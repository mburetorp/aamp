// ----------------------------------------------------------------
// File: mod_channel_it.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_channel.h>
#include "mod_song_it.h"

class FModuleSequencer_IT;
class FModuleVirtualChannel_IT;

// ----------------------------------------------------------------
// Class:		FModuleChannel_IT
// Description:	Impulse Tracker host channel
// ----------------------------------------------------------------
class FModuleChannel_IT : public FModuleChannel
{
	friend class FModuleVirtualChannel_IT;
	friend class FModuleSequencer_IT;

public:
	// Host flags
	enum
	{
		FLAG_UPDATE_EFFECT				= F_BIT(0),
		FLAG_ALWAYS_UPDATE_EFFECT		= F_BIT(1),
		FLAG_CHANNEL_ON					= F_BIT(2),
		FLAG_PITCH_SLIDE_ONGOING		= F_BIT(4),
		FLAG_ROW_UPDATED				= F_BIT(6),
		FLAG_APPLY_RANDOM_VOLUME		= F_BIT(7),
		FLAG_UPDATE_VOLCOL				= F_BIT(8)
	};

	// Song format flags matching the IT header flags
	enum
	{
		SONG_FLAG_STEREO				= F_BIT(0),
		SONG_FLAG_INSTRUMENT_MODE		= F_BIT(2),
		SONG_FLAG_LINEAR_SLIDES			= F_BIT(3),
		SONG_FLAG_OLD_EFFECTS			= F_BIT(4),
		SONG_FLAG_COMPATIBLE_GXX		= F_BIT(5)
	};

	// Notes of TranslatedNote from 120 and up
	enum
	{
		NOTE_FADE						= 253,
		NOTE_CUT						= 254,
		NOTE_OFF						= 255
	};

	// Fields of a cell, NotePackMask in IT with the bit of a stored and of a reused field
	enum
	{
		MASK_NOTE						= 0x11,
		MASK_INSTRUMENT					= 0x22,
		MASK_VOLUME_COLUMN				= 0x44,
		MASK_EFFECT						= 0x88
	};

	// Volume column commands from 65 and up
	enum
	{
		VOLCMD_FINE_VOLUME_SLIDE_UP,
		VOLCMD_FINE_VOLUME_SLIDE_DOWN,
		VOLCMD_VOLUME_SLIDE_UP,
		VOLCMD_VOLUME_SLIDE_DOWN,
		VOLCMD_PORTA_DOWN,
		VOLCMD_PORTA_UP,
		VOLCMD_TONE_PORTA,
		VOLCMD_VIBRATO
	};

	// Commands
	enum
	{
		CMD_NONE,
		CMD_SET_SPEED,
		CMD_JUMP_TO_ORDER,
		CMD_BREAK_TO_ROW,
		CMD_VOLUME_SLIDE,
		CMD_PORTA_DOWN,
		CMD_PORTA_UP,
		CMD_TONE_PORTA,
		CMD_VIBRATO,
		CMD_TREMOR,
		CMD_ARPEGGIO,
		CMD_VIBRATO_VOLUME_SLIDE,
		CMD_TONE_PORTA_VOLUME_SLIDE,
		CMD_SET_CHANNEL_VOLUME,
		CMD_CHANNEL_VOLUME_SLIDE,
		CMD_SAMPLE_OFFSET,
		CMD_PANNING_SLIDE,
		CMD_RETRIG,
		CMD_TREMOLO,
		CMD_SPECIAL,
		CMD_TEMPO,
		CMD_FINE_VIBRATO,
		CMD_SET_GLOBAL_VOLUME,
		CMD_GLOBAL_VOLUME_SLIDE,
		CMD_SET_PANNING,
		CMD_PANBRELLO,
		CMD_MIDI_MACRO
	};

	// Commands of Sxy
	enum
	{
		SPECIAL_VIBRATO_WAVEFORM		= 0x30,
		SPECIAL_TREMOLO_WAVEFORM		= 0x40,
		SPECIAL_PANBRELLO_WAVEFORM		= 0x50,
		SPECIAL_EXTRA_TICKS				= 0x60,
		SPECIAL_INSTRUMENT				= 0x70,
		SPECIAL_SET_PANNING				= 0x80,
		SPECIAL_SURROUND				= 0x90,
		SPECIAL_HIGH_OFFSET				= 0xA0,
		SPECIAL_PATTERN_LOOP			= 0xB0,
		SPECIAL_NOTE_CUT				= 0xC0,
		SPECIAL_NOTE_DELAY				= 0xD0,
		SPECIAL_PATTERN_DELAY			= 0xE0,
		SPECIAL_MIDI_MACRO				= 0xF0
	};

public:
	FModuleChannel_IT(FModuleSequencer_IT* pSequencer, int iChannel);
	~FModuleChannel_IT() = default;

	// Called every time a new pattern is played
	virtual void ResetPattern(FModuleState*) override { }
	// Read the cell and run the command on tick 0
	virtual void ProcessRow(FModuleState* pState, const FModuleNote& Note) override;
	// Run the command after tick 0 and throughout repeated rows
	virtual void ProcessEffects(FModuleState* pState) override;
	// Returns the start row and count of SBx in one value
	virtual uint32 GetPatternLoopState() const override { return m_PattLoopCount != 0 ? uint32(m_PattLoopStartRow) << 8 | m_PattLoopCount : 0; }
	// Update note memory from skipped cells
	void SkipNote(const FModuleNote& Note);

	// Set both volumes to 0 for the host
	virtual void ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const override { rVolumeL = rVolumeR = 0; }
	// Returns 0 for the unmixed host
	virtual int ComputeFinalFrequency() const override { return 0; }

private:
	// Translate the note and sample and run the cell command
	void PreInitCommand();
	// Mute the slave of a muted channel
	void MuteSlave();
	// Run the cell command on tick 0
	void InitCommand();
	// Run the cell command after tick 0
	void UpdateCommand();
	// Play the note, instrument and volume column of a cell
	void InitNoCommand();
	// Use the volume column or the default sample volume
	void NoOldEffect(uint8 Flags);
	// Store row flags
	void InitNoCommand3(uint8 Flags);
	// Set loop and volume on note start or release
	void InitNoCommand11(FModuleVirtualChannel_IT* pSlave, uint8 Flags);
	// Set host and slave pan (0 - 64 or PAN_SURROUND)
	void SetPan(int Pan);
	// Set host and slave volume (0 - 64)
	void SetVolume(FModuleVirtualChannel_IT* pSlave, int Volume);
	// Set channel volume on host and slave (0 - 64)
	void SetChannelVolume(int Volume);
	// Returns the slave for the new note or nullptr on failure
	FModuleVirtualChannel_IT* AllocateChannel(uint8& rFlags);
	// Returns the slave in sample mode or nullptr on failure
	FModuleVirtualChannel_IT* AllocateChannelSample(uint8& rFlags);
	// Returns the slave in instrument mode or nullptr on failure
	FModuleVirtualChannel_IT* AllocateChannelInstrument(FModuleVirtualChannel_IT* pSlave, const FModuleInstrument_IT* pInstrument, uint8& rFlags);
	// Returns the slave of the channel that the duplicate check of an instrument matches or nullptr
	FModuleVirtualChannel_IT* DuplicateCheck(const FModuleInstrument_IT* pInstrument, uint8 DCValue) const;
	// Prepare the slave for a new instrument note
	void InitPlayInstrument(FModuleVirtualChannel_IT* pSlave, const FModuleInstrument_IT* pInstrument);
	// Apply random volume and pan to the slave
	void ApplyRandomValues();

	// Returns the sample of a 1 based sample number or nullptr if it does not play
	const FModuleSample* GetPlayableSample(int SampleNumber) const;
	// Returns the instrument of a 1 based instrument number or nullptr if it is not in the song
	const FModuleInstrument_IT* GetInstrument(int InstrumentNumber) const;

	// Run the volume column command on tick 0
	void InitVolumeEffect();
	// Run the volume column command after tick 0
	void UpdateVolumeEffect();
	// Slide volume up
	void VolumeCommandC();
	// Slide volume down
	void VolumeCommandD();
	// Slide pitch down
	void VolumeCommandE();
	// Slide pitch up
	void VolumeCommandF();
	// Apply tone portamento
	void VolumeCommandG();
	// Start vibrato on tick 0
	void InitVibrato();

	// Axx
	void InitCommandA();
	// Bxx
	void InitCommandB();
	// Cxx
	void InitCommandC();
	// Dxy
	void InitCommandD();
	// Dxy, Kxy and Lxy on tick 0
	void InitCommandD7(FModuleVirtualChannel_IT* pSlave);
	// Dxy slide
	void CommandD();
	// Exx
	void InitCommandE();
	// Fxx
	void InitCommandF();
	// Gxx
	void InitCommandG();
	// Gxx, Lxx and the volume column tone portamento on tick 0
	void InitCommandG11();
	// Change the portamento sample, returns false on failure
	bool ChangeSample(FModuleVirtualChannel_IT* pSlave, int iSample);
	// Hxy
	void InitCommandH();
	// Kxy
	void InitCommandK();
	// Lxy
	void InitCommandL();
	// Mxx
	void InitCommandM();
	// Nxy
	void InitCommandN();
	// Nxy slide
	void CommandN();
	// Oxx
	void InitCommandO();
	// Pxy
	void InitCommandP();
	// Exx slide
	void CommandE();
	// Fxx slide
	void CommandF();
	// Gxx slide
	void CommandG();
	// Hxy and Uxy vibrato
	void CommandH();
	// Slide the frequency by a vibrato value
	void CommandH5(int VibratoData);
	// Kxy vibrato and slide
	void CommandK();
	// Lxy tone portamento and slide
	void CommandL();
	// Pxy slide
	void CommandP();
	// Lower the base frequency
	void SlideDown(int SlideValue);
	// Raise the base frequency
	void SlideUp(int SlideValue);
	// Returns the slide value of Exx, Fxx and Gxx
	int GetSlideValue() const { return m_aMiscEffectData[0] | (m_aMiscEffectData[1] << 8); }
	// Set the slide value of Exx, Fxx and Gxx
	void SetSlideValue(int SlideValue);
	// Sxy
	void InitCommandS();
	// Run SCx and SDx after tick 0
	void CommandS();
	// Txx
	void InitCommandT();
	// Txx slide
	void CommandT();
	// Uxy
	void InitCommandU();
	// Xxx
	void InitCommandX();
	// Ixy
	void InitCommandI();
	// Jxy
	void InitCommandJ();
	// Qxy
	void InitCommandQ();
	// Rxy
	void InitCommandR();
	// Vxx
	void InitCommandV();
	// Wxy
	void InitCommandW();
	// Yxy
	void InitCommandY();
	// Start Rxy tremolo on tick 0
	void InitTremolo();
	// Ixy tremor
	void CommandI();
	// Jxy arpeggio
	void CommandJ();
	// Qxy retrig
	void CommandQ();
	// Rxy tremolo
	void CommandR();
	// Adjust tick volume for tremolo
	void CommandR2(int TremoloData);
	// Wxy slide
	void CommandW();
	// Yxy panbrello
	void CommandY();
	// Zxx
	void InitCommandZ();
	// Returns the IT song
	const FModuleSong_IT* GetSong() const;
	// Returns true if a SONG_FLAG_* flag is set
	bool HasSongFlag(int Flag) const;

	// Convert a note to an IT note byte
	static uint8 ToITNote(int Note);

private:
	FModuleSequencer_IT* m_pSequencer;
	FModuleVirtualChannel_IT* m_pSlave = nullptr;	// Slave channel the notes play on, kept after the slave has been let go

	uint8 m_aMiscEffectData[16] = {};				// State of the command that plays
	uint32 m_PortaFreq = 0;							// Frequency the tone portamento slides to
	uint16 m_Flags = 0;								// FLAG_* of the channel
	uint8 m_NotePackMask = 0;						// Fields of the current cell
	uint8 m_RawNote = 0;							// Note of the cell, 253 - 255 for fade, cut and off
	uint8 m_Instrument = 0;							// 1 based instrument of the cell
	uint8 m_RawVolumeColumn = 0;					// Volume column of the cell
	uint8 m_Cmd = 0;								// Command of the cell, 1 for A
	uint8 m_CmdValue = 0;							// Command value of the cell
	uint8 m_TranslatedNote = 0;						// Note that plays
	uint8 m_Sample = 0;								// 1 based sample that plays
	uint8 m_VolumeSet = 0;							// Volume of new notes (0 - 64)
	uint8 m_VolumeCmd = 0;							// Volume column command of the cell
	uint8 m_VolumeCmdValue = 0;						// Last value of the volume column volume slides
	int8 m_VolumeSlideDelta = 0;					// Volume step per tick of Dxy
	uint8 m_EffectMem_DKL = 0;						// Last value of Dxy, Kxy and Lxy
	uint8 m_EffectMem_N = 0;						// Last value of Nxy
	uint8 m_EffectMem_O = 0;						// Last value of Oxx
	uint8 m_EffectMem_P = 0;						// Last value of Pxy
	uint8 m_HighSampleOffset = 0;					// High byte of Oxx set by SAx
	uint8 m_EffectMem_EFG = 0;						// Last value of Exx, Fxx and Gxx
	uint8 m_EffectMem_G_Compat = 0;					// Last value of Gxx with compatible Gxx
	uint8 m_VibratoWaveform = 0;					// Waveform of the vibrato (0 - 3), 3 is random
	uint8 m_VibratoPos = 0;							// Waveform position of the vibrato
	uint8 m_VibratoDepth = 0;						// Depth of the vibrato
	uint8 m_VibratoSpeed = 0;						// Speed of the vibrato
	int8 m_LastVibratoData = 0;						// Waveform value of the last vibrato tick
	uint8 m_TremoloWaveform = 0;					// Waveform of the tremolo (0 - 3), 3 is random
	uint8 m_TremoloPos = 0;							// Waveform position of the tremolo
	uint8 m_TremoloDepth = 0;						// Depth of the tremolo
	uint8 m_TremoloSpeed = 0;						// Speed of the tremolo
	int8 m_LastTremoloData = 0;						// Waveform value of the last tremolo tick
	uint8 m_PanbrelloWaveform = 0;					// Waveform of the panbrello (0 - 3), 3 is random
	uint8 m_PanbrelloPos = 0;						// Waveform position or ticks to the next random value
	uint8 m_PanbrelloDepth = 0;						// Depth of the panbrello
	uint8 m_PanbrelloSpeed = 0;						// Speed of the panbrello
	int8 m_LastPanbrelloData = 0;					// Last random value of the panbrello
	uint8 m_EffectMem_I = 0;						// Last value of Ixy
	uint8 m_EffectMem_J = 0;						// Last value of Jxy
	uint8 m_EffectMem_Q = 0;						// Last value of Qxy
	uint8 m_EffectMem_W = 0;						// Last value of Wxy
	uint8 m_TremorCount = 0;						// Ticks left of the tremor state
	uint8 m_TremorOnOff = 0;						// 1 while the tremor plays the note
	uint8 m_RetrigCount = 0;						// Ticks left to the next retrig
	uint8 m_EffectMem_S = 0;						// Last value of Sxy
	uint8 m_EffectMem_T = 0;						// Last value of Txx
	uint8 m_EffectMem_SFx = 0;						// Macro of Zxx below 80, set by SFx
	uint8 m_PattLoopStartRow = 0;					// Row SBx jumps back to
	uint8 m_PattLoopCount = 0;						// Jumps back of SBx left
	uint8 m_ChannelPan;								// Pan of new notes (0 - 64 or PAN_SURROUND)
	uint8 m_ChannelVolume;							// Channel volume (0 - 64)

	bool m_bMuted;									// Channel is muted
};
