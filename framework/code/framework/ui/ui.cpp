// ----------------------------------------------------------------
// File: ui.cpp
//
// Copyright (C) Marcus Buretorp
// ----------------------------------------------------------------

#include <framework/base/time/timer.h>
#include <framework/base/time/stepinfo.h>
#include <framework/base/debug/profile.h>
#include <framework/base/system/system.h>
#include <framework/base/cpu/numericlimits.h>
#include <framework/base/container/propertyutil.h>
#include <framework/input/inputdrv.h>
#include <framework/app/application.h>
#include <framework/app/window.h>
#include "widget/ui_selectablewidget.h" // TODO: Promote FSelectableWidget to outside widgets/?
#include "ui_compoundwidget.h"
#include "ui_stylesheet.h"
#include "ui.h"

//#define F_UI_FORCE_REPAINT

constexpr int UI_REPAINT_FRAMES			= 1;
constexpr int UI_THREAD_POOL_SIZE		= 2;
constexpr int UI_DRAG_MIN_DISTANCE		= 10;

// ----------------------------------------------------------------
// Class:		FFireAsyncEventJob
// Description:	N/A
// ----------------------------------------------------------------
class FFireAsyncEventJob : public FJob
{
public:
	// Construct job
	FFireAsyncEventJob(FUserInterface* pUI, const FSharedPtr<FWidgetEvent>& Event, FWidgetEvent::LDelegate Delegate) : m_pUI(pUI), m_Event(Event), m_Delegate(Delegate) { }
	// Run job
	virtual void operator () ()	{ m_Delegate(m_pUI, m_Event); }

private:
	FUserInterface* m_pUI;
	FSharedPtr<FWidgetEvent> m_Event;
	FWidgetEvent::LDelegate m_Delegate;
};

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// ----------------------------------------------------------------
// Function:	GetIntegerDisplayScale
// Description:	N/A
// ----------------------------------------------------------------
static int GetIntegerDisplayScale(float32 Scale)
{
	return Scale > 0.0f ? FMax(1, FMath::RoundToInt32(Scale)) : 1;
}

// ----------------------------------------------------------------
// Function:	FUserInterface
// Description:	N/A
// ----------------------------------------------------------------
FUserInterface::FUserInterface() : m_ThreadPool("UI Event", UI_THREAD_POOL_SIZE)
{
	m_ThreadId = FPlatform::GetCallingThreadId();
	m_DisplayScale = 1;
	m_DirtyRectFrameCounter = 0;
	m_RequestedCursor = FSystemCursor::DEFAULT;
}

// ----------------------------------------------------------------
// Function:	~FUserInterface
// Description:	N/A
// ----------------------------------------------------------------
FUserInterface::~FUserInterface()
{
	Clear();
}

// ----------------------------------------------------------------
// Function:	Initialize
// Description:	N/A
// ----------------------------------------------------------------
bool FUserInterface::Initialize(FWindow* pWindow, FTextProcessor* pTextProcessor, LStyleSheetLoader StyleSheetLoader)
{
	m_pStyleSheet = nullptr;
	m_pTextProcessor = pTextProcessor;
	m_StyleSheetLoader = StyleSheetLoader;
	m_DisplayScale = GetDisplayScale(pWindow);

	return ReloadStyleSheet();
}

// ----------------------------------------------------------------
// Function:	Clear
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::Clear()
{
	NotifyRemovedRecursively(m_RootWidget);

	m_ThreadPool.WaitAllJobs();
	m_QueuedWidgetEvents.Clear();
	m_LockedFocusWidget.Reset();
	m_RootWidget.Reset();
}

// ----------------------------------------------------------------
// Function:	UpdateAndPaint
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::UpdateAndPaint(FApplication* pApp, FWindow* pWindow, FCanvas* pCanvas, const FCanvasRect& Viewport, const FInputState& InputState, const FStepInfo& StepInfo)
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	if (pWindow != nullptr)
		UpdateDisplayScale(GetDisplayScale(pWindow), m_bDisplayScaleOverride);

	Update(pApp, Viewport, InputState, StepInfo);
	Paint(pCanvas);
}

// ----------------------------------------------------------------
// Function:	RequestCursor
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::RequestCursor(FSystemCursor Cursor)
{
	m_RequestedCursor = Cursor;
}

// ----------------------------------------------------------------
// Function:	ReloadStyleSheet
// Description:	N/A
// ----------------------------------------------------------------
bool FUserInterface::ReloadStyleSheet()
{
	if (!m_StyleSheetLoader.IsValid())
		return false;

	FStyleSheet* pStyleSheet = m_StyleSheetLoader(m_DisplayScale);
	if (pStyleSheet == nullptr)
		return false;

	m_pStyleSheet = pStyleSheet;

	RearrangeRecursively(m_RootWidget);
	RepaintAll();

	return true;
}

// ----------------------------------------------------------------
// Function:	SetDisplayScaleOverride
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::SetDisplayScaleOverride(float32 Scale)
{
	const bool bOverride = Scale > 0.0f;
	UpdateDisplayScale(bOverride ? GetIntegerDisplayScale(Scale) : m_DisplayScale, bOverride);
}

