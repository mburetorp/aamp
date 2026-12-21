// ----------------------------------------------------------------
// File: mod_channel_ft2.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/audio/mod/replayer/mod_channel.h>
#include "mod_sequencer_ft2.h"

// ----------------------------------------------------------------
// Class:		FModuleChannel_FT2
// Description:	Fasttracker II channel
// ----------------------------------------------------------------
class FModuleChannel_FT2 : public FModuleChannel
{
	struct LEnvelopeState
	{
		// Restart from the first point
		void Retrig();
		// Stop the counter before the point it runs toward
		void KeyOff(const FModuleInstrument::LEnvelope& Envelope);
		// Jump to a tick
		void SetPosition(const FModuleInstrument::LEnvelope& Envelope, int Tick);
		// Advance one tick and return the value in 8.8 fixed point
		int16 Tick(const FModuleInstrument::LEnvelope& Envelope, bool bSustainActive);

		uint16 m_Counter = 0;							// Ticks, compared with the x of the point it runs toward
		uint8 m_iPoint = 0;								// Point the counter runs toward
		int16 m_Amplitude = 0;							// Value in 8.8 fixed point
		int16 m_Slope = 0;								// Amplitude step per tick
	};

public:
	static constexpr int MAX_PERIOD			= 32000;	// MAX_FRQ in FT2

	// Song format flags
	enum
	{
		FLAG_LINEAR_FREQUENCY_TABLE			= F_BIT(0),	// Linear period scale, if not set Amiga scale is assumed
		FLAG_NO_PANNING_RESET				= F_BIT(1)	// Used when playing .MOD with Fasttracker II emulation
	};

	// Volume column effects
	enum
	{
		VOLCOL_VOLUME_SLIDE_DOWN			= 0x6,
		VOLCOL_VOLUME_SLIDE_UP				= 0x7,
		VOLCOL_FINE_VOLUME_SLIDE_DOWN		= 0x8,
		VOLCOL_FINE_VOLUME_SLIDE_UP			= 0x9,
		VOLCOL_SET_VIBRATO_SPEED			= 0xA,
		VOLCOL_VIBRATO						= 0xB,
		VOLCOL_SET_PANNING_POSITION			= 0xC,
		VOLCOL_PANNING_SLIDE_LEFT			= 0xD,
		VOLCOL_PANNING_SLIDE_RIGHT			= 0xE,
		VOLCOL_TONE_PORTA					= 0xF
	};

	// Effects
	enum
	{
		EFFECT_ARPEGGIO						= 0x0,
		EFFECT_PORTA_UP						= 0x1,
		EFFECT_PORTA_DOWN					= 0x2,
		EFFECT_TONE_PORTA					= 0x3,
		EFFECT_VIBRATO						= 0x4,
		EFFECT_VOLSLIDE_TONE_PORTA			= 0x5,
		EFFECT_VOLSLIDE_VIBRATO				= 0x6,
		EFFECT_TREMOLO						= 0x7,
		EFFECT_SET_PANNING					= 0x8,
		EFFECT_SAMPLE_OFFSET				= 0x9,
		EFFECT_VOLUME_SLIDE					= 0xA,
		EFFECT_PATTERN_JUMP					= 0xB,
		EFFECT_SET_VOLUME					= 0xC,
		EFFECT_PATTERN_BREAK				= 0xD,
		EFFECT_E_COMMANDS					= 0xE,
		EFFECT_SET_SPEED					= 0xF,
		EFFECT_SET_GLOBAL_VOLUME			= 0x10,
		EFFECT_GLOBAL_VOLUME_SLIDE			= 0x11,
		EFFECT_KEY_OFF						= 0x14,
		EFFECT_SET_ENVELOPE_POSITION		= 0x15,
		EFFECT_PANNING_SLIDE				= 0x19,
		EFFECT_MULTI_RETRIG					= 0x1B,
		EFFECT_TREMOR						= 0x1D,
		EFFECT_EXTRA_FINE_PORTA				= 0x21
	};

	// Extra fine portamento effects (X1y and X2y)
	enum
	{
		EFFECT_EXTRA_FINE_PORTA_UP			= 0x1,
		EFFECT_EXTRA_FINE_PORTA_DOWN		= 0x2
	};

	// Extended effects (Exy)
	enum
	{
		EFFECT_E_FINE_PORTA_UP				= 0x1,
		EFFECT_E_FINE_PORTA_DOWN			= 0x2,
		EFFECT_E_SET_GLISSANDO_CTRL			= 0x3,
		EFFECT_E_SET_VIBRATO_CTRL			= 0x4,
		EFFECT_E_SET_FINETUNE				= 0x5,
		EFFECT_E_PATTERN_REPEAT				= 0x6,
		EFFECT_E_SET_TREMOLO_CTRL			= 0x7,
		EFFECT_E_RETRIG						= 0x9,
		EFFECT_E_FINE_VOLSLIDE_UP			= 0xA,
		EFFECT_E_FINE_VOLSLIDE_DOWN			= 0xB,
		EFFECT_E_NOTE_CUT					= 0xC,
		EFFECT_E_NOTE_DELAY					= 0xD,
		EFFECT_E_PATTERN_DELAY				= 0xE
	};

public:
	explicit FModuleChannel_FT2(FModuleSequencer_FT2* pSequencer);
	~FModuleChannel_FT2() = default;

