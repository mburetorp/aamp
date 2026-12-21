// ----------------------------------------------------------------
// File: mod_pattern.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/base/container/array.h>
#include <framework/base/container/arrayview.h>

// ----------------------------------------------------------------
// Struct:		FModuleNote
// Description:	N/A
// ----------------------------------------------------------------
struct FModuleNote
{
	// IT only: Mask of the fields present in the cell, with the fields that reuse the last value included
	enum
	{
		MASK_PRESENT		= F_BIT(0),
		MASK_NOTE			= F_BIT(1),
		MASK_INSTRUMENT		= F_BIT(2),
		MASK_VOLUME_COLUMN	= F_BIT(3),
		MASK_EFFECT			= F_BIT(4),
	};

	// Returns true if this note is empty and does nothing
	bool IsEmpty() const;
	// Returns true if a field is present in the cell
	bool HasMask(const uint8 Mask) const { return (m_Mask & Mask) != 0; }
	// Returns the left-most effect param
	uint8 GetEffectParamX() const { return m_EffectParam >> 4; }
	// Returns the right-most effect param
	uint8 GetEffectParamY() const { return m_EffectParam & 0xF; }

	uint16 m_Index = 0;			// Note index in the pattern
	int16 m_iInstrument = -1;	// Instrument number
	uint8 m_Effect = 0;			// Effect
	uint8 m_EffectParam = 0;	// Effect param
	uint8 m_VolumeColumn = 0;	// Volume column
	sint8 m_NoteNumber = -1;	// Note number
	uint8 m_Mask = 0;			// IT only: Fields present in the cell
};

// ----------------------------------------------------------------
// Class:		FModulePattern
// Description:	Sparse pattern with multiple notes per cell
// ----------------------------------------------------------------
class FModulePattern
{
public:
	// Construct pattern from a number of notes
	void Construct(const FArray<FModuleNote>& Notes, int nRows);
	// Construct a pattern with no notes
	void ConstructEmpty(int nRows);
	// Returns the number of rows
	int GetNumRows() const { return m_nRows; }
	// Returns the last note by index or the empty note
	const FModuleNote& GetNote(int Index) const;
	// Returns all notes by index in read order
	FArrayView<const FModuleNote> GetNotes(int Index) const;
	// Returns all non-empty notes
	const FArray<FModuleNote>& GetNotes() const { return m_Notes; }

private:
	FArray<FModuleNote> m_Notes;
	uint16 m_nRows = 0;
};