// ----------------------------------------------------------------
// Function:	HandleInputEvent
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::HandleInputEvent(const FInputState& InputState, const FInputEvent& InputEvent)
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	if (InputEvent.IsScanCodeEvent())
	{
		const FInputEventScanCode& ScanCodeEvent = InputEvent.GetScanCodeEvent();

		// Mouse event
		if (ScanCodeEvent.IsMouseScanCode())
		{
			FInputScanCode ScanCode = ScanCodeEvent.GetScanCode();

			// Mouse wheel
			if (ScanCodeEvent.IsPress())
			{
				if (ScanCode == F_INPUT_MOUSE_WHEEL_POS)
					HandleMouseWheel(InputState, (int)ScanCodeEvent.GetValue());
				else if (ScanCode == F_INPUT_MOUSE_WHEEL_NEG)
					HandleMouseWheel(InputState, -(int)ScanCodeEvent.GetValue());
			}

			// Mouse button
			if (ScanCode >= F_INPUT_MOUSE_0 && ScanCode <= F_INPUT_MOUSE_7)
			{
				if (ScanCodeEvent.IsPress())
				{
					const FSharedPtr<FWidget> HoveredWidget = m_HoveredWidget.Lock();
					if (ScanCodeEvent.IsDoubleClick() && HoveredWidget != nullptr && HoveredWidget == m_DoubleClickWidget.Lock())
						HandleMouseDbClick(InputState, ScanCode);
					else
						HandleMouseClick(InputState, ScanCode);
				}
				else if (ScanCodeEvent.IsRelease())
					HandleMouseRelease(InputState, ScanCode);
			}
		}

		// Keyboard event
		if (ScanCodeEvent.IsKeyboardScanCode())
			HandleKeyboardScanCode(InputState, InputEvent, ScanCodeEvent);
	}
	else if (InputEvent.IsTextEvent())
		HandleKeyboardType(InputState, InputEvent, InputEvent.GetTextEvent().GetText());
}

// ----------------------------------------------------------------
// Function:	HandleSystemDropFile
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::HandleSystemDropFile(const FPath& File)
{
	for (FSharedPtr<FWidget> Widget = m_HoveredWidget.Lock(); Widget; Widget = Widget->GetParent())
	{
		if (!Widget->GetFlags().IsSet(FWidget::FLAG_DISABLED) && Widget->OnSystemDropFile(File))
			break;
	}
}

// ----------------------------------------------------------------
// Function:	HandleSystemDropText
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::HandleSystemDropText(const FString& Text)
{
	for (FSharedPtr<FWidget> Widget = m_HoveredWidget.Lock(); Widget; Widget = Widget->GetParent())
	{
		if (!Widget->GetFlags().IsSet(FWidget::FLAG_DISABLED) && Widget->OnSystemDropText(Text))
			break;
	}
}

// ----------------------------------------------------------------
// Function:	RepaintRect
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::RepaintRect(const FCanvasRect& Rect)
{
	if (Rect.IsValid())
	{
		F_CRITICAL_SECTION_SCOPE(m_DirtyRectsMutex);

		for (LDirtyRect& rDirtyRect : m_DirtyRects)
		{
			if (rDirtyRect.m_Rect == Rect)
			{
				rDirtyRect.m_FrameCounter = UI_REPAINT_FRAMES;
				return;
			}
		}

		LDirtyRect DirtyRect;
		DirtyRect.m_Rect = Rect;
		DirtyRect.m_FrameCounter = UI_REPAINT_FRAMES;
		m_DirtyRects.PushBack(DirtyRect);
	}
}

// ----------------------------------------------------------------
// Function:	RepaintAll
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::RepaintAll()
{
	RepaintRect(FCanvasRect(FNumericLimits<int32>::GetMin(), FNumericLimits<int32>::GetMin(), FNumericLimits<int32>::GetMax(), FNumericLimits<int32>::GetMax()));
}

// ----------------------------------------------------------------
// Function:	InvokeEvent
// Description:	N/A
// ----------------------------------------------------------------
bool FUserInterface::InvokeEvent(const FSharedPtr<FWidget>& Target, const FSharedPtr<FWidgetEvent>& Event)
{
	F_ASSERT_MSG(Event->GetName().IsSet(), "No event name set");
	F_ASSERT_MSG(Event->GetSource() != nullptr, "No event source set");

	const FStringHash& EventName = Event->GetName();

	// Acquire mutex
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	// Find the first event handler by searching upwards
	FSharedPtr<FWidget> Widget = Target;
	while (Widget)
	{
		FWidgetEventHandler* pEventHandler = Widget->GetEventHandler();
		if (pEventHandler && HandleWidgetEvent(pEventHandler->FindDelegate(EventName), Event))
			return true;

		Widget = Widget->GetParent();
	}

#ifdef F_ENABLE_STRINGHASH_DEBUG
	FLog::Print("[UI] Unhandled event '%s'\n", EventName.GetDebugString());
#endif

	return false;
}

