// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Levels/KzLevelGraphModel.h"
#include "ScopedTransaction.h"
#include "Widgets/SLeafWidget.h"

struct FKzLevelPainter;
struct FKzLevelProjection;

enum class EKzLevelGraphMode : uint8
{
	/** 3D: every level where it is in the world. */
	Space,

	/** 2D: only what connects with what, laid out by itself. */
	Links
};

enum class EKzLevelGraphCamera : uint8
{
	Perspective,
	Top,
	Front,
	Right
};

/** The levels of a Level Graph, their gates and their connections, in 3D or in 2D. Drawn with Slate: there is no world behind it. */
class SKzLevelGraphView : public SLeafWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnItemActivated, const FKzLevelItem&);
	DECLARE_DELEGATE_RetVal_TwoParams(TSharedRef<SWidget>, FOnMakeMenu, const FKzLevelItem&, const FVector& /*Under the cursor*/);

	SLATE_BEGIN_ARGS(SKzLevelGraphView) {}
		/** Double click. */
		SLATE_EVENT(FOnItemActivated, OnItemActivated)
		SLATE_EVENT(FOnMakeMenu, OnMakeMenu)
	SLATE_END_ARGS()

	virtual ~SKzLevelGraphView() override;
	void Construct(const FArguments& InArgs, const TSharedRef<FKzLevelGraphModel>& InModel);

	EKzLevelGraphMode GetMode() const { return Mode; }
	void SetMode(EKzLevelGraphMode InMode);

	EKzLevelGraphCamera GetCamera() const { return Camera; }
	void SetCamera(EKzLevelGraphCamera InCamera);

	bool IsSnappingGates() const { return bSnapGates; }
	void SetSnappingGates(bool bSnap) { bSnapGates = bSnap; }

	bool IsSnappingGrid() const { return bSnapGrid; }
	void SetSnappingGrid(bool bSnap) { bSnapGrid = bSnap; }

	void FrameSelection();
	void FrameAll();

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float LayoutScaleMultiplier) const override { return FVector2D(400.0, 300.0); }
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent) override;
	virtual FReply OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent) override;
	virtual void OnFocusLost(const FFocusEvent& FocusEvent) override;
	virtual void OnMouseLeave(const FPointerEvent& MouseEvent) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const override;

