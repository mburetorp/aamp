// ----------------------------------------------------------------
// File: sectionwidget.h
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#pragma once

#include <framework/ui/ui_event.h>
#include <framework/ui/layout/ui_flowlayout.h>

class FModuleSections;

// ----------------------------------------------------------------
// Class:		ASectionWidget
// Description:	One tab button per song section with the section number and length that wraps into new lines
// ----------------------------------------------------------------
class ASectionWidget : public FFlowLayoutHorizontal
{
	F_CLASS_DECLARE(ASectionWidget, FFlowLayoutHorizontal);

public:
	// Setup
	virtual bool Setup(const FPropertyMapStringKey&) override;
	// Returns the UI event handler
	virtual FWidgetEventHandler* GetEventHandler() override { return &m_EventHandler; }

	// Replaces buttons with one per section and hides the widget when there are none
	void SetSections(const FModuleSections& Sections);
	// Keep the clicked section highlighted until playback changes sections
	void SetPlayingSection(int iSection);
	// Returns the playing section or -1
	int GetPlayingSection() const { return m_iPlayingSection; }

private:
	// Highlights button of the section and no other
	void SetActiveSection(int iSection);
	// When clicking on a section
	bool Event_ClickSection(FUserInterface*, const FSharedPtr<FWidgetEvent>&);

private:
	FWidgetEventHandler m_EventHandler;
	int m_iPlayingSection = -1;
};