// ----------------------------------------------------------------
// Function:	LoadLayout
// Description:	N/A
// ----------------------------------------------------------------
bool FUserInterface::LoadLayout(const FString& Filename)
{
	FPropertyMapStringKey Properties;

	if (FPropertyUtil::ParseText(Filename, Properties))
	{
		const FPath Path = FPath::ConstructFilename(Filename);
		const FString Key = Path.GetFilenameWithoutExtension();

		F_ASSERT(!m_Layouts.IsKeyUsed(Key));

		m_Layouts[Key] = Properties;

		return true;
	}

	return false;
}

// ----------------------------------------------------------------
// Function:	InstanceLayout
// Description:	N/A
// ----------------------------------------------------------------
FSharedPtr<FWidget> FUserInterface::InstanceLayout(const FStringHash& Name)
{
	auto It = m_Layouts.Find(Name);
	if (It.IsValid())
		return InstanceLayout(*It);

	return nullptr;
}

// ----------------------------------------------------------------
// Function:	InstanceLayout
// Description:	N/A
// ----------------------------------------------------------------
FSharedPtr<FWidget> FUserInterface::InstanceLayout(const FPropertyMapStringKey& Layout)
{
	FString ClassName;
	FSharedPtr<FWidget> Widget;

	if (Layout.GetPropertyValue("Class", ClassName))
	{
		// Create class
		Widget = FWidget::New(ClassName, this);

		F_ASSERT_MSG(Widget != nullptr, "Failed to create widget class");

		// Setup widget with layout + user settings if available
		if (!m_UserSettings.IsEmpty())
		{
			if (FString WidgetName; Layout.GetPropertyValue("Name", WidgetName) && !WidgetName.IsEmpty())
			{
				const auto* pUserProperties = m_UserSettings.GetValue(FStringFormat("%x", FStringHash(WidgetName).GetHash()));
				if (pUserProperties && pUserProperties->IsMap())
				{
					FPropertyMapStringKey MergedLayout = pUserProperties->GetMap();
					MergedLayout.Join(Layout);

					if (!Widget->Setup(MergedLayout))
						Widget.Reset();

					return Widget;
				}
			}
		}

		// Setup widget with default layout
		if (!Widget->Setup(Layout))
			Widget.Reset();
	}

	return Widget;
}

// ----------------------------------------------------------------
// Function:	InstanceLayoutFile
// Description:	N/A
// ----------------------------------------------------------------
FSharedPtr<FWidget> FUserInterface::InstanceLayoutFile(const FString& Filename)
{
	FPropertyMapStringKey Properties;

	if (FPropertyUtil::ParseText(Filename, Properties))
		return InstanceLayout(Properties);

	return nullptr;
}

// ----------------------------------------------------------------
// Function:	LockFocus
// Description:	N/A
// ----------------------------------------------------------------
bool FUserInterface::LockFocus(const FSharedPtr<FWidget>& Widget)
{
	if (m_LockedFocusWidget == nullptr)
	{
		m_LockedFocusWidget = Widget;
		return true;
	}

	return false;
}

// ----------------------------------------------------------------
// Function:	UnlockFocus
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::UnlockFocus(const FSharedPtr<FWidget>& Widget)
{
	if (F_VERIFY(Widget == m_LockedFocusWidget))
		m_LockedFocusWidget.Reset();
}

// ----------------------------------------------------------------
// Function:	SetRootWidget
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::SetRootWidget(const FSharedPtr<FCompoundWidget>& Widget)
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	m_RootWidget = Widget;
}

// ----------------------------------------------------------------
// Function:	SetFocusedWidget
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::SetFocusedWidget(const FSharedPtr<FWidget>& Widget)
{
	// If called from some other thread then queue for next Update
	if (FPlatform::GetCallingThreadId() != m_ThreadId)
	{
		F_CRITICAL_SECTION_SCOPE(m_QueuedWidgetEventsMutex);
		m_PendingFocusedWidget = Widget;
		return;
	}

	F_CRITICAL_SECTION_SCOPE(m_Mutex);

	FSharedPtr<FWidget> PreviousFocusedWidget = m_FocusedWidget.Lock();
	if (PreviousFocusedWidget != Widget)
	{
		m_PreviousFocusedWidget = PreviousFocusedWidget;
		m_FocusedWidget = Widget;

		// Call OnFocusLost
		if (PreviousFocusedWidget)
		{
			PreviousFocusedWidget->OnFocusLost(Widget);
			PreviousFocusedWidget->Repaint();

			// Call OnChildFocusLost
			FSharedPtr<FWidget> Parent = PreviousFocusedWidget->GetParent();
			while (Parent && !Parent->GetArranged().FindChild(Widget))
			{
				Parent->OnChildFocusLost(Widget);
				Parent = Parent->GetParent();
			}
		}

		// Call OnFocus
		if (Widget)
		{
			Widget->OnFocus();
			Widget->Repaint();

			// Call OnChildFocus
			FSharedPtr<FWidget> Parent = Widget->GetParent();
			while (Parent)
			{
				Parent->OnChildFocus(Widget);
				Parent = Parent->GetParent();
			}
		}
	}
}

// ----------------------------------------------------------------
// Function:	CollectUserSettings
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::CollectUserSettings(FPropertyMapStringKey& rOut) const
{
	if (m_RootWidget)
		CollectUserSettingsRecursively(m_RootWidget, rOut);
}