	// Called every time a new pattern is played
	virtual void ResetPattern(FModuleState*) override { }
	// Returns the encoded loop state or 0 outside a loop
	virtual uint32 GetPatternLoopState() const override { return m_PatternRepeatCount >= 0 ? uint32(m_PatternRepeatStart) << 16 | uint32(m_PatternRepeatCount + 1) : 0; }
	// Read the row event
	virtual void ProcessRow(FModuleState* pState, const FModuleNote& Note) override;
	// Run the effects on the ticks after tick 0
	virtual void ProcessEffects(FModuleState* pState) override;

	// Compute final volume including the global volume
	virtual void ComputeFinalVolume(int& rVolumeL, int& rVolumeR) const override;
	// Compute frequency from the final period
	virtual int ComputeFinalFrequency() const override;

	// Keep the global volume the mixer gets on this tick
	void LatchMixerGlobalVolume(bool bGlobalVolumeChanged);

private:
	// Trigger a note and return the note period
	int HandleNewNote(int NoteNumber, bool bTonePorta);
	// Start the last note again for E90, E9x and Rxy
	void RetrigNote();

	// Update instrument effects
	void ProcessInstrument(const FModuleState* pState);
	// Update the instrument auto vibrato
	void ProcessInstrumentVibrato();

	// Returns the period with all modifiers applied
	int ComputeFinalPeriod() const;
	// Returns the period of a note at a finetune
	int ComputeNotePeriod(int Note, int FineTune) const;
	// Returns the FT2 note period
	int ComputeTonePeriod(int Tone) const;
	// Snap period to the note table and raise it by the arpeggio note
	int ComputeArpeggioPeriod(int Period, int Note) const;

	// Clear the previous row vibrato or arpeggio
	void ResetPeriodAdd();
	// Reset the volume, envelopes and auto vibrato
	void ResetInstrument();
	// Retrig effect waveforms, envelopes, fade out and auto vibrato
	void RetrigEnvelopeVibrato();
	// Reset volume and panning to the sample
	void RetrigVolume();
	// Set the volume and drop the tremolo volume
	void SetVolume(int Volume);
	// Raise the period to lower pitch
	void RaisePeriod(int Delta);
	// Lower the period to raise pitch
	void LowerPeriod(int Delta);

	// Run the effects on tick 0
	void InitEffects(FModuleState* pState, int NotePeriod);
	// Start a delayed note
	void InitNoteDelay(const FModuleState* pState);
	// Store the volume slide speed
	void InitVolumeSlide(int8 UpSpeed, int8 DownSpeed);
	// Slide the volume
	void UpdateVolumeSlide();
	// Store the global volume slide speed
	void InitGlobalVolumeSlide(int8 UpSpeed, int8 DownSpeed);
	// Slide the global volume
	void UpdateGlobalVolumeSlide(FModuleState* pState);
	// Store the panning slide speed
	void InitPanSlide(int8 RightSpeed, int8 LeftSpeed);
	// Slide the panning
	void UpdatePanSlide();
	// Store the portamento up speed
	void InitPortaUp(uint8 Speed);
	// Slide the pitch up
	void UpdatePortaUp();
	// Store the portamento down speed
	void InitPortaDown(uint8 Speed);
	// Slide the pitch down
	void UpdatePortaDown();
	// Store the tone portamento target and speed
	void InitTonePorta(int NotePeriod, int Speed);
	// Slide the period to the target
	void UpdateTonePorta();
	// Slide the pitch up once
	void DoFinePortaUp(uint8 Speed);
	// Slide the pitch down once
	void DoFinePortaDown(uint8 Speed);
	// Slide the pitch up once in finer steps
	void DoExtraFinePortaUp(uint8 Speed);
	// Slide the pitch down once in finer steps
	void DoExtraFinePortaDown(uint8 Speed);
	// Set volume to 0 on the delay tick
	void DoNoteCut(int Delay, int CurrentTick);
	// Release the sustain and cut the volume when there is no volume envelope
	void KeyOff();
	// Trigger the delayed note on the delay tick
	void DoNoteDelay(FModuleState* pState, int Delay);
	// Slide the volume once
	void DoFineVolumeSlide(int8 Speed);
	// Cycle through the base note and two arpeggio notes
	void DoArpeggio(FModuleState* pState);
	// Store the vibrato speed and depth
	void InitVibrato(uint8 Speed, uint8 Depth);
	// Apply vibrato to the period
	void UpdateVibrato();
	// Store the tremolo speed and depth
	void InitTremolo(uint8 Speed, uint8 Depth);
	// Apply tremolo to the volume
	void UpdateTremolo();
	// Start the note at the offset
	void DoSampleOffset(int SampleOffset);
	// Store the multi retrig volume change and rate
	void InitMultiRetrig(uint8 Vol, uint8 Rate);
	// Trigger the note again and change the volume
	void UpdateMultiRetrig();
	// Store the tremor on and off time
	void InitTremor(uint8 OnTime, uint8 OffTime);
	// Turn the volume on and off
	void UpdateTremor();
	// Set the loop start or jump back to it
	void DoPatternRepeat(FModuleState* pState, int Count);