private:
	enum class EDrag : uint8
	{
		None,
		Orbit,
		Look,
		Pan,
		MoveLevels,
		MoveAxis,
		MoveNode,
		Connect
	};

	/** What was painted, for the mouse to find it. */
	struct FLevelShape
	{
		FGuid ID;
		FBox2f Label = FBox2f(ForceInit);

		/** The sides that face the camera, in 3D. */
		TArray<TArray<FVector2f>> Sides;
		TArray<double> SideDepths;

		/** In 2D. */
		FVector2f Center = FVector2f::ZeroVector;
		float Radius = 0.0f;
	};

	struct FGateShape
	{
		FGuid ID;
		FVector2f Position = FVector2f::ZeroVector;
	};

	struct FConnectionShape
	{
		FGuid ID;
		TArray<FVector2f> Points;
	};

	struct FAxisShape
	{
		FVector Axis = FVector::ZeroVector;
		FVector2f From = FVector2f::ZeroVector;
		FVector2f To = FVector2f::ZeroVector;
		double PixelsPerUnit = 1.0;
	};

	/** A level in 2D. */
	struct FLinkNode
	{
		FGuid ID;
		FVector2f Position = FVector2f::ZeroVector;
		FVector2f Velocity = FVector2f::ZeroVector;
		FVector2f Force = FVector2f::ZeroVector;
		int32 Links = 0;
	};

	void OnModelChanged(bool bStructure);
	void Redraw() { Invalidate(EInvalidateWidgetReason::Paint); }

	FKzLevelProjection GetProjection() const;
	void SetRotation(double Yaw, double Pitch, bool bAroundCamera);

	/** Moves the camera with the keys of the level editor's viewport, while it looks around. */
	EActiveTimerReturnType TickFlight(double CurrentTime, float DeltaTime);
	void PaintSpace(FKzLevelPainter& Painter) const;
	void PaintGrid(FKzLevelPainter& Painter, const FKzLevelProjection& View) const;
	void PaintGizmo(FKzLevelPainter& Painter, const FKzLevelProjection& View) const;
	void PaintLinks(FKzLevelPainter& Painter) const;
	void PaintFactBadges(FKzLevelPainter& Painter, const FKzLevelConnection& Connection, FVector2f Position, bool bSelected) const;
	void PaintConnecting(FKzLevelPainter& Painter, FVector2f From) const;

	/** The line of one direction of a passage, to its own side so the way back has its own. */
	TArray<FVector> MakeCurve(const FKzLevelConnection& Connection, const FKzLevelProjection& View) const;
	FLinearColor GetConnectionColor(const FKzLevelConnection& Connection, const FLinearColor& Plain) const;

	FKzLevelItem Hit(FVector2f Position, bool bConnections = true) const;
	FKzLevelItem GetSelectedLevel() const;
	FText GetHoverText() const;

	/** The point of the world under the cursor, at a height. */
	FVector FindWorldPoint(FVector2f Position, double Height) const;

	void DragTo(FVector2f Position);
	void DragLevels(FVector2f Delta);
	void EndConnecting(FVector2f Position);
	void EndDrag();
	void FrameBox(const FBox& Box, double Margin);

	/** Adds and removes the nodes of the 2D view to match the graph. */
	void SyncNodes();
	float StepNodes();
	void Animate(int32 Frames);
	EActiveTimerReturnType TickNodes(double CurrentTime, float DeltaTime);
	FVector2f GetNodePosition(const FLinkNode& Node) const;
	float GetNodeRadius(const FLinkNode& Node) const;

	TSharedPtr<FKzLevelGraphModel> Model;
	FOnItemActivated OnItemActivated;
	FOnMakeMenu OnMakeMenu;
	FSlateRoundedBoxBrush CircleBrush{ FLinearColor::White };

	EKzLevelGraphMode Mode = EKzLevelGraphMode::Space;
	EKzLevelGraphCamera Camera = EKzLevelGraphCamera::Perspective;
	bool bSnapGates = true;
	bool bSnapGrid = true;

	FRotator Rotation = FRotator(-26.0, 35.0, 0.0);
	FVector Target = FVector::ZeroVector;
	double Distance = 20000.0;

	/** How much of Distance it flies in a second. */
	double FlySpeed = 0.5;
	TSet<FKey> HeldKeys;
	TWeakPtr<FActiveTimerHandle> FlightTimer;

	TArray<FLinkNode> Nodes;
	TArray<TPair<int32, int32>> NodeLinks;
	FVector2f NodePan = FVector2f::ZeroVector;
	float NodeZoom = 1.0f;
	int32 FramesLeft = 0;
	TWeakPtr<FActiveTimerHandle> NodeTimer;

	EDrag Drag = EDrag::None;
	FKey DragButton;
	FVector2f DragStart = FVector2f::ZeroVector;
	FVector2f DragLast = FVector2f::ZeroVector;
	bool bDragged = false;
	FKzLevelItem DragItem;
	FAxisShape DragAxis;
	FVector DragDelta = FVector::ZeroVector;
	TMap<FGuid, FVector> DragPositions;
	TUniquePtr<FScopedTransaction> DragTransaction;
	FKzLevelItem Hovered;

	mutable FVector2f ViewSize = FVector2f(800.0f, 600.0f);
	mutable TArray<FLevelShape> LevelShapes;
	mutable TArray<FGateShape> GateShapes;
	mutable TArray<FConnectionShape> ConnectionShapes;
	mutable TArray<FAxisShape> AxisShapes;
};