// ----------------------------------------------------------------
// Function:	GetFocusedWidget
// Description:	N/A
// ----------------------------------------------------------------
FSharedPtr<FWidget> FUserInterface::GetFocusedWidget() const
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);
	return m_FocusedWidget.Lock();
}

// ----------------------------------------------------------------
// Function:	GetPreviousFocusedWidget
// Description:	N/A
// ----------------------------------------------------------------
FSharedPtr<FWidget> FUserInterface::GetPreviousFocusedWidget() const
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);
	return m_PreviousFocusedWidget.Lock();
}

// ----------------------------------------------------------------
// Function:	GetHoveredWidget
// Description:	N/A
// ----------------------------------------------------------------
FSharedPtr<FWidget> FUserInterface::GetHoveredWidget() const
{
	F_CRITICAL_SECTION_SCOPE(m_Mutex);
	return m_HoveredWidget.Lock();
}

// ----------------------------------------------------------------
// Function:	RearrangeRecursively
// Description:	Includes hidden children
// ----------------------------------------------------------------
void FUserInterface::RearrangeRecursively(const FSharedPtr<FWidget>& Widget)
{
	if (Widget != nullptr)
	{
		Widget->Rearrange(false);

		if (Widget->IsClass<FCompoundWidget>())
		{
			FArrayInplace<FSharedPtr<FWidget>, 32, true> Children;
			FSafeCast<FCompoundWidget>(Widget)->GetChildren(Children);

			for (const FSharedPtr<FWidget>& Child : Children)
				RearrangeRecursively(Child);
		}
	}
}

// ----------------------------------------------------------------
// Function:	Update
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::Update(FApplication* pApp, const FCanvasRect& Viewport, const FInputState& InputState, const FStepInfo& StepInfo)
{
	F_PROFILER_SCOPE();

	F_ASSERT(m_pStyleSheet != nullptr);
	F_ASSERT(m_pTextProcessor != nullptr);

	m_Viewport = Viewport;

	// Update mouse position
	const ivec2 MousePosition = InputState.GetMousePosition();
	const bool bMouseMoved = MousePosition != m_MousePosition;
	m_MousePosition = MousePosition;

	// Set focused widget from pending
	{
		FSharedPtr<FWidget> PendingFocusedWidget;
		{
			F_CRITICAL_SECTION_SCOPE(m_QueuedWidgetEventsMutex);
			PendingFocusedWidget = m_PendingFocusedWidget.Lock();
			m_PendingFocusedWidget.Reset();
		}

		if (PendingFocusedWidget)
			SetFocusedWidget(PendingFocusedWidget);
	}

	// Fire queued events
	m_QueuedWidgetEventsMutex.Lock();
	if (m_QueuedWidgetEvents.GetNum() > 0)
	{
		for (int i = 0; i < m_QueuedWidgetEvents.GetNum(); i++)
			FireWidgetEvent(m_QueuedWidgetEvents[i].m_Delegate, m_QueuedWidgetEvents[i].m_Event);

		m_QueuedWidgetEvents.Clear();
	}
	m_QueuedWidgetEventsMutex.Unlock();

	if (m_RootWidget)
	{
		// Arrange widgets recursively
		ArrangeRecursively(m_pStyleSheet, m_pTextProcessor, Viewport);

		// Update arranged widgets
		UpdateRecursively(m_pStyleSheet, m_RootWidget, StepInfo);

		// Find the widget hovered by the mouse cursor
		FSharedPtr<FWidget> NewHoveredWidget = FindHoveredWidget();
		FSharedPtr<FWidget> OldHoveredWidget = m_HoveredWidget.Lock();
		FSharedPtr<FWidget> FocusedWidget = m_FocusedWidget.Lock();

		if (m_LockedFocusWidget)
		{
			FocusedWidget = m_LockedFocusWidget;
			NewHoveredWidget = m_LockedFocusWidget;
		}

		if (NewHoveredWidget != OldHoveredWidget)
		{
			m_HoveredWidget = NewHoveredWidget;

			HandleMouseEnterAndLeave(InputState, OldHoveredWidget, NewHoveredWidget);
		}

		if (bMouseMoved)
		{
			m_RequestedCursor = FSystemCursor::DEFAULT;

			// OnDrag and OnDrop
			HandleDrag(InputState, m_pStyleSheet);
			// OnMouseMove
			HandleMouseMove(InputState);

			if (pApp)
				pApp->SetCursor(m_RequestedCursor);
		}
	}
}

