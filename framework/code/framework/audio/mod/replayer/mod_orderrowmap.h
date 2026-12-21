// ----------------------------------------------------------------
// File: mod_orderrowmap.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/base/container/array.h>
#include <framework/base/container/hashmap.h>
#include "mod.h"

// ----------------------------------------------------------------
// Class:		FModuleOrderRowMap
// Description:	Lookup by order and row
// ----------------------------------------------------------------
template <typename T>
class FModuleOrderRowMap
{
public:
	// Clear and free memory
	void Clear();
	// Allocate row values if the order list fits within RowLimit, otherwise returns false
	bool Create(const FModuleSong* pSong, int RowLimit);
	// Returns false before Create or if it failed
	bool IsCreated() const { return m_FirstRows.IsNonEmpty(); }

	// Returns row value or T() if missing
	T Get(int iOrder, int Row) const;
	// Find or create a row, returns nullptr for an invalid order
	T* FindOrAdd(int iOrder, int Row);
	// Call Function(iOrder, Row, Value) for each row
	template <typename TFunction> void ForEach(TFunction Function) const;

private:
	// Returns the value index or -1 for a row outside the pattern
	int GetIndex(int iOrder, int Row) const;
	// Returns true if the array contains the order
	bool IsInOrderList(int iOrder) const { return iOrder >= 0 && iOrder + 1 < m_FirstRows.GetNum(); }
	// Returns the lookup key for a row outside the pattern
	static uint64 GetKey(int iOrder, int Row) { return uint64(uint32(iOrder)) << 32 | uint32(Row); }

private:
	FArray<int> m_FirstRows;					// First row of each order in m_Values, then the row count
	FArray<T> m_Values;							// Value of each row of all orders
	FHashMap<uint64, T> m_ValuesPastPattern;	// Extra rows played past the pattern end
};

// ----------------------------------------------------------------
// Function:	Clear
// Description:	N/A
// ----------------------------------------------------------------
template <typename T>
void FModuleOrderRowMap<T>::Clear()
{
	m_FirstRows.ClearAndDeallocate();
	m_Values.ClearAndDeallocate();
	m_ValuesPastPattern.ClearAndDeallocate();
}

// ----------------------------------------------------------------
// Function:	Create
// Description:	N/A
// ----------------------------------------------------------------
template <typename T>
bool FModuleOrderRowMap<T>::Create(const FModuleSong* pSong, int RowLimit)
{
	const int nOrders = pSong->GetNumOrders();
	m_FirstRows.SetNum(nOrders + 1);

	int nRows = 0;
	for (int iOrder = 0; iOrder < nOrders; iOrder++)
	{
		m_FirstRows[iOrder] = nRows;

		const int iPattern = pSong->GetOrder(iOrder);
		if (pSong->IsValidPattern(iPattern))
			nRows += pSong->GetPattern(iPattern).GetNumRows();
	}

	m_FirstRows[nOrders] = nRows;

	if (nRows <= RowLimit)
	{
		m_Values.Clear();
		m_Values.SetNum(nRows);
		m_ValuesPastPattern.Clear();
	}
	else
	{
		Clear();
	}

	return IsCreated();
}

// ----------------------------------------------------------------
// Function:	Get
// Description:	N/A
// ----------------------------------------------------------------
template <typename T>
T FModuleOrderRowMap<T>::Get(int iOrder, int Row) const
{
	T Value = T();

	if (IsInOrderList(iOrder))
	{
		const int iIndex = GetIndex(iOrder, Row);
		if (iIndex >= 0)
		{
			Value = m_Values[iIndex];
		}
		else
		{
			const auto It = m_ValuesPastPattern.Find(GetKey(iOrder, Row));
			if (It.IsValid())
				Value = *It;
		}
	}

	return Value;
}

// ----------------------------------------------------------------
// Function:	FindOrAdd
// Description:	N/A
// ----------------------------------------------------------------
template <typename T>
T* FModuleOrderRowMap<T>::FindOrAdd(int iOrder, int Row)
{
	T* pValue = nullptr;

	if (IsInOrderList(iOrder))
	{
		const int iIndex = GetIndex(iOrder, Row);
		pValue = iIndex >= 0 ? &m_Values[iIndex] : &m_ValuesPastPattern[GetKey(iOrder, Row)];
	}

	return pValue;
}

// ----------------------------------------------------------------
// Function:	ForEach
// Description:	N/A
// ----------------------------------------------------------------
template <typename T>
template <typename TFunction>
void FModuleOrderRowMap<T>::ForEach(TFunction Function) const
{
	for (int iOrder = 0; IsInOrderList(iOrder); iOrder++)
	{
		for (int iIndex = m_FirstRows[iOrder]; iIndex < m_FirstRows[iOrder + 1]; iIndex++)
			Function(iOrder, iIndex - m_FirstRows[iOrder], m_Values[iIndex]);
	}

	for (auto It = m_ValuesPastPattern.begin(); It.IsValid(); ++It)
		Function(int(It.GetKey() >> 32), int(uint32(It.GetKey())), *It);
}

// ----------------------------------------------------------------
// Function:	GetIndex
// Description:	N/A
// ----------------------------------------------------------------
template <typename T>
int FModuleOrderRowMap<T>::GetIndex(int iOrder, int Row) const
{
	F_ASSERT(IsInOrderList(iOrder));
	const int iIndex = m_FirstRows[iOrder] + Row;

	return Row >= 0 && iIndex < m_FirstRows[iOrder + 1] ? iIndex : -1;
}