	// Returns true if the row has a tone portamento
	bool IsTonePortamento() const;
	// Returns true if the row has an EDx with a delay
	bool IsNoteDelay() const { return m_Note.m_Effect == EFFECT_E_COMMANDS && m_Note.GetEffectParamX() == EFFECT_E_NOTE_DELAY && m_Note.GetEffectParamY() > 0; }
	// Returns true if the note is a key off
	bool IsKeyOffNote() const { return m_Note.m_NoteNumber == F_MOD_NOTE_KEY_OFF; }
	// Returns true if the row has a K00 without a tone portamento
	bool IsKeyOffEffect() const { return m_Note.m_Effect == EFFECT_KEY_OFF && m_Note.m_EffectParam == 0 && !IsTonePortamento(); }
	// Returns true if a FLAG_* flag is set
	bool HasSongFlag(int Flag) const { return GetSong()->HasFlag(Flag); }

	// Returns the active instrument as an FT2 instrument
	const FModuleInstrument_FT2* GetActiveInstrument() const { return static_cast<const FModuleInstrument_FT2*>(FModuleChannel::GetActiveInstrument()); }
	// Returns the FT2 song
	const FModuleSong_FT2* GetSong() const { return m_pSequencer->GetSong(); }

private:
	FModuleSequencer_FT2* m_pSequencer;
	int32 m_SampleOffset = 0;
	int32 m_PatternRepeatStart = 0;
	int32 m_PatternRepeatCount = -1;
	int16 m_PortaUpSpeed = 0;
	int16 m_PortaDownSpeed = 0;
	int16 m_TonePortaSpeed = 0;
	int16 m_TonePortaPeriodTarget = 0;
	uint8 m_FinePortaUpSpeed = 0;
	uint8 m_FinePortaDownSpeed = 0;
	uint8 m_ExtraFinePortaUpSpeed = 0;
	uint8 m_ExtraFinePortaDownSpeed = 0;
	uint8 m_GlissandoControl = 0;
	uint8 m_VibratoPosition = 32;
	uint8 m_VibratoControl = 0;
	uint8 m_VibratoSpeed = 0;
	uint8 m_VibratoDepth = 0;
	uint8 m_TremoloPosition = 32;
	uint8 m_TremoloControl = 0;
	uint8 m_TremoloSpeed = 0;
	uint8 m_TremoloDepth = 0;
	uint8 m_MultiRetrigTick = 0;
	uint8 m_MultiRetrigRate = 1;
	uint8 m_MultiRetrigVol = 0;
	bool m_bTremorMute = true;							// Starts muted with no ticks left so the first tremor tick unmutes
	uint8 m_TremorCount = 0;
	uint8 m_TremorOn = 0;
	uint8 m_TremorOff = 0;
	int8 m_TonePortaDirection = 0;						// 1 raises the period, -1 lowers it and 0 stops tone portamento
	int8 m_VolumeSlideSpeed = 0;
	uint8 m_FineVolumeSlideUpSpeed = 0;
	uint8 m_FineVolumeSlideDownSpeed = 0;
	int8 m_GlobalVolumeSlideSpeed = 0;
	uint8 m_GlobalVolume = 64;							// Global volume read when the channel was last processed
	uint8 m_MixerGlobalVolume = 64;						// Global volume of the last volume the mixer got
	int8 m_PanSlideSpeed = 0;
	int8 m_LastFineTune = 0;
	int8 m_LastNoteNumber = -1;							// Last triggered note, used by retriggers and note delays without a note
	uint8 m_PrevEffect = 0;								// Effect of the previous row
	uint8 m_PrevEffectParam = 0;						// Effect parameter of the previous row

	// Instrument Envelope & Vibrato
	bool m_bKeyOff = true;
	LEnvelopeState m_VolumeEnvelope;
	LEnvelopeState m_PanningEnvelope;
	uint8 m_EnvelopeVolume = 64;						// 0 - 64, FT2 keeps up to 255 from a point above 64
	int16 m_EnvelopePanning = 32 << 8;					// 0 - 64 in 8.8 fixed point, FT2 keeps any value from a point above 64
	uint8 m_InstVibPosition = 0;
	uint16 m_InstVibAmp = 0;							// Amplitude in 8.8 fixed point
	uint16 m_InstVibSweep = 0;							// Amplitude step per tick while sweeping
	uint16 m_FadeOutVolume = 0;							// 0x0 - 0x8000
	uint16 m_FadeOutSpeed = 0;							// Fade out per tick after key off
};