// ----------------------------------------------------------------
// Function:	Paint
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::Paint(FCanvas* pCanvas)
{
	if (!m_RootWidget)
		return;

	F_ASSERT(m_pStyleSheet != nullptr);
	F_ASSERT(m_pTextProcessor != nullptr);

	F_PROFILER_SCOPE();

#if defined F_UI_FORCE_REPAINT
	RepaintAll();
#endif

	FCanvasRect CombinedDirtyRect;
	{
		F_CRITICAL_SECTION_SCOPE(m_DirtyRectsMutex);

		// Update dirty rects
		for (int i = m_DirtyRects.GetNum(); i--;)
		{
			LDirtyRect& rDirtyRect = m_DirtyRects[i];
			if (rDirtyRect.m_FrameCounter > 0)
			{
				rDirtyRect.m_FrameCounter--;
				CombinedDirtyRect.Union(rDirtyRect.m_Rect);
			}
			else
			{
				m_DirtyRects.RemoveAtSwap(i);
			}
		}
	}

	if (!CombinedDirtyRect.IsValid())
		return;

	// Push viewports
	pCanvas->PushViewport(m_Viewport);
	pCanvas->PushViewport(CombinedDirtyRect);

	// Paint arranged widgets
	PaintRecursively(m_pStyleSheet, m_RootWidget, pCanvas, CombinedDirtyRect);

	// Paint drop highlights
	FSharedPtr<FWidget> HoveredWidget = m_HoveredWidget.Lock();
	if (m_Drag.m_Widgets.IsNonEmpty() && HoveredWidget)
	{
		const ivec2 DropPosition = HoveredWidget->GetArranged().GetLocalPosition(m_MousePosition);
		bool bCanDrop = true;

		for (int i = 0; i < m_Drag.m_Widgets.GetNum(); i++)
			bCanDrop &= !HoveredWidget->GetFlags().IsSet(FWidget::FLAG_DISABLED) && HoveredWidget->OnDrop(m_Drag.m_Widgets[i], DropPosition, true);

		const FColor32& Color = m_pStyleSheet->GetColor(bCanDrop ? F_UI_COLOR_DROPTARGET_VALID : F_UI_COLOR_DROPTARGET_INVALID);
		pCanvas->PaintRect(HoveredWidget->GetArranged().GetRect(), Color);
		HoveredWidget->Repaint();
	}

	//// Debug
	//if (m_HoveredWidgetArranged)
	//{
	//	pCanvas->PaintInnerMargin(m_HoveredWidgetArranged->GetRect(), FCanvasMargin(1), FColor32(255, 0, 255, 255));
	//}

	pCanvas->PopViewport();
	pCanvas->PopViewport();
}

// ----------------------------------------------------------------
// Function:	UpdateRecursively
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::UpdateRecursively(FStyleSheet* pStyleSheet, FWidget* pWidget, const FStepInfo& StepInfo)
{
	if (pWidget->GetFlags().IsSet(FWidget::FLAG_UPDATE_IN_FOCUS))
	{
		if (pWidget == m_FocusedWidget.Lock())
			pWidget->Update(StepInfo);
	}
	else if (pWidget->GetFlags().IsSet(FWidget::FLAG_UPDATE))
		pWidget->Update(StepInfo);

	const int nChildren = pWidget->GetArranged().GetNumChildren();
	for (int i = 0; i < nChildren; i++)
		UpdateRecursively(pStyleSheet, pWidget->GetArranged().GetChild(i), StepInfo);
}

// ----------------------------------------------------------------
// Function:	ArrangeRecursively
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::ArrangeRecursively(FStyleSheet* pStyleSheet, FTextProcessor* pTextProcessor, const FCanvasRect& Viewport)
{
	FArrangedWidget& rArrangedRoot = m_RootWidget->m_Arranged;
	rArrangedRoot.ArrangeRoot(pStyleSheet, pTextProcessor, m_RootWidget, Viewport);

	for (int i = 0; i < m_Drag.m_Widgets.GetNum(); i++)
	{
		const ivec2 DesiredSize = m_Drag.m_Widgets[i]->GetDesiredSize(pStyleSheet, pTextProcessor, Viewport.GetDimensions());
		const FCanvasRect Rect = FCanvasRect::SizeConstruct(m_MousePosition - m_Drag.m_WidgetOffsets[i], DesiredSize);

		rArrangedRoot.ArrangeChild(pStyleSheet, pTextProcessor, m_Drag.m_Widgets[i], Rect);
		m_Drag.m_Widgets[i]->Rearrange();
	}
}

// ----------------------------------------------------------------
// Function:	PaintRecursively
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::PaintRecursively(FStyleSheet* pStyleSheet, FWidget* pWidget, FCanvas* pCanvas, const FCanvasRect& DirtyRect)
{
	const FArrangedWidget& ArrangedWidget = pWidget->GetArranged();
	const FCanvasRect& WidgetRect = ArrangedWidget.GetRect();

	if (DirtyRect.Overlaps(WidgetRect))
	{
		const FStyle& WidgetStyle = pWidget->GetStyle(pStyleSheet);
		const bool bNoClip = pWidget->GetFlags().IsSet(FWidget::FLAG_NO_CLIP);
		const bool bNoNewLayer = pWidget->GetFlags().IsSet(FWidget::FLAG_NO_NEW_LAYER);

		int PaintFlags = 0;
		if (m_FocusedWidget.Lock() == pWidget)
			PaintFlags |= FWidget::PAINTFLAG_FOCUSED;
		if (m_HoveredWidget.Lock() == pWidget)
			PaintFlags |= FWidget::PAINTFLAG_HOVERED;

		if (WidgetStyle.m_ShadowBrushName.IsValidKey())
			pStyleSheet->PaintBrush(pCanvas, WidgetStyle.m_ShadowBrushName, WidgetRect);

		if (!bNoClip)
			pCanvas->PushViewport(WidgetRect);
		if (!bNoNewLayer)
			pCanvas->NewLayer();

		pWidget->Paint(pStyleSheet, pCanvas, WidgetRect, PaintFlags);

		// Paint children
		const int nChildren = ArrangedWidget.GetNumChildren();
		for (int i = 0; i < nChildren; i++)
			PaintRecursively(pStyleSheet, ArrangedWidget.GetChild(i), pCanvas, DirtyRect);

		pWidget->OnPostPaintChildren(pStyleSheet, pCanvas, WidgetRect, PaintFlags);

		if (!bNoClip)
			pCanvas->PopViewport();
	}
}

