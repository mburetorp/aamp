// ----------------------------------------------------------------
// File: mod_sections.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include "mod_sections.h"
#include "mod_replayer.h"

// ----------------------------------------------------------------
// Function:	Clear
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSections::Clear()
{
	m_Orders.Clear();
	m_RowTimes.Clear();
	m_Sections.Clear();
}

// ----------------------------------------------------------------
// Function:	Build
// Description:	N/A
// ----------------------------------------------------------------
bool FModuleSections::Build(const FModuleSong* pSong)
{
	Clear();

	FModuleReplayer Replayer;
	Replayer.SetLoopMode(FModuleLoopMode::NEVER);
	Replayer.SetSectionTimeLimit(FDuration::FromSecondsI64(2 * 3600));

	if (Replayer.Load(pSong) && m_RowTimes.Create(pSong, F_MOD_DEFAULT_ROW_LIMIT))
	{
		Replayer.Restart();
		Record(Replayer);
		return true;
	}

	return false;
}

// ----------------------------------------------------------------
// Function:	FindPlaying
// Description:	Find the playing section
// ----------------------------------------------------------------
int FModuleSections::FindPlaying(const FModuleState& State, FDuration& rTime) const
{
	int iSection = -1;

	const int iStarted = State.GetSection();
	if (m_Sections.IsValidIndex(iStarted) && (State.IsLoopingDisabled() || State.GetSectionLength() <= m_Sections[iStarted].m_Length))
	{
		iSection = iStarted;
		rTime = State.GetSectionLength();
	}
	else if (!State.IsLoopingDisabled())
	{
		const uint32 Time = m_RowTimes.Get(State.GetEntryOrder(), State.GetEntryRow()).m_First;
		if (Time != UNPLAYED)
		{
			iSection = FindSection(Time);
			rTime = FDuration::FromMillisecondsI64(Time - m_Sections[iSection].m_StartTime) + State.GetOrderLength();
		}
	}

	return iSection;
}

// ----------------------------------------------------------------
// Function:	AddRowsPlayedBefore
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSections::AddRowsPlayedBefore(int iSection, FModuleLoopDetector& rDetector) const
{
	const uint32 StartTime = m_Sections[iSection].m_StartTime;

	m_RowTimes.ForEach([StartTime, &rDetector](int iOrder, int Row, const LRowTimes& Times)
	{
		if (Times.m_NoLoop < StartTime)
			rDetector.AddRow(iOrder, Row);
		else if (Times.m_First < StartTime)
			rDetector.AddOrder(iOrder);
	});
}

// ----------------------------------------------------------------
// Function:	Record
// Description:	N/A
// ----------------------------------------------------------------
void FModuleSections::Record(FModuleReplayer& rReplayer)
{
	FModuleFrame Frame;
	FDuration Time;

	while (Time.ToMillisecondsI64() < int64(UNPLAYED) && rReplayer.RenderFrame(Frame))
	{
		const FModuleState& State = Frame.m_State;
		const uint32 TimeMs = uint32(Time.ToMillisecondsI64());

		if (State.GetSection() >= m_Sections.GetNum())
		{
			LSection Section;
			Section.m_iFirst = m_Orders.GetNum();
			Section.m_StartTime = TimeMs;
			m_Sections.PushBack(Section);
		}

		LSection& rSection = m_Sections.GetLast();

		// Processed row belongs to the order entry, as a jump on the row can change the order
		if (State.GetProcessedRow() >= 0)
		{
			if (rSection.m_nOrders == 0 || m_Orders.GetLast() != State.GetEntryOrder())
			{
				m_Orders.PushBack(State.GetEntryOrder());
				rSection.m_nOrders++;
			}

			LRowTimes* pRowTimes = m_RowTimes.FindOrAdd(State.GetEntryOrder(), State.GetProcessedRow());
			if (pRowTimes != nullptr)
			{
				pRowTimes->m_First = FMin(pRowTimes->m_First, TimeMs);
				if (!State.IsProcessedRowLooping())
					pRowTimes->m_NoLoop = FMin(pRowTimes->m_NoLoop, TimeMs);
			}
		}

		rSection.m_Length = State.GetSectionLength();
		Time += State.GetTickLength();
	}
}

// ----------------------------------------------------------------
// Function:	FindSection
// Description:	N/A
// ----------------------------------------------------------------
int FModuleSections::FindSection(uint32 Time) const
{
	return m_Sections.LowerBound([Time](const LSection& Section) { return Section.m_StartTime <= Time; }).GetValueOr(m_Sections.GetNum()) - 1;
}
