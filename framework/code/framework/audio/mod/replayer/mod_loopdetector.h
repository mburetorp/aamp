// ----------------------------------------------------------------
// File: mod_loopdetector.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/base/container/bitarray.h>
#include <framework/base/container/hashset.h>
#include "mod_constants.h"
#include "mod_orderrowmap.h"

// ----------------------------------------------------------------
// Class:		FModuleLoopDetector
// Description:	Detects looping songs from playing rows
// ----------------------------------------------------------------
class FModuleLoopDetector
{
	static constexpr int MAX_LOOP_STATES = 65536;	// Most loop states of a section

public:
	FModuleLoopDetector(const FModuleSong* pSong, int RowLimit);
	~FModuleLoopDetector() = default;

	// Start the next section with fresh loop states and keep the played rows and orders
	void StartSection();
	// Record a row visit, returns false at section end
	bool Visit(int iOrder, int Row, bool bNewEntry, uint64 LoopState);
	// Mark a row as played, returns false if already marked
	bool AddRow(int iOrder, int Row);
	// Mark an order as played so it is skipped when choosing the next section
	void AddOrder(int iOrder) { m_Orders.SetBit(uint(iOrder), true); }

	// Returns true if individual rows are tracked
	bool IsTracking() const { return m_Rows.IsCreated(); }
	// Check whether a jump reaches a row already played with the same loop state
	bool HasPlayed(int iOrder, int Row, uint64 LoopState) const;
	// Returns the first unplayed order with a stored pattern or -1 if none remain
	int FindNextSectionStart() const;

private:
	const FModuleSong* m_pSong;
	FModuleOrderRowMap<bool> m_Rows;				// Rows played without a pattern loop
	FHashSet<uint64> m_LoopStates;					// Rows played while a pattern loop runs with their loop states
	FBitArrayStatic<F_MOD_MAX_ORDERS> m_Orders;		// Orders with a played row
	int m_HighestRow = -1;							// Highest row played in the order entry
};