// ----------------------------------------------------------------
// Function:	NotifyRemovedRecursively
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::NotifyRemovedRecursively(const FSharedPtr<FWidget>& Widget)
{
	if (Widget)
	{
		if (Widget->IsClass<FCompoundWidget>())
		{
			FArrayInplace<FSharedPtr<FWidget>, 32, true> Children;
			FSafeCast<FCompoundWidget>(Widget)->GetChildren(Children);

			for (int i = 0; i < Children.GetNum(); i++)
				NotifyRemovedRecursively(Children[i]);
		}

		Widget->OnRemoved();
	}
}

// ----------------------------------------------------------------
// Function:	CollectUserSettingsRecursively
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::CollectUserSettingsRecursively(const FSharedPtr<FWidget>& Widget, FPropertyMapStringKey& rOut) const
{
	if (Widget)
	{
		if (Widget->GetFlags().IsSet(FWidget::FLAG_SAVE_USER_SETTINGS) && Widget->GetName().IsSet())
		{
			Widget->SaveUserSettings(rOut.GetMap(FStringFormat("%x", Widget->GetName().GetHash())));
		}

		if (Widget->IsClass<FCompoundWidget>())
		{
			FArray<FSharedPtr<FWidget>> Children;
			FSafeCast<FCompoundWidget>(Widget)->GetChildren(Children);

			for (int i = 0; i < Children.GetNum(); i++)
				CollectUserSettingsRecursively(Children[i], rOut);
		}
	}
}

// ----------------------------------------------------------------
// Function:	UpdateDisplayScale
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::UpdateDisplayScale(int Scale, bool bOverride)
{
	m_bDisplayScaleOverride = bOverride;
	if (Scale != m_DisplayScale)
	{
		m_DisplayScale = Scale;

		ReloadStyleSheet();
	}
}

// ----------------------------------------------------------------
// Function:	GetDisplayScale
// Description:	N/A
// ----------------------------------------------------------------
int FUserInterface::GetDisplayScale(const FWindow* pWindow) const
{
	return m_bDisplayScaleOverride ? m_DisplayScale : pWindow != nullptr ? GetIntegerDisplayScale(pWindow->GetDisplayScale()) : 1;
}

// ----------------------------------------------------------------
// Function:	FireWidgetEvent
// Description:	N/A
// ----------------------------------------------------------------
bool FUserInterface::FireWidgetEvent(FWidgetEvent::LDelegate& Delegate, const FSharedPtr<FWidgetEvent>& Event)
{
#ifdef F_ENABLE_STRINGHASH_DEBUG
	const float32 TimeThresholdMsec = 10.0f;
	FTimer Timer;
	Timer.Start();
#endif

	// Call immediately
	bool bReturnValue = Delegate(this, Event);

#ifdef F_ENABLE_STRINGHASH_DEBUG
	const float64 ElapsedMsec = Timer.Stop().ToMillisecondsF64();
	if (ElapsedMsec > TimeThresholdMsec)
		FLog::Print("[UI] Event '%s' took %f ms to execute, consider making the event asynchronous\n", Event->GetName().GetDebugString(), ElapsedMsec);
#endif

	return bReturnValue;
}

// ----------------------------------------------------------------
// Function:	HandleWidgetEvent
// Description:	N/A
// ----------------------------------------------------------------
bool FUserInterface::HandleWidgetEvent(FWidgetEventDelegate* pEventDelegate, const FSharedPtr<FWidgetEvent>& Event)
{
	if (pEventDelegate)
	{
		if (pEventDelegate->m_bAsync)
		{
			// Call asynchronous
			FFireAsyncEventJob* pJob = new FFireAsyncEventJob(this, Event, pEventDelegate->m_Delegate);
			m_ThreadPool.Schedule(pJob);

			return true;
		}
		else if (FPlatform::GetCallingThreadId() != m_ThreadId)
		{
			F_CRITICAL_SECTION_SCOPE(m_QueuedWidgetEventsMutex);

			// Called synchronus event from worker thread. Queue for UI thread to fire
			LQueuedWidgetEvent QueuedEvent;
			QueuedEvent.m_Delegate = pEventDelegate->m_Delegate;
			QueuedEvent.m_Event = Event;
			m_QueuedWidgetEvents.PushBack(QueuedEvent);

			return true;
		}
		else
		{
			return FireWidgetEvent(pEventDelegate->m_Delegate, Event);
		}
	}

	return false;
}

