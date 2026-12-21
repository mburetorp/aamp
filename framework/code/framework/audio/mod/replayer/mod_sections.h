// ----------------------------------------------------------------
// File: mod_sections.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/base/container/array.h>
#include <framework/base/time/time.h>
#include "mod_orderrowmap.h"

class FModuleReplayer;
class FModuleLoopDetector;
class FModuleSong;
class FModuleState;

// ----------------------------------------------------------------
// Class:		FModuleSections
// Description:	Also known as "subsong"
// ----------------------------------------------------------------
class FModuleSections
{
	static constexpr uint32 UNPLAYED = 0xFFFFFFFF;	// Time of an unplayed row

	struct LSection
	{
		int m_iFirst = 0;							// Index of the first order of the section in m_Orders
		int m_nOrders = 0;							// Number of orders the section plays
		uint32 m_StartTime = 0;						// Start time in milliseconds
		FDuration m_Length;							// Section length
	};

	struct LRowTimes
	{
		uint32 m_First = UNPLAYED;					// Time the row first started
		uint32 m_NoLoop = UNPLAYED;					// Time the row first started without a running pattern loop
	};

public:
	// Clear
	void Clear();
	// Build sections or return false if song has more rows than the row limit
	bool Build(const FModuleSong*);

	// Returns section and time of the playing order entry or -1 before the first row of any section played
	int FindPlaying(const FModuleState& State, FDuration& rTime) const;
	// Mark rows played before the section starts
	void AddRowsPlayedBefore(int iSection, FModuleLoopDetector& rDetector) const;

	// Returns the number of sections
	int GetNum() const { return m_Sections.GetNum(); }
	// Returns the number of orders a section plays
	int GetNumOrders(int iSection) const { return m_Sections[iSection].m_nOrders; }
	// Returns the first order of a section
	int GetStartOrder(int iSection) const { return GetOrder(iSection, 0); }
	// Returns an order a section plays by the index in play order
	int GetOrder(int iSection, int iPlayOrder) const;
	// Returns the length of a section
	FDuration GetLength(int iSection) const { return m_Sections[iSection].m_Length; }
	// Returns true if the section exists
	bool IsValidIndex(int iSection) const { return m_Sections.IsValidIndex(iSection); }

private:
	// Record song sections and row times with looping disabled
	void Record(FModuleReplayer& rReplayer);
	// Returns the section that plays at a time
	int FindSection(uint32 Time) const;

private:
	FArray<int> m_Orders;							// Orders of the sections in play order, without repeats of the order before
	FModuleOrderRowMap<LRowTimes> m_RowTimes;		// Times of each row in milliseconds
	FArray<LSection> m_Sections;					// Section array
};

// ----------------------------------------------------------------
// Function:	GetOrder
// Description:	N/A
// ----------------------------------------------------------------
inline int FModuleSections::GetOrder(int iSection, int iPlayOrder) const
{
	const LSection& Section = m_Sections[iSection];
	F_ASSERT(iPlayOrder >= 0 && iPlayOrder < Section.m_nOrders);

	return m_Orders[Section.m_iFirst + iPlayOrder];
}
