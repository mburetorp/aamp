// ----------------------------------------------------------------
// File: mod_instrument.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/base/types/uniqueptr.h>
#include "mod_waveform.h"
#include "mod_constants.h"

// ----------------------------------------------------------------
// Struct:		FModuleVibrato
// Description:	Auto vibrato parameters of an FT2 instrument or an IT sample
// ----------------------------------------------------------------
struct FModuleVibrato
{
	uint8 m_Type = 0;								// Waveform, value depends on mod type
	uint8 m_Sweep = 0;								// Ticks to full depth in FT2 and depth increase per tick in IT
	uint8 m_Depth = 0;								// Depth
	uint8 m_Rate = 0;								// Waveform position increase per tick
};

// ----------------------------------------------------------------
// Struct:		FModuleAdlibInstrument
// Description:	OPL2 registers and parameters of an S3M AdLib instrument
// ----------------------------------------------------------------
struct FModuleAdlibInstrument
{
	uint8 m_aRegisters[11] = {};					// Modulator and carrier pairs of registers 20h, 40h, 60h, 80h and E0h followed by C0h
	uint8 m_Volume = 0;								// Volume as stored in the file
	uint16 m_C4Frequency = 0;						// C4 frequency as stored in the file
	bool m_bMelody = false;							// Melody instrument, the only type that plays
};

// ----------------------------------------------------------------
// Struct:		FModuleSample
// Description:	N/A
// ----------------------------------------------------------------
struct FModuleSample
{
	using LLoopMode = FModuleWaveform::LLoopMode;

	FModuleWaveform m_Waveform;						// Waveform is created with the parameters below
	LLoopMode m_LoopMode = LLoopMode::NONE;			// Loop mode
	LLoopMode m_SustainLoopMode = LLoopMode::NONE;	// IT only: Sustain loop mode
	FModuleVibrato m_Vibrato;						// IT only: Auto vibrato
	int32 m_nSamples = 0;							// Number of PCM samples
	int32 m_LoopStart = 0;							// Loop start sample position
	int32 m_LoopEnd = 0;							// Loop end sample position
	int32 m_SustainLoopStart = 0;					// IT only: Sustain loop start sample position
	int32 m_SustainLoopEnd = 0;						// IT only: Sustain loop end sample position
	int32 m_FineTune = 0;							// Value depends on mod type
	uint8 m_Volume = 0;								// 0 - 64
	uint8 m_GlobalVolume = 64;						// IT only: 0 - 64
	uint8 m_Panning = 0;							// 0 - 255 (0 - 64 in IT)
	sint8 m_RelativeNote = 0;						// Relative note
	bool m_bPanning = false;						// IT only: The sample sets the channel panning
	bool m_bValid = false;							// If everything was correct this will be true
};

// ----------------------------------------------------------------
// Class:		FModuleInstrument
// Description:	N/A
// ----------------------------------------------------------------
class FModuleInstrument
{
public:
	// Keyboard sample index that plays no sample
	static constexpr uint8 KEYBOARD_NO_SAMPLE = 0xFF;

	// Envelope flags
	enum
	{
		ENVELOPE_FLAG_ON		= F_BIT(0),
		ENVELOPE_FLAG_SUSTAIN	= F_BIT(1),
		ENVELOPE_FLAG_LOOP		= F_BIT(2),
		ENVELOPE_FLAG_CARRY		= F_BIT(3),			// IT only: A new note continues the envelope of the previous note
		ENVELOPE_FLAG_FILTER	= F_BIT(4),			// IT only: The pitch envelope controls the filter cutoff
	};

	// Envelope point
	struct LEnvelopePoint
	{
		uint16 x;									// Tick
		int16 y;									// Value as loaded
	};

	// Envelope parameters, sampled by the channel of each tracker
	struct LEnvelope
	{
		LEnvelopePoint m_aPoints[F_MOD_MAX_ENVELOPE_POINTS] = {};
		uint8 m_nPoints = 0;
		uint8 m_iSustainStart = 0;					// Sustain point in FT2 and sustain loop start in IT
		uint8 m_iSustainEnd = 0;					// Same as the sustain start in FT2
		uint8 m_iLoopStart = 0;
		uint8 m_iLoopEnd = 0;
		uint8 m_Flags = 0;
	};

	// Keyboard entry that maps a pattern note to the note and sample it plays
	struct LKeyboardEntry
	{
		uint8 m_Note = 0;							// Note to play or F_MOD_NOTE_KEY_OFF, F_MOD_NOTE_CUT and F_MOD_NOTE_FADE in IT
		uint8 m_iSample = 0;						// Sample index or KEYBOARD_NO_SAMPLE
	};

	FModuleInstrument();
	virtual ~FModuleInstrument() = default;

	// Prepare instrument after loaded
	void Prepare();
	// Allocate n number of samples at the end of the sample list
	void AllocateSamples(FArray<FUniquePtr<FModuleSample>>& rSongSamples, int n);
	// Remove all samples from the instrument
	void DestroySamples();
	// Point the instrument at every sample in the sample list
	void AssignSongSamples(const FArray<FUniquePtr<FModuleSample>>& rSongSamples);

	// Returns true if the specified index is a valid sample
	bool IsValidSample(int iSample) const;
	// Returns true if the specified index is a valid sample index
	bool IsValidSampleIndex(int iSample) const { return m_Samples.IsValidIndex(iSample); }
	// Returns true if this instrument have volume envelope enabled
	bool HasVolumeEnvelope() const { return m_VolumeEnvelope.m_Flags & ENVELOPE_FLAG_ON; }
	// Returns true if this instrument have panning envelope enabled
	bool HasPanningEnvelope() const { return m_PanningEnvelope.m_Flags & ENVELOPE_FLAG_ON; }

	// Returns the number of samples this instrument have
	int GetNumSamples() const { return m_Samples.GetNum(); }
	// Returns the sample index to use for the specified note number
	int GetSampleIndexForNote(int Note) const { F_ASSERT(Note >= 0 && Note < F_MOD_MAX_NOTES); return m_aKeyboard[Note].m_iSample; }
	// Returns the note to play for the specified note number
	int GetKeyboardNote(int Note) const { F_ASSERT(Note >= 0 && Note < F_MOD_MAX_NOTES); return m_aKeyboard[Note].m_Note; }
	// Returns a sample by index
	FModuleSample& GetSample(int i) { return *m_Samples[i]; }
	// Returns a sample by index
	const FModuleSample& GetSample(int i) const { return *m_Samples[i]; }

public:
	LEnvelope m_VolumeEnvelope;						// Volume envelope parameters
	LEnvelope m_PanningEnvelope;					// Panning envelope parameters

	LKeyboardEntry m_aKeyboard[F_MOD_MAX_NOTES];	// Note number to note and sample index mapping table
	FModuleAdlibInstrument m_Adlib;					// OPL2 parameters of an AdLib instrument
	uint16 m_FadeOut = 0;							// Fade-out volume, value depends on mod type
	bool m_bAdlib = false;							// AdLib instrument that plays m_Adlib instead of a sample
	bool m_bValid = false;							// If everything was correct this will be true

private:
	FArray<FModuleSample*> m_Samples;				// Sample list, owned by the song
};