// ----------------------------------------------------------------
// Function:	HandleMouseMove
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::HandleMouseMove(const FInputState& InputState)
{
	for (FSharedPtr<FWidget> Widget = m_HoveredWidget.Lock(); Widget; Widget = Widget->GetParent())
	{
		if (!Widget->GetFlags().IsSet(FWidget::FLAG_DISABLED) && Widget->OnMouseMove(InputState))
			break;
	}
}

// ----------------------------------------------------------------
// Function:	HandleMouseWheel
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::HandleMouseWheel(const FInputState& InputState, int Value)
{
	for (FSharedPtr<FWidget> Widget = m_HoveredWidget.Lock(); Widget; Widget = Widget->GetParent())
	{
		if (!Widget->GetFlags().IsSet(FWidget::FLAG_DISABLED) && Widget->OnMouseWheel(InputState, Value))
			break;
	}
}

// ----------------------------------------------------------------
// Function:	HandleMouseClick
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::HandleMouseClick(const FInputState& InputState, int Button)
{
	FSharedPtr<FWidget> HoveredWidget = m_HoveredWidget.Lock();
	if (HoveredWidget)
	{
		if (!HoveredWidget->GetFlags().IsSet(FWidget::FLAG_DISABLED))
			SetFocusedWidget(HoveredWidget);

		for (FSharedPtr<FWidget> Widget = m_HoveredWidget.Lock(); Widget; Widget = Widget->GetParent())
		{
			if (!Widget->GetFlags().IsSet(FWidget::FLAG_DISABLED) && Widget->OnMouseClick(InputState, Button))
				break;
		}
	}

	m_Drag.m_bCanBegin = true;
	m_Drag.m_StartPosition = InputState.GetMousePosition();
	m_Drag.m_StartWidget = m_HoveredWidget;
	m_DoubleClickWidget = m_HoveredWidget;
}

// ----------------------------------------------------------------
// Function:	HandleMouseDbClick
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::HandleMouseDbClick(const FInputState& InputState, int Button)
{
	FSharedPtr<FWidget> HoveredWidget = m_HoveredWidget.Lock();
	if (HoveredWidget)
	{
		if (!HoveredWidget->GetFlags().IsSet(FWidget::FLAG_DISABLED))
			SetFocusedWidget(HoveredWidget);

		for (FSharedPtr<FWidget> Widget = m_HoveredWidget.Lock(); Widget; Widget = Widget->GetParent())
		{
			if (!Widget->GetFlags().IsSet(FWidget::FLAG_DISABLED) && Widget->OnMouseDoubleClick(InputState, Button))
				break;
		}
	}

	// Next click starts a new double click
	m_DoubleClickWidget.Reset();
}

// ----------------------------------------------------------------
// Function:	HandleMouseRelease
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::HandleMouseRelease(const FInputState& InputState, int Button)
{
	HandleDrop();

	for (FSharedPtr<FWidget> Widget = m_HoveredWidget.Lock(); Widget; Widget = Widget->GetParent())
	{
		if (!Widget->GetFlags().IsSet(FWidget::FLAG_DISABLED) && Widget->OnMouseRelease(InputState, Button))
			break;
	}
}

// ----------------------------------------------------------------
// Function:	HandleMouseEnterAndLeave
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::HandleMouseEnterAndLeave(const FInputState& InputState, const FSharedPtr<FWidget>& OldHoveredWidget, const FSharedPtr<FWidget>& NewHoveredWidget)
{
	FSharedPtr<FWidget> Widget;

	Widget = OldHoveredWidget;
	while (Widget && (!NewHoveredWidget || !NewHoveredWidget->FindParent(Widget)))
	{
		Widget->OnMouseLeave(InputState);
		Widget = Widget->GetParent();
	}

	Widget = NewHoveredWidget;
	while (Widget && (!OldHoveredWidget || !OldHoveredWidget->FindParent(Widget)))
	{
		if (!Widget->GetFlags().IsSet(FWidget::FLAG_DISABLED))
			Widget->OnMouseEnter(InputState);
		Widget = Widget->GetParent();
	}
}

// ----------------------------------------------------------------
// Function:	HandleKeyboardType
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::HandleKeyboardType(const FInputState& InputState, const FInputEvent& InputEvent, const FString& TypedText)
{
	for (FSharedPtr<FWidget> Widget = m_FocusedWidget.Lock(); Widget; Widget = Widget->GetParent())
	{
		if (!Widget->GetFlags().IsSet(FWidget::FLAG_DISABLED) && Widget->OnKeyboardType(InputState, InputEvent, TypedText))
			break;
	}
}

// ----------------------------------------------------------------
// Function:	HandleKeyboardScanCode
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::HandleKeyboardScanCode(const FInputState& InputState, const FInputEvent& InputEvent, const FInputEventScanCode& ScanCodeEvent)
{
	if (ScanCodeEvent.IsPress() && ScanCodeEvent.GetScanCode() == F_INPUT_KEY_ESC)
		ClearDrag();

	for (FSharedPtr<FWidget> Widget = m_FocusedWidget.Lock(); Widget; Widget = Widget->GetParent())
	{
		if (!Widget->GetFlags().IsSet(FWidget::FLAG_DISABLED) && Widget->OnKeyboardScanCode(InputState, InputEvent, ScanCodeEvent))
			break;
	}
}

// ----------------------------------------------------------------
// Function:	HandleDrag
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::HandleDrag(const FInputState& InputState, FStyleSheet* pStyleSheet)
{
	if (InputState.IsDown(F_INPUT_MOUSE_0) && m_Drag.m_Widgets.IsEmpty() && !m_LockedFocusWidget)
	{
		// Begin drag
		FSharedPtr<FWidget> HoveredWidget = m_HoveredWidget.Lock();
		const int DragMinDistance = FMax(1, UI_DRAG_MIN_DISTANCE * m_DisplayScale);
		if (m_Drag.m_bCanBegin && HoveredWidget && ivec2::DistanceSqr(m_MousePosition, m_Drag.m_StartPosition) >= DragMinDistance * DragMinDistance)
		{
			m_Drag.m_bCanBegin = false;

			FCanvasRect Rect = HoveredWidget->GetArranged().GetRect();
			Rect += HoveredWidget->GetMargin(pStyleSheet);

			// Call OnDrag starting from the widget that was clicked, not the current hovered widget
			for (FSharedPtr<FWidget> Widget = m_Drag.m_StartWidget.Lock(); Widget; Widget = Widget->GetParent())
			{
				if (Widget->GetFlags().IsSet(FWidget::FLAG_DISABLED))
					continue;

				m_Drag.m_Widgets = Widget->OnDrag();
				if (m_Drag.m_Widgets.IsNonEmpty())
				{
					m_Drag.m_Parent = Widget->GetParent();
					break;
				}
			}

			// Find offsets used to paint drag widgets, computed from click position so the widget snaps to where it was grabbed
			m_Drag.m_WidgetOffsets.SetNum(m_Drag.m_Widgets.GetNum());

			for (int i = 0; i < m_Drag.m_Widgets.GetNum(); i++)
			{
				const FArrangedWidget& ArrangedWidget = m_Drag.m_Widgets[i]->GetArranged();
				m_Drag.m_WidgetOffsets[i] = ArrangedWidget.GetLocalPosition(m_Drag.m_StartPosition);
			}
		}
	}
	else if (m_Drag.m_Widgets.IsNonEmpty())
	{
		// Dragging
		for (FSharedPtr<FWidget> Widget = m_HoveredWidget.Lock(); Widget; Widget = Widget->GetParent())
		{
			if (!Widget->GetFlags().IsSet(FWidget::FLAG_DISABLED) && Widget->OnDragOver(InputState))
				break;
		}
	}
}

// ----------------------------------------------------------------
// Function:	HandleDrop
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::HandleDrop()
{
	FSharedPtr<FWidget> HoveredWidget = m_HoveredWidget.Lock();
	if (HoveredWidget)
	{
		for (int i = 0; i < m_Drag.m_Widgets.GetNum(); i++)
		{
			// De-select
			FSelectableWidget::Select(m_Drag.m_Widgets[i], F_WIDGET_SELECT_MODE_REMOVE);

			// Drop
			const ivec2 DropPosition = HoveredWidget->GetArranged().GetLocalPosition(m_MousePosition);
			if (!HoveredWidget->GetFlags().IsSet(FWidget::FLAG_DISABLED))
				HoveredWidget->OnDrop(m_Drag.m_Widgets[i], DropPosition, false);
		}
	}

	ClearDrag();
}

// ----------------------------------------------------------------
// Function:	ClearDrag
// Description:	N/A
// ----------------------------------------------------------------
void FUserInterface::ClearDrag()
{
	auto DragSource = m_Drag.m_Parent.Lock();
	if (DragSource)
		DragSource->Rearrange();

	m_Drag.m_bCanBegin = false;
	m_Drag.m_Parent.Reset();
	m_Drag.m_Widgets.Clear();
}

// ----------------------------------------------------------------
// Function:	FindHoveredWidget
// Description:	N/A
// ----------------------------------------------------------------
FSharedPtr<FWidget> FUserInterface::FindHoveredWidget()
{
	if (m_RootWidget)
		return FindHoveredWidgetHelper(m_RootWidget);

	return nullptr;
}

// ----------------------------------------------------------------
// Function:	FindHoveredWidgetHelper
// Description:	N/A
// ----------------------------------------------------------------
FSharedPtr<FWidget> FUserInterface::FindHoveredWidgetHelper(const FWidget* pWidget)
{
	const FArrangedWidget& ArrangedWidget = pWidget->GetArranged();

	if (pWidget->OnHitTest(m_MousePosition))
	{
		const int nChildren = ArrangedWidget.GetNumChildren();
		for (int i = nChildren; i--;)
		{
			const FSharedPtr<FWidget>& Child = ArrangedWidget.GetChild(i);
			if (m_Drag.m_Widgets.Find(Child).IsValid())
				continue;

			FSharedPtr<FWidget> Widget = FindHoveredWidgetHelper(Child);
			if (Widget)
				return Widget;
		}

		return pWidget->GetThis();
	}

	return nullptr;
}

