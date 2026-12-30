// Copyright 2026 kirzo

#include "Levels/SKzLevelGraphView.h"
#include "Levels/KzLevelGraph.h"

#include "EditorViewportClient.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Settings/LevelEditorViewportSettings.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"

#define LOCTEXT_NAMESPACE "SKzLevelGraphView"

namespace KzLevelView
{
	const FLinearColor Background = FColor::FromHex(TEXT("#1D1D1D"));
	const FLinearColor Selected = FColor::FromHex(TEXT("#F7A823"));
	const FLinearColor SelectedText = FColor::FromHex(TEXT("#FFC977"));
	const FLinearColor NoMapText = FColor::FromHex(TEXT("#E59A8B"));
	const FLinearColor Apart = FColor::FromHex(TEXT("#E0604C"));
	const FLinearColor Line = FColor::FromHex(TEXT("#C9CED4"));
	const FLinearColor LinkLine = FColor::FromHex(TEXT("#7F868E"));
	const FLinearColor Lock = FColor::FromHex(TEXT("#F0C14B"));
	const FLinearColor Facts = FColor::FromHex(TEXT("#4FA3A5"));
	const FLinearColor Badge = FColor::FromHex(TEXT("#1B1B1B"));
	const FLinearColor AxisColors[] = { FColor::FromHex(TEXT("#E8424B")), FColor::FromHex(TEXT("#6FC13B")), FColor::FromHex(TEXT("#3F86F0")) };

	constexpr double Near = 10.0;
	constexpr double GridSnap = 100.0;
	constexpr double GateSnap = 400.0;
	constexpr double OrbitSpeed = 0.34;
	constexpr float NodeScale = 1.25f;
	constexpr int32 AnimatedFrames = 120;

	/** From the back to the front. */
	enum ELayer
	{
		LayerBackground,
		LayerGrid,
		LayerSides,
		LayerBackEdges,
		LayerEdges,
		LayerGlow,
		LayerConnections,
		LayerArrows,
		LayerGateOutlines,
		LayerGates,
		LayerBadgeOutlines,
		LayerBadges,
		LayerBadgeIcons,
		LayerText,
		LayerGizmo,
		LayerGizmoArrows,
		LayerGizmoCenter,
		LayerCount
	};

	/** The corners of each side of a box, and the way it faces. */
	const int32 SideCorners[6][4] = { { 0, 1, 2, 3 }, { 4, 5, 6, 7 }, { 0, 1, 5, 4 }, { 1, 2, 6, 5 }, { 2, 3, 7, 6 }, { 3, 0, 4, 7 } };
	const FVector SideNormals[6] = { -FVector::ZAxisVector, FVector::ZAxisVector, -FVector::YAxisVector, FVector::XAxisVector, FVector::YAxisVector, -FVector::XAxisVector };

	/** The two corners of each edge of a box, and the two sides it is between. */
	const int32 Edges[12][4] = { { 0, 1, 0, 2 }, { 1, 2, 0, 3 }, { 2, 3, 0, 4 }, { 3, 0, 0, 5 }, { 4, 5, 1, 2 }, { 5, 6, 1, 3 }, { 6, 7, 1, 4 }, { 7, 4, 1, 5 }, { 0, 4, 2, 5 }, { 1, 5, 2, 3 }, { 2, 6, 3, 4 }, { 3, 7, 4, 5 } };

	/** As a color picker would mix them, not as light does. */
	FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, float Alpha)
	{
		const FColor From = A.ToFColorSRGB();
		const FColor To = B.ToFColorSRGB();
		return FLinearColor(FColor(FMath::RoundToInt(FMath::Lerp<float>(From.R, To.R, Alpha)), FMath::RoundToInt(FMath::Lerp<float>(From.G, To.G, Alpha)), FMath::RoundToInt(FMath::Lerp<float>(From.B, To.B, Alpha))));
	}

	double DistanceToLine(FVector2f Point, const TArray<FVector2f>& Points)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			const FVector2f Along = Points[Index] - Points[Index - 1];
			const float Alpha = FMath::Clamp(((Point - Points[Index - 1]) | Along) / FMath::Max(Along.SizeSquared(), UE_KINDA_SMALL_NUMBER), 0.0f, 1.0f);
			Best = FMath::Min<double>(Best, FVector2f::Distance(Point, Points[Index - 1] + Along * Alpha));
		}
		return Best;
	}

	bool IsInside(FVector2f Point, const TArray<FVector2f>& Polygon)
	{
		bool bInside = false;
		for (int32 Index = 0, Last = Polygon.Num() - 1; Index < Polygon.Num(); Last = Index++)
		{
			const FVector2f& A = Polygon[Index];
			const FVector2f& B = Polygon[Last];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	FString DescribeFacts(const TMap<FGameplayTag, int32>& Entries)
	{
		TArray<FString> Names;
		for (const TPair<FGameplayTag, int32>& Fact : Entries)
		{
			Names.Add(Fact.Value > 1 ? FString::Printf(TEXT("%s x%d"), *Fact.Key.ToString(), Fact.Value) : Fact.Key.ToString());
		}
		return FString::Join(Names, TEXT(", "));
	}
}

/** The camera of the 3D view: from the world to its own space, right, up and depth, and from there to the widget. */
struct FKzLevelProjection
{
	FVector Target;
	FVector Right;
	FVector Up;
	FVector Forward;
	FVector2f Center;
	double Distance;
	double Focal;
	bool bOrthographic;

	FVector ToView(const FVector& Point) const
	{
		const FVector Relative = Point - Target;
		return FVector(Relative | Right, Relative | Up, (Relative | Forward) + Distance);
	}

	bool IsAhead(const FVector& ViewPoint) const { return bOrthographic || ViewPoint.Z >= KzLevelView::Near; }

	/** How many pixels a unit takes at a depth. */
	double GetScale(double Depth) const { return Focal / (bOrthographic ? Distance : FMath::Max(Depth, KzLevelView::Near)); }

	FVector2f ToScreen(const FVector& ViewPoint) const
	{
		const double Scale = GetScale(ViewPoint.Z);
		return Center + FVector2f(ViewPoint.X * Scale, -ViewPoint.Y * Scale);
	}

	FVector2f Project(const FVector& Point) const { return ToScreen(ToView(Point)); }

	bool Faces(const FVector& Point, const FVector& Normal) const
	{
		return (bOrthographic ? Normal | Forward : Normal | (Point - (Target - Forward * Distance))) < 0.0;
	}

	/** Cuts what is behind the camera off a shape without holes. */
	TArray<FVector2f> ProjectPolygon(TConstArrayView<FVector> ViewPoints) const
	{
		TArray<FVector2f> Points;
		for (int32 Index = 0; Index < ViewPoints.Num(); ++Index)
		{
			const FVector& A = ViewPoints[Index];
			const FVector& B = ViewPoints[(Index + 1) % ViewPoints.Num()];
			if (IsAhead(A))
			{
				Points.Add(ToScreen(A));
			}
			if (IsAhead(A) != IsAhead(B))
			{
				Points.Add(ToScreen(FMath::Lerp(A, B, (KzLevelView::Near - A.Z) / (B.Z - A.Z))));
			}
		}
		return Points;
	}

	/** Empty when all of it is behind the camera. */
	TArray<FVector2f> ProjectLine(const FVector& ViewA, const FVector& ViewB) const
	{
		if (!IsAhead(ViewA) && !IsAhead(ViewB))
		{
			return {};
		}
		const FVector Cut = IsAhead(ViewA) == IsAhead(ViewB) ? FVector::ZeroVector : FMath::Lerp(ViewA, ViewB, (KzLevelView::Near - ViewA.Z) / (ViewB.Z - ViewA.Z));
		return { ToScreen(IsAhead(ViewA) ? ViewA : Cut), ToScreen(IsAhead(ViewB) ? ViewB : Cut) };
	}
};

/** Draws in the widget's own space. */
struct FKzLevelPainter
{
	const FGeometry& Geometry;
	FSlateWindowElementList& Elements;
	int32 FirstLayer;
	const FSlateBrush* CircleBrush;
	TArray<FSlateVertex> Vertices;
	TArray<SlateIndex> Indices;

	FKzLevelPainter(const FGeometry& InGeometry, FSlateWindowElementList& InElements, int32 InFirstLayer, const FSlateBrush* InCircleBrush)
		: Geometry(InGeometry)
		, Elements(InElements)
		, FirstLayer(InFirstLayer)
		, CircleBrush(InCircleBrush)
	{
	}

	/** Filled, drawn in the order they are added when the layer is flushed. */
	void AddPolygon(const TArray<FVector2f>& Points, const FLinearColor& Color)
	{
		const int32 First = Vertices.Num();
		for (const FVector2f& Point : Points)
		{
			FSlateVertex& Vertex = Vertices.AddZeroed_GetRef();
			Vertex.Position = FVector2f(Geometry.LocalToAbsolute(Point));
			Vertex.Color = Color.ToFColorSRGB();
		}
		for (int32 Index = 2; Index < Points.Num(); ++Index)
		{
			Indices.Append({ static_cast<SlateIndex>(First), static_cast<SlateIndex>(First + Index - 1), static_cast<SlateIndex>(First + Index) });
		}
	}

	void FlushPolygons(int32 Layer)
	{
		if (!Indices.IsEmpty())
		{
			const FSlateResourceHandle White = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FAppStyle::GetBrush("WhiteBrush"));
			FSlateDrawElement::MakeCustomVerts(Elements, FirstLayer + Layer, White, Vertices, Indices, nullptr, 0, 0);
		}
		Vertices.Reset();
		Indices.Reset();
	}

	void Lines(int32 Layer, TArray<FVector2f> Points, const FLinearColor& Color, float Thickness, bool bDashed = false) const
	{
		if (Points.Num() < 2)
		{
			return;
		}
		if (bDashed)
		{
			FSlateDrawElement::MakeDashedLines(Elements, FirstLayer + Layer, Geometry.ToPaintGeometry(), MoveTemp(Points), ESlateDrawEffect::None, Color, Thickness, 6.0f);
		}
		else
		{
			FSlateDrawElement::MakeLines(Elements, FirstLayer + Layer, Geometry.ToPaintGeometry(), MoveTemp(Points), ESlateDrawEffect::None, Color, true, Thickness);
		}
	}

	/** An arrowhead at To, coming from From. Its outline is what smooths it. */
	void Arrow(int32 Layer, FVector2f From, FVector2f To, const FLinearColor& Color, float Size)
	{
		const FVector2f Along = (To - From).GetSafeNormal();
		const FVector2f Side(-Along.Y, Along.X);
		const TArray<FVector2f> Points = { To + Along * Size, To - Along * Size * 0.75f + Side * Size * 0.8f, To - Along * Size * 0.75f - Side * Size * 0.8f };
		AddPolygon(Points, Color);
		Lines(Layer, { Points[0], Points[1], Points[2], Points[0] }, Color, 1.0f);
	}

	void Box(int32 Layer, FVector2f Center, FVector2f Size, const FSlateBrush* Brush, const FLinearColor& Color) const
	{
		FSlateDrawElement::MakeBox(Elements, FirstLayer + Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Center - Size * 0.5f)), Brush, ESlateDrawEffect::None, Color);
	}

	void Square(int32 Layer, FVector2f Center, float Radius, const FLinearColor& Color) const
	{
		Box(Layer, Center, FVector2f(Radius * 2.0f), FAppStyle::GetBrush("WhiteBrush"), Color);
	}

	void Circle(int32 Layer, FVector2f Center, float Radius, const FLinearColor& Color) const
	{
		Box(Layer, Center, FVector2f(Radius * 2.0f), CircleBrush, Color);
	}

	static FVector2f Measure(const FText& Text, const FSlateFontInfo& Font)
	{
		return FVector2f(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font));
	}

	void Text(int32 Layer, FVector2f Center, const FText& Text, const FSlateFontInfo& Font, const FLinearColor& Color) const
	{
		const FVector2f Size = Measure(Text, Font);
		FSlateDrawElement::MakeText(Elements, FirstLayer + Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Center - Size * 0.5f)), Text, Font, ESlateDrawEffect::None, Color);
	}

	static FSlateFontInfo Font(bool bBold, float Size)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size, FFontOutlineSettings(2, FLinearColor(FColor(20, 20, 20, 217))));
	}
};

SKzLevelGraphView::~SKzLevelGraphView()
{
	if (Model.IsValid())
	{
		Model->OnChanged.RemoveAll(this);
		Model->OnSelectionChanged.RemoveAll(this);
	}
}

void SKzLevelGraphView::Construct(const FArguments& InArgs, const TSharedRef<FKzLevelGraphModel>& InModel)
{
	Model = InModel;
	OnItemActivated = InArgs._OnItemActivated;
	OnMakeMenu = InArgs._OnMakeMenu;
	Model->OnChanged.AddSP(this, &SKzLevelGraphView::OnModelChanged);
	Model->OnSelectionChanged.AddSP(this, &SKzLevelGraphView::Redraw);
	SetClipping(EWidgetClipping::ClipToBounds);
	SetToolTipText(TAttribute<FText>::CreateSP(this, &SKzLevelGraphView::GetHoverText));

	SyncNodes();
	FrameAll();
}

void SKzLevelGraphView::OnModelChanged(bool bStructure)
{
	if (bStructure)
	{
		SyncNodes();
		Hovered = FKzLevelItem();
	}
	Redraw();
}

void SKzLevelGraphView::SetMode(EKzLevelGraphMode InMode)
{
	if (Mode != InMode)
	{
		Mode = InMode;
		Hovered = FKzLevelItem();
		if (Mode == EKzLevelGraphMode::Links)
		{
			FrameAll();
			Animate(KzLevelView::AnimatedFrames);
		}
		Redraw();
	}
}

void SKzLevelGraphView::SetCamera(EKzLevelGraphCamera InCamera)
{
	Camera = InCamera;
	switch (Camera)
	{
	case EKzLevelGraphCamera::Perspective:
		Rotation = FRotator(-26.0, 35.0, 0.0);
		break;
	case EKzLevelGraphCamera::Top:
		Rotation = FRotator(-90.0, 0.0, 0.0);
		break;
	case EKzLevelGraphCamera::Front:
		Rotation = FRotator(0.0, 180.0, 0.0);
		break;
	case EKzLevelGraphCamera::Right:
		Rotation = FRotator(0.0, 90.0, 0.0);
		break;
	}
	Redraw();
}

void SKzLevelGraphView::SetRotation(double Yaw, double Pitch, bool bAroundCamera)
{
	const FVector Eye = Target - Rotation.Vector() * Distance;
	Rotation = FRotator(Pitch, FRotator::NormalizeAxis(Yaw), 0.0);
	if (bAroundCamera)
	{
		Target = Eye + Rotation.Vector() * Distance;
	}
	Redraw();
}

EActiveTimerReturnType SKzLevelGraphView::TickFlight(double CurrentTime, float DeltaTime)
{
	if (Drag != EDrag::Look)
	{
		FlightTimer.Reset();
		return EActiveTimerReturnType::Stop;
	}

	const FKzLevelProjection View = GetProjection();
	const FViewportNavigationCommands& Keys = FViewportNavigationCommands::Get();
	const TPair<TSharedPtr<FUICommandInfo>, FVector> Ways[] = {
		{ Keys.Forward, View.Forward }, { Keys.Backward, -View.Forward },
		{ Keys.Right, View.Right }, { Keys.Left, -View.Right },
		{ Keys.WorldUp, FVector::ZAxisVector }, { Keys.WorldDown, -FVector::ZAxisVector },
		{ Keys.LocalUp, View.Up }, { Keys.LocalDown, -View.Up } };

	FVector Way = FVector::ZeroVector;
	for (const TPair<TSharedPtr<FUICommandInfo>, FVector>& Each : Ways)
	{
		if (HeldKeys.Contains(Each.Key->GetActiveChord(EMultipleKeyBindingIndex::Primary)->Key) || HeldKeys.Contains(Each.Key->GetActiveChord(EMultipleKeyBindingIndex::Secondary)->Key))
		{
			Way += Each.Value;
		}
	}
	if (!Way.IsNearlyZero())
	{
		// A slow frame isn't a leap, and letting go of the button opens no menu
		Target += Way.GetClampedToMaxSize(1.0) * (Distance * FlySpeed * FMath::Min(DeltaTime, 0.1f));
		bDragged = true;
		Redraw();
	}
	return EActiveTimerReturnType::Continue;
}

FKzLevelProjection SKzLevelGraphView::GetProjection() const
{
	const FRotationMatrix Axes(Rotation);
	FKzLevelProjection View;
	View.Target = Target;
	View.Forward = Axes.GetScaledAxis(EAxis::X);
	View.Right = Axes.GetScaledAxis(EAxis::Y);
	View.Up = Axes.GetScaledAxis(EAxis::Z);
	View.Center = ViewSize * 0.5f;
	View.Distance = Distance;
	View.Focal = ViewSize.Y * 1.25;
	View.bOrthographic = Camera != EKzLevelGraphCamera::Perspective;
	return View;
}

int32 SKzLevelGraphView::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	ViewSize = FVector2f::Max(FVector2f(AllottedGeometry.GetLocalSize()), FVector2f(1.0f));
	LevelShapes.Reset();
	GateShapes.Reset();
	ConnectionShapes.Reset();
	AxisShapes.Reset();

	FKzLevelPainter Painter(AllottedGeometry, OutDrawElements, LayerId, &CircleBrush);
	Painter.Box(KzLevelView::LayerBackground, ViewSize * 0.5f, ViewSize, FAppStyle::GetBrush("WhiteBrush"), KzLevelView::Background);
	if (Model->GetGraph())
	{
		if (Mode == EKzLevelGraphMode::Space)
		{
			PaintSpace(Painter);
		}
		else
		{
			PaintLinks(Painter);
		}
	}
	return LayerId + KzLevelView::LayerCount;
}

void SKzLevelGraphView::PaintGrid(FKzLevelPainter& Painter, const FKzLevelProjection& View) const
{
	double Step = 100.0;
	for (bool bFive = true; Distance / Step > 40.0; bFive = !bFive)
	{
		Step *= bFive ? 5.0 : 2.0;
	}

	// On the floor, or on the wall the camera looks at
	const FVector U = Camera == EKzLevelGraphCamera::Front ? FVector::YAxisVector : FVector::XAxisVector;
	const FVector V = Camera == EKzLevelGraphCamera::Front || Camera == EKzLevelGraphCamera::Right ? FVector::ZAxisVector : FVector::YAxisVector;
	// Around the camera, so that it stays put when it looks around
	const FVector Middle = View.bOrthographic ? Target : Target - View.Forward * Distance;
	const int64 Lines = FMath::CeilToInt64(Distance * (View.bOrthographic ? 1.2 : 2.2) / Step);
	const int64 CenterU = FMath::RoundToInt64((Middle | U) / Step);
	const int64 CenterV = FMath::RoundToInt64((Middle | V) / Step);

	for (int64 Offset = -Lines; Offset <= Lines; ++Offset)
	{
		const auto Paint = [&](int64 Index, const FVector& Across, const FVector& Along, int64 Center)
		{
			const FVector From = Across * (Index * Step) + Along * ((Center - Lines) * Step);
			const FVector To = Across * (Index * Step) + Along * ((Center + Lines) * Step);
			Painter.Lines(KzLevelView::LayerGrid, View.ProjectLine(View.ToView(From), View.ToView(To)), FLinearColor(1.0f, 1.0f, 1.0f, Index % 5 == 0 ? 0.085f : 0.035f), 1.0f);
		};
		Paint(CenterU + Offset, U, V, CenterV);
		Paint(CenterV + Offset, V, U, CenterU);
	}
}

TArray<FVector> SKzLevelGraphView::MakeCurve(const FKzLevelConnection& Connection, const FKzLevelProjection& View) const
{
	const FKzLevelGateSpot* From = Model->FindGateSpot(Connection.From);
	const FKzLevelGateSpot* To = Model->FindGateSpot(Connection.To);
	if (!From || !To)
	{
		return {};
	}

	// Offset to one side of the way it goes, which for the way back is the other one
	FVector Side = From->Direction ^ FVector::ZAxisVector;
	if (Side.Size() < 0.1)
	{
		Side = FVector::XAxisVector * (From->Direction.Z > 0.0 ? -1.0 : 1.0);
	}
	Side.Normalize();

	const double Gap = FVector::Dist(From->Location, To->Location);
	const bool bApart = Gap > FKzLevelGraphModel::MeetDistance;
	const double Scale = View.GetScale(View.ToView(From->Location).Z);
	const FVector Offset = Side * FMath::Max(110.0, 6.0 / Scale);
	const double Inside = FMath::Max(450.0, 16.0 / Scale);
	const FVector Start = From->Location - From->Direction * Inside + Offset;
	const FVector End = To->Location - To->Direction * Inside + Offset;

	TArray<FVector> Points;
	if (!bApart)
	{
		constexpr int32 Count = 8;
		for (int32 Index = 0; Index <= Count; ++Index)
		{
			Points.Add(FMath::Lerp(Start, End, static_cast<double>(Index) / Count));
		}
		return Points;
	}

	const double Reach = FMath::Max(300.0, Gap * 0.4);
	const FVector Controls[4] = { Start, From->Location + From->Direction * Reach + Offset, To->Location + To->Direction * Reach + Offset, End };
	FVector::EvaluateBezier(Controls, 25, Points);
	return Points;
}

FLinearColor SKzLevelGraphView::GetConnectionColor(const FKzLevelConnection& Connection, const FLinearColor& Plain) const
{
	const FKzLevelItem Item = FKzLevelItem::Connection(Connection.ID);
	if (Model->IsSelected(Item))
	{
		return KzLevelView::Selected;
	}
	if (Connection.Transition == EKzLevelTransition::Seamless && Model->GetGap(Connection) > FKzLevelGraphModel::MeetDistance)
	{
		return KzLevelView::Apart;
	}
	return Hovered == Item ? FLinearColor::White : Plain;
}

void SKzLevelGraphView::PaintFactBadges(FKzLevelPainter& Painter, const FKzLevelConnection& Connection, FVector2f Position, bool bSelected) const
{
	if (!Connection.RequiredFacts.IsEmpty())
	{
		const FLinearColor Color = bSelected ? KzLevelView::Selected : KzLevelView::Lock;
		Painter.Circle(KzLevelView::LayerBadgeOutlines, Position, 9.75f, Color);
		Painter.Circle(KzLevelView::LayerBadges, Position, 8.25f, KzLevelView::Badge);
		Painter.Box(KzLevelView::LayerBadgeIcons, Position, FVector2f(11.0f), FAppStyle::GetBrush("Icons.Lock"), Color);
		Position.X += 15.0f;
	}
	if (!Connection.Facts.IsEmpty())
	{
		Painter.Circle(KzLevelView::LayerBadgeOutlines, Position, 6.5f, KzLevelView::Badge);
		Painter.Circle(KzLevelView::LayerBadges, Position, 4.5f, KzLevelView::Facts);
	}
}

void SKzLevelGraphView::PaintConnecting(FKzLevelPainter& Painter, FVector2f From) const
{
	Painter.Lines(KzLevelView::LayerGizmo, { From, DragLast }, KzLevelView::Selected, 2.5f);
	Painter.Arrow(KzLevelView::LayerGizmoArrows, From, DragLast, KzLevelView::Selected, 8.0f);
	Painter.FlushPolygons(KzLevelView::LayerGizmoArrows);
}

void SKzLevelGraphView::PaintSpace(FKzLevelPainter& Painter) const
{
	using namespace KzLevelView;

	const UKzLevelGraph* Graph = Model->GetGraph();
	const FKzLevelProjection View = GetProjection();
	PaintGrid(Painter, View);

	struct FSide
	{
		TArray<FVector2f> Points;
		FLinearColor Color;
		double Depth;
	};
	struct FLabel
	{
		int32 Shape;
		FText Text;
		FVector2f Position;
		FLinearColor Color;
		double Depth;
		bool bAlways;
	};
	TArray<FSide> Sides;
	TArray<FLabel> Labels;
	TSet<FGuid> Visible;

	for (const FKzLevelNode& Level : Graph->Levels)
	{
		const FKzLevelSpot* Spot = Model->FindLevelSpot(Level.ID);
		if (!Spot || !Model->IsVisible(Level))
		{
			continue;
		}
		Visible.Add(Level.ID);

		const FKzLevelItem Item = FKzLevelItem::Level(Level.ID);
		const bool bSelected = Model->IsSelected(Item);
		const bool bHovered = Hovered == Item;
		const bool bMap = Spot->Map.bExists;
		const FLinearColor Color = Model->GetColor(Level);
		const FVector Min = Spot->Box.Min;
		const FVector Max = Spot->Box.Max;
		const FVector Corners[8] = { Min, FVector(Max.X, Min.Y, Min.Z), FVector(Max.X, Max.Y, Min.Z), FVector(Min.X, Max.Y, Min.Z), FVector(Min.X, Min.Y, Max.Z), FVector(Max.X, Min.Y, Max.Z), Max, FVector(Min.X, Max.Y, Max.Z) };
		FVector ViewCorners[8];
		for (int32 Index = 0; Index < 8; ++Index)
		{
			ViewCorners[Index] = View.ToView(Corners[Index]);
		}

		FLevelShape& Shape = LevelShapes.AddDefaulted_GetRef();
		Shape.ID = Level.ID;

		bool bFront[6];
		for (int32 Index = 0; Index < 6; ++Index)
		{
			const int32* Each = SideCorners[Index];
			const FVector Middle = (Corners[Each[0]] + Corners[Each[2]]) * 0.5;
			bFront[Index] = View.Faces(Middle, SideNormals[Index]);

			float Alpha = 0.05f;
			if (bMap)
			{
				Alpha = Index == 0 ? 0.30f : Index == 1 ? 0.10f : !bFront[Index] ? 0.06f : SideNormals[Index].X != 0.0 ? 0.13f : 0.18f;
			}
			Alpha += bSelected || bHovered ? 0.08f : 0.0f;

			TArray<FVector2f> Points = View.ProjectPolygon({ ViewCorners[Each[0]], ViewCorners[Each[1]], ViewCorners[Each[2]], ViewCorners[Each[3]] });
			if (Points.Num() < 3)
			{
				continue;
			}
			const double Depth = View.ToView(Middle).Z;
			if (bFront[Index])
			{
				Shape.Sides.Add(Points);
				Shape.SideDepths.Add(Depth);
			}
			Sides.Add({ MoveTemp(Points), (bSelected ? Mix(Color, Selected, 0.35f) : Color).CopyWithNewOpacity(Alpha), Depth });
		}

		const FLinearColor EdgeColor = bSelected ? Selected : Mix(Color, FLinearColor::White, bHovered ? 0.6f : 0.28f);
		for (const int32* Edge : Edges)
		{
			const bool bFrontEdge = bFront[Edge[2]] || bFront[Edge[3]];
			Painter.Lines(bFrontEdge ? LayerEdges : LayerBackEdges, View.ProjectLine(ViewCorners[Edge[0]], ViewCorners[Edge[1]]), EdgeColor.CopyWithNewOpacity(bFrontEdge ? 1.0f : 0.3f), !bFrontEdge ? 1.0f : bSelected ? 2.5f : 1.4f, !bMap);
		}

		// How high it is over the ground of the world
		const FVector Bottom(Spot->Box.GetCenter().X, Spot->Box.GetCenter().Y, Min.Z);
		if (bSelected && FMath::Abs(Min.Z) > 1.0)
		{
			const FVector Ground(Bottom.X, Bottom.Y, 0.0);
			Painter.Lines(LayerEdges, View.ProjectLine(View.ToView(Bottom), View.ToView(Ground)), Selected.CopyWithNewOpacity(0.55f), 1.0f, true);
			if (View.IsAhead(View.ToView(Ground)))
			{
				const FText Height = FText::Format(LOCTEXT("Height", "{0}{1} m"), Min.Z > 0.0 ? INVTEXT("+") : FText::GetEmpty(), FText::AsNumber(FMath::RoundToInt(Min.Z / 100.0)));
				Painter.Text(LayerText, View.Project(Ground) + FVector2f(24.0f, -8.0f), Height, FKzLevelPainter::Font(false, 9.0f), Selected);
			}
		}

		const FVector Top = View.ToView(FVector(Bottom.X, Bottom.Y, Max.Z));
		if (View.IsAhead(Top))
		{
			Labels.Add({ LevelShapes.Num() - 1, Level.GetPlaceName(), View.ToScreen(Top) - FVector2f(0.0f, 13.0f), bSelected ? SelectedText : bMap ? FLinearColor::White : NoMapText, Top.Z, bSelected || bHovered });
		}
	}

	Sides.Sort([](const FSide& A, const FSide& B) { return A.Depth > B.Depth; });
	for (const FSide& Side : Sides)
	{
		Painter.AddPolygon(Side.Points, Side.Color);
	}
	Painter.FlushPolygons(LayerSides);

	for (const FKzLevelConnection& Connection : Graph->Connections)
	{
		const FKzLevelGateSpot* From = Model->FindGateSpot(Connection.From);
		const FKzLevelGateSpot* To = Model->FindGateSpot(Connection.To);
		if (!From || !To || !Visible.Contains(From->Level) || !Visible.Contains(To->Level))
		{
			continue;
		}

		FConnectionShape Shape;
		Shape.ID = Connection.ID;
		for (const FVector& Point : MakeCurve(Connection, View))
		{
			const FVector ViewPoint = View.ToView(Point);
			if (View.IsAhead(ViewPoint))
			{
				Shape.Points.Add(View.ToScreen(ViewPoint));
			}
		}
		if (Shape.Points.Num() < 2)
		{
			continue;
		}

		const bool bSelected = Model->IsSelected(FKzLevelItem::Connection(Connection.ID));
		const bool bFade = Connection.Transition == EKzLevelTransition::Fade;
		const FLinearColor Color = GetConnectionColor(Connection, Line);
		if (bSelected)
		{
			Painter.Lines(LayerGlow, Shape.Points, Selected.CopyWithNewOpacity(0.25f), 9.0f);
		}
		Painter.Lines(LayerConnections, Shape.Points, Color, bSelected ? 3.0f : 2.0f, bFade);
		Painter.Arrow(LayerArrows, Shape.Points.Last(1), Shape.Points.Last(), Color, bSelected ? 8.0f : 6.5f);

		const bool bLong = bFade || Model->GetGap(Connection) > FKzLevelGraphModel::MeetDistance;
		PaintFactBadges(Painter, Connection, Shape.Points[bLong ? Shape.Points.Num() / 2 : 1], bSelected);
		ConnectionShapes.Add(MoveTemp(Shape));
	}
	Painter.FlushPolygons(LayerArrows);

	for (const FKzLevelNode& Level : Graph->Levels)
	{
		if (!Visible.Contains(Level.ID))
		{
			continue;
		}
		for (const FKzLevelGateEntry& Gate : Level.Gates)
		{
			const FKzLevelGateSpot* Spot = Model->FindGateSpot(Gate.ID);
			const FVector ViewPoint = Spot ? View.ToView(Spot->Location) : FVector::ZeroVector;
			if (!Spot || !View.IsAhead(ViewPoint))
			{
				continue;
			}
			const FKzLevelItem Item = FKzLevelItem::Gate(Gate.ID);
			const bool bSelected = Model->IsSelected(Item);
			const float Radius = bSelected || Hovered == Item ? 6.0f : 4.5f;
			const FVector2f Position = View.ToScreen(ViewPoint);
			Painter.Square(LayerGateOutlines, Position, Radius + 0.8f, bSelected ? Selected : FLinearColor::White);
			Painter.Square(LayerGates, Position, Radius - 0.8f, bSelected ? Selected : Background);
			GateShapes.Add({ Gate.ID, Position });
		}
	}

	// The nearest first, and only where there is room
	Labels.Sort([](const FLabel& A, const FLabel& B) { return A.bAlways != B.bAlways ? A.bAlways : A.Depth < B.Depth; });
	const FSlateFontInfo LabelFont = FKzLevelPainter::Font(true, 10.5f);
	TArray<FBox2f> Used;
	for (const FLabel& Label : Labels)
	{
		const FVector2f Half = FKzLevelPainter::Measure(Label.Text, LabelFont) * 0.5f + FVector2f(6.0f, 0.0f);
		const FBox2f Box(Label.Position - Half, Label.Position + Half);
		if (Label.bAlways || !Used.ContainsByPredicate([&Box](const FBox2f& Other) { return Other.Intersect(Box); }))
		{
			Used.Add(Box);
			LevelShapes[Label.Shape].Label = Box;
			Painter.Text(LayerText, Label.Position, Label.Text, LabelFont, Label.Color);
		}
	}

	if (Drag == EDrag::Connect && bDragged)
	{
		const FKzLevelGateSpot* Gate = Model->FindGateSpot(DragItem.ID);
		const FKzLevelSpot* Level = Model->FindLevelSpot(DragItem.ID);
		if (Gate || Level)
		{
			PaintConnecting(Painter, View.Project(Gate ? Gate->Location : Level->Box.GetCenter()));
		}
	}
	else
	{
		PaintGizmo(Painter, View);
	}

	const FVector2f Corner(44.0f, ViewSize.Y - 44.0f);
	const FVector Axes[] = { FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector };
	const FText Names[] = { INVTEXT("X"), INVTEXT("Y"), INVTEXT("Z") };
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const FVector2f Along(Axes[Index] | View.Right, -(Axes[Index] | View.Up));
		Painter.Lines(LayerGizmo, { Corner, Corner + Along * 28.0f }, AxisColors[Index], 2.0f);
		if (Along.Size() > 0.1f)
		{
			Painter.Text(LayerText, Corner + Along * 37.0f, Names[Index], FKzLevelPainter::Font(false, 8.0f), AxisColors[Index]);
		}
	}
}

FKzLevelItem SKzLevelGraphView::GetSelectedLevel() const
{
	const FKzLevelItem* Level = Model->GetSelection().FindByPredicate([](const FKzLevelItem& Item) { return Item.Type == EKzLevelItemType::Level; });
	return Level ? *Level : FKzLevelItem();
}

void SKzLevelGraphView::PaintGizmo(FKzLevelPainter& Painter, const FKzLevelProjection& View) const
{
	const FGuid Level = GetSelectedLevel().ID;
	const FKzLevelSpot* Spot = Model->FindLevelSpot(Level);
	if (!Spot || !LevelShapes.ContainsByPredicate([&Level](const FLevelShape& Shape) { return Shape.ID == Level; }))
	{
		return;
	}

	const FVector Center = Spot->Box.GetCenter();
	const FVector ViewCenter = View.ToView(Center);
	if (!View.IsAhead(ViewCenter))
	{
		return;
	}

	const FVector2f Origin = View.ToScreen(ViewCenter);
	const double Length = 78.0 / View.GetScale(ViewCenter.Z);
	const FVector Axes[] = { FVector::XAxisVector, FVector::YAxisVector, FVector::ZAxisVector };
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const FVector2f Tip = View.Project(Center + Axes[Index] * Length);
		const float Pixels = FVector2f::Distance(Origin, Tip);

		// One that points at the camera can't be dragged
		if (Pixels > 8.0f)
		{
			Painter.Lines(KzLevelView::LayerGizmo, { Origin, Tip }, KzLevelView::AxisColors[Index], 3.0f);
			Painter.Arrow(KzLevelView::LayerGizmoArrows, Origin, Tip, KzLevelView::AxisColors[Index], 9.0f);
			AxisShapes.Add({ Axes[Index], Origin, Tip, Pixels / Length });
		}
	}
	Painter.FlushPolygons(KzLevelView::LayerGizmoArrows);
	Painter.Circle(KzLevelView::LayerGizmoCenter, Origin, 4.5f, FLinearColor(FColor(232, 232, 232)));
}

FVector2f SKzLevelGraphView::GetNodePosition(const FLinkNode& Node) const
{
	return ViewSize * 0.5f + (Node.Position + NodePan) * NodeZoom * KzLevelView::NodeScale;
}

float SKzLevelGraphView::GetNodeRadius(const FLinkNode& Node) const
{
	return (7.0f + 2.6f * FMath::Sqrt(static_cast<float>(Node.Links))) * FMath::Sqrt(NodeZoom);
}

void SKzLevelGraphView::PaintLinks(FKzLevelPainter& Painter) const
{
	using namespace KzLevelView;

	const UKzLevelGraph* Graph = Model->GetGraph();
	TMap<FGuid, const FLinkNode*> Visible;
	for (const FLinkNode& Node : Nodes)
	{
		const FKzLevelNode* Level = Graph->FindLevel(Node.ID);
		if (Level && Model->IsVisible(*Level))
		{
			Visible.Add(Node.ID, &Node);
		}
	}

	// Over a level, everything not connected to it steps back
	const bool bDim = Hovered.Type == EKzLevelItemType::Level;
	TSet<FGuid> Around = { Hovered.ID };
	TMap<TPair<FGuid, FGuid>, int32> Repeated;

	for (const FKzLevelConnection& Connection : Graph->Connections)
	{
		const FKzLevelGateSpot* FromGate = Model->FindGateSpot(Connection.From);
		const FKzLevelGateSpot* ToGate = Model->FindGateSpot(Connection.To);
		const FLinkNode* From = FromGate ? Visible.FindRef(FromGate->Level) : nullptr;
		const FLinkNode* To = ToGate ? Visible.FindRef(ToGate->Level) : nullptr;
		if (!From || !To || From == To)
		{
			continue;
		}

		const bool bNear = From->ID == Hovered.ID || To->ID == Hovered.ID;
		if (bNear)
		{
			Around.Append({ From->ID, To->ID });
		}

		const FVector2f A = GetNodePosition(*From);
		const FVector2f B = GetNodePosition(*To);
		const float Length = FMath::Max(FVector2f::Distance(A, B), 1.0f);
		const FVector2f Along = (B - A) / Length;
		const FVector2f Side(-Along.Y, Along.X);
		const int32 Repeat = Repeated.FindOrAdd({ From->ID, To->ID })++;
		const FVector2f Offset = Side * (4.0f + Repeat * 5.0f);
		const FVector2f Start = A + Along * (GetNodeRadius(*From) + 2.0f) + Offset;
		const FVector2f End = B - Along * (GetNodeRadius(*To) + 7.0f) + Offset;
		const FVector2f Control = (Start + End) * 0.5f + Side * (FMath::Min(16.0f, Length * 0.12f) + Repeat * 14.0f);

		FConnectionShape& Shape = ConnectionShapes.AddDefaulted_GetRef();
		Shape.ID = Connection.ID;
		constexpr int32 Count = 14;
		for (int32 Index = 0; Index <= Count; ++Index)
		{
			const float Alpha = static_cast<float>(Index) / Count;
			Shape.Points.Add(FMath::Lerp(FMath::Lerp(Start, Control, Alpha), FMath::Lerp(Control, End, Alpha), Alpha));
		}

		const bool bSelected = Model->IsSelected(FKzLevelItem::Connection(Connection.ID));
		const FLinearColor Color = GetConnectionColor(Connection, LinkLine).CopyWithNewOpacity(bDim && !bNear ? 0.15f : 1.0f);
		if (bSelected)
		{
			Painter.Lines(LayerGlow, Shape.Points, Selected.CopyWithNewOpacity(0.25f), 8.0f);
		}
		Painter.Lines(LayerConnections, Shape.Points, Color, bSelected ? 2.5f : 1.5f, Connection.Transition == EKzLevelTransition::Fade);
		Painter.Arrow(LayerArrows, Shape.Points.Last(1), Shape.Points.Last(), Color, bSelected ? 6.5f : 5.0f);
		if (!bDim || bNear)
		{
			PaintFactBadges(Painter, Connection, Shape.Points[Count / 2], bSelected);
		}
	}
	Painter.FlushPolygons(LayerArrows);

	for (const TPair<FGuid, const FLinkNode*>& Pair : Visible)
	{
		const FKzLevelNode* Level = Graph->FindLevel(Pair.Key);
		const FKzLevelSpot* Spot = Model->FindLevelSpot(Pair.Key);
		const FKzLevelItem Item = FKzLevelItem::Level(Pair.Key);
		const bool bSelected = Model->IsSelected(Item);
		const bool bHovered = Hovered == Item;
		const bool bMap = Spot && Spot->Map.bExists;
		const float Alpha = bDim && !Around.Contains(Pair.Key) ? 0.2f : 1.0f;
		const FLinearColor Color = Model->GetColor(*Level);
		const FVector2f Center = GetNodePosition(*Pair.Value);
		const float Radius = GetNodeRadius(*Pair.Value);

		if (bSelected)
		{
			Painter.Circle(LayerGateOutlines, Center, Radius + 1.5f, Selected.CopyWithNewOpacity(Alpha));
		}
		Painter.Circle(LayerGates, Center, bSelected ? Radius - 1.5f : Radius, (bMap ? Mix(Color, FLinearColor::White, bHovered ? 0.35f : 0.05f) : Background).CopyWithNewOpacity(Alpha));
		if (!bMap && !bSelected)
		{
			TArray<FVector2f> Ring;
			for (int32 Index = 0; Index <= 32; ++Index)
			{
				const float Angle = UE_TWO_PI * Index / 32.0f;
				Ring.Add(Center + FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
			}
			Painter.Lines(LayerBadges, MoveTemp(Ring), Color.CopyWithNewOpacity(Alpha), 1.6f, true);
		}

		const FLinearColor TextColor = bSelected ? SelectedText : bMap ? FLinearColor(FColor(216, 216, 216)) : NoMapText;
		Painter.Text(LayerText, Center + FVector2f(0.0f, Radius + 12.0f), Level->GetPlaceName(), FKzLevelPainter::Font(bSelected || bHovered, 10.0f), TextColor.CopyWithNewOpacity(Alpha));

		FLevelShape& Shape = LevelShapes.AddDefaulted_GetRef();
		Shape.ID = Pair.Key;
		Shape.Center = Center;
		Shape.Radius = Radius;
	}

	const FLinkNode* Source = Drag == EDrag::Connect && bDragged ? Visible.FindRef(DragItem.ID) : nullptr;
	if (Source)
	{
		PaintConnecting(Painter, GetNodePosition(*Source));
	}
}

FKzLevelItem SKzLevelGraphView::Hit(FVector2f Position, bool bConnections) const
{
	for (const FGateShape& Gate : GateShapes)
	{
		if (FVector2f::Distance(Position, Gate.Position) < 7.0f)
		{
			return FKzLevelItem::Gate(Gate.ID);
		}
	}
	if (Mode == EKzLevelGraphMode::Links)
	{
		for (const FLevelShape& Level : LevelShapes)
		{
			if (FVector2f::Distance(Position, Level.Center) < Level.Radius + 3.0f)
			{
				return FKzLevelItem::Level(Level.ID);
			}
		}
	}

	FKzLevelItem Best;
	double BestDistance = 7.0;
	if (bConnections)
	{
		for (const FConnectionShape& Connection : ConnectionShapes)
		{
			const double LineDistance = KzLevelView::DistanceToLine(Position, Connection.Points);
			if (LineDistance < BestDistance)
			{
				BestDistance = LineDistance;
				Best = FKzLevelItem::Connection(Connection.ID);
			}
		}
	}
	if (Best.IsValid() || Mode == EKzLevelGraphMode::Links)
	{
		return Best;
	}

	// By its name, or by the side of a box nearest to the camera
	double BestDepth = TNumericLimits<double>::Max();
	for (const FLevelShape& Level : LevelShapes)
	{
		if (Level.Label.bIsValid && Level.Label.IsInside(Position))
		{
			return FKzLevelItem::Level(Level.ID);
		}
		for (int32 Index = 0; Index < Level.Sides.Num(); ++Index)
		{
			if (Level.SideDepths[Index] < BestDepth && KzLevelView::IsInside(Position, Level.Sides[Index]))
			{
				BestDepth = Level.SideDepths[Index];
				Best = FKzLevelItem::Level(Level.ID);
			}
		}
	}
	return Best;
}

FText SKzLevelGraphView::GetHoverText() const
{
	const UKzLevelGraph* Graph = Model->GetGraph();
	if (!Graph || Drag != EDrag::None)
	{
		return FText::GetEmpty();
	}
	if (Hovered.Type == EKzLevelItemType::Gate)
	{
		const FKzLevelNode* Level = Graph->FindLevelOfGate(Hovered.ID);
		return Level ? FText::Format(LOCTEXT("GateTooltip", "{0}  \u00B7  {1}"), Model->Describe(Hovered), Level->GetPlaceName()) : FText::GetEmpty();
	}
	if (const FKzLevelConnection* Connection = Hovered.Type == EKzLevelItemType::Connection ? Graph->FindConnection(Hovered.ID) : nullptr)
	{
		FText Text = Model->Describe(Hovered);
		if (!Connection->RequiredFacts.IsEmpty())
		{
			Text = FText::Format(LOCTEXT("RequiresTooltip", "{0}  \u00B7  requires {1}"), Text, FText::FromString(KzLevelView::DescribeFacts(Connection->RequiredFacts)));
		}
		if (!Connection->Facts.IsEmpty())
		{
			Text = FText::Format(LOCTEXT("RaisesTooltip", "{0}  \u00B7  raises {1}"), Text, FText::FromString(KzLevelView::DescribeFacts(Connection->Facts)));
		}
		return Text;
	}
	return FText::GetEmpty();
}

FVector SKzLevelGraphView::FindWorldPoint(FVector2f Position, double Height) const
{
	if (Mode == EKzLevelGraphMode::Links)
	{
		return FVector(Target.X, Target.Y, Height);
	}

	const FKzLevelProjection View = GetProjection();
	const FVector2f Offset = Position - View.Center;
	const FVector Across = (View.Right * Offset.X - View.Up * Offset.Y) / View.GetScale(Distance);
	const FVector Point = Target + Across;
	const FVector Ray = View.bOrthographic ? View.Forward : (View.Forward * Distance + Across).GetSafeNormal();

	// Looking along the floor there is no point of it under the cursor: at the depth of what the camera looks at
	const double Along = FMath::Abs(Ray.Z) > 0.05 ? (Height - Point.Z) / Ray.Z : 0.0;
	return Point + Ray * FMath::Clamp(Along, -Distance * 0.9, Distance * 3.0);
}

FReply SKzLevelGraphView::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (Drag != EDrag::None || !Model->GetGraph())
	{
		return FReply::Handled();
	}

	const FVector2f Position = FVector2f(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	const EDrag Turn = Mode == EKzLevelGraphMode::Space ? EDrag::Orbit : EDrag::Pan;
	DragItem = FKzLevelItem();

	if (MouseEvent.GetEffectingButton() == EKeys::MiddleMouseButton)
	{
		Drag = EDrag::Pan;
	}
	else if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		// As in the level editor, where a view from a side has nothing to look around
		Drag = Mode == EKzLevelGraphMode::Space && Camera == EKzLevelGraphCamera::Perspective ? EDrag::Look : EDrag::Pan;
	}
	else if (MouseEvent.IsAltDown())
	{
		Drag = Turn;
	}
	else if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		const FAxisShape* Axis = AxisShapes.FindByPredicate([&Position](const FAxisShape& Each) { return KzLevelView::DistanceToLine(Position, { Each.From, Each.To }) < 8.0; });
		DragItem = Axis ? GetSelectedLevel() : Hit(Position);
		if (Axis)
		{
			DragAxis = *Axis;
			Drag = EDrag::MoveAxis;
		}
		else if (!DragItem.IsValid())
		{
			Drag = Turn;
		}
		else if (MouseEvent.IsControlDown())
		{
			Model->ToggleSelected(DragItem);
			return FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::Mouse);
		}
		else
		{
			if (!Model->IsSelected(DragItem))
			{
				Model->Select(DragItem);
			}
			if (DragItem.Type == EKzLevelItemType::Gate || (DragItem.Type == EKzLevelItemType::Level && MouseEvent.IsShiftDown()))
			{
				Drag = EDrag::Connect;
			}
			else if (DragItem.Type == EKzLevelItemType::Level)
			{
				Drag = Mode == EKzLevelGraphMode::Space ? EDrag::MoveLevels : EDrag::MoveNode;
			}
			else
			{
				Drag = Turn;
			}
		}
	}
	else
	{
		return FReply::Unhandled();
	}

	DragButton = MouseEvent.GetEffectingButton();
	DragStart = DragLast = Position;
	bDragged = false;

	FReply Reply = FReply::Handled().CaptureMouse(SharedThis(this)).SetUserFocus(SharedThis(this), EFocusCause::Mouse);
	if (Drag == EDrag::Look)
	{
		Reply.UseHighPrecisionMouseMovement(SharedThis(this));
		if (!FlightTimer.IsValid())
		{
			FlightTimer = RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateSP(this, &SKzLevelGraphView::TickFlight));
		}
	}
	return Reply;
}

FReply SKzLevelGraphView::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FVector2f Position = FVector2f(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	if (Drag == EDrag::Look)
	{
		// The cursor is hidden and goes back to where it was: what counts is how much the mouse moves
		const FVector2f Delta = FVector2f(MouseEvent.GetCursorDelta());
		DragLast += Delta;
		bDragged |= FVector2f::Distance(DragLast, DragStart) > 4.0f;
		if (bDragged)
		{
			const ULevelEditorViewportSettings* Settings = GetDefault<ULevelEditorViewportSettings>();
			SetRotation(Rotation.Yaw + Delta.X * Settings->MouseSensitivty, FMath::Clamp(Rotation.Pitch - Delta.Y * Settings->MouseSensitivty * (Settings->bInvertMouseLookYAxis ? -1.0 : 1.0), -89.0, 89.0), true);
		}
		return FReply::Handled();
	}
	if (Drag != EDrag::None)
	{
		// A click with a shaky hand is still a click
		bDragged |= FVector2f::Distance(Position, DragStart) > 4.0f;
		if (bDragged)
		{
			DragTo(Position);
		}
		return FReply::Handled();
	}

	const FKzLevelItem Item = Hit(Position);
	if (!(Item == Hovered))
	{
		Hovered = Item;
		Redraw();
	}
	return FReply::Unhandled();
}

void SKzLevelGraphView::DragTo(FVector2f Position)
{
	const FVector2f Delta = Position - DragLast;
	DragLast = Position;

	switch (Drag)
	{
	case EDrag::Orbit:
		// Looking around can leave it further up than this goes
		Camera = EKzLevelGraphCamera::Perspective;
		SetRotation(Rotation.Yaw + Delta.X * KzLevelView::OrbitSpeed, FMath::Clamp(Rotation.Pitch - Delta.Y * KzLevelView::OrbitSpeed, -89.0, FMath::Max(23.0, Rotation.Pitch)), false);
		break;
	case EDrag::Pan:
		if (Mode == EKzLevelGraphMode::Links)
		{
			NodePan += Delta / (NodeZoom * KzLevelView::NodeScale);
		}
		else
		{
			const FKzLevelProjection View = GetProjection();
			Target += (View.Up * Delta.Y - View.Right * Delta.X) / View.GetScale(Distance);
		}
		break;
	case EDrag::MoveNode:
		if (FLinkNode* Node = Nodes.FindByPredicate([this](const FLinkNode& Each) { return Each.ID == DragItem.ID; }))
		{
			Node->Position += Delta / (NodeZoom * KzLevelView::NodeScale);
			Animate(KzLevelView::AnimatedFrames);
		}
		break;
	case EDrag::MoveLevels:
	case EDrag::MoveAxis:
		DragLevels(Delta);
		break;
	case EDrag::Connect:
		Hovered = Hit(Position, false);
		break;
	default:
		break;
	}
	Redraw();
}

void SKzLevelGraphView::DragLevels(FVector2f Delta)
{
	const UKzLevelGraph* Graph = Model->GetGraph();
	const FKzLevelSpot* Spot = Model->FindLevelSpot(DragItem.ID);
	if (!Graph || !Spot)
	{
		return;
	}

	if (!DragTransaction.IsValid())
	{
		DragTransaction = MakeUnique<FScopedTransaction>(LOCTEXT("MoveLevels", "Move Levels"));
		DragDelta = FVector::ZeroVector;
		DragPositions.Reset();
		for (const FKzLevelItem& Item : Model->GetSelection())
		{
			if (const FKzLevelNode* Level = Item.Type == EKzLevelItemType::Level ? Graph->FindLevel(Item.ID) : nullptr)
			{
				DragPositions.Add(Level->ID, Level->Position);
			}
		}
	}
	const FVector* Start = DragPositions.Find(DragItem.ID);
	if (!Start)
	{
		return;
	}

	const FKzLevelProjection View = GetProjection();
	const double Scale = View.GetScale(View.ToView(Spot->Box.GetCenter()).Z);
	FVector Axes;
	if (Drag == EDrag::MoveAxis)
	{
		const FVector2f Along = (DragAxis.To - DragAxis.From).GetSafeNormal();
		DragDelta += DragAxis.Axis * ((Delta | Along) / DragAxis.PixelsPerUnit);
		Axes = DragAxis.Axis;
	}
	else if (Camera == EKzLevelGraphCamera::Front || Camera == EKzLevelGraphCamera::Right)
	{
		DragDelta += (View.Right * Delta.X - View.Up * Delta.Y) / Scale;
		Axes = View.Right.GetAbs() + FVector::ZAxisVector;
	}
	else
	{
		// Over the floor, however low the camera is
		const FVector Ahead = FRotator(0.0, Rotation.Yaw, 0.0).Vector();
		const double Slope = FMath::Max(0.25, FMath::Abs(FMath::Sin(FMath::DegreesToRadians(Rotation.Pitch))));
		DragDelta += View.Right * (Delta.X / Scale) - Ahead * (Delta.Y / Scale / Slope);
		Axes = FVector(1.0, 1.0, 0.0);
	}

	// The level dragged is what lands on the grid; the rest keep their places around it
	FVector Move = FVector::ZeroVector;
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		if (Axes[Axis] > 0.5)
		{
			Move[Axis] = bSnapGrid ? FMath::GridSnap((*Start)[Axis] + DragDelta[Axis], KzLevelView::GridSnap) - (*Start)[Axis] : DragDelta[Axis];
		}
	}

	TMap<FGuid, FVector> Positions = DragPositions;
	for (TPair<FGuid, FVector>& Position : Positions)
	{
		Position.Value += Move;
	}
	if (bSnapGates)
	{
		const FVector Snap = Model->FindSnap(Positions, KzLevelView::GateSnap);
		for (TPair<FGuid, FVector>& Position : Positions)
		{
			Position.Value += Snap;
		}
	}
	Model->MoveLevels(Positions);
}

void SKzLevelGraphView::EndConnecting(FVector2f Position)
{
	const UKzLevelGraph* Graph = Model->GetGraph();
	const FKzLevelNode* From = !Graph ? nullptr : DragItem.Type == EKzLevelItemType::Gate ? Graph->FindLevelOfGate(DragItem.ID) : Graph->FindLevel(DragItem.ID);
	const FKzLevelSpot* Spot = From ? Model->FindLevelSpot(From->ID) : nullptr;
	if (!Spot)
	{
		return;
	}

	const FScopedTransaction Transaction(LOCTEXT("Connect", "Connect Levels"));
	FKzLevelItem To = Hit(Position, false);
	if (!To.IsValid())
	{
		const FVector Place = Mode == EKzLevelGraphMode::Space ? FindWorldPoint(Position, Spot->Box.Min.Z) : FVector(Spot->Box.GetCenter().X, Spot->Box.Max.Y + 1500.0, Spot->Box.Min.Z);
		To = FKzLevelItem::Level(Model->AddLevel(Place.GridSnap(KzLevelView::GridSnap)));
	}
	Model->Connect(DragItem, To);
}

void SKzLevelGraphView::EndDrag()
{
	Drag = EDrag::None;
	DragTransaction.Reset();
	Redraw();
}

FReply SKzLevelGraphView::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (Drag == EDrag::None || MouseEvent.GetEffectingButton() != DragButton)
	{
		return FReply::Unhandled();
	}

	const FVector2f Position = FVector2f(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition()));
	const EDrag Ended = Drag;
	EndDrag();

	if (bDragged && Ended == EDrag::Connect)
	{
		EndConnecting(Position);
	}
	else if (!bDragged && DragButton == EKeys::LeftMouseButton && Ended != EDrag::MoveAxis && !MouseEvent.IsAltDown())
	{
		Model->Select(DragItem);
	}
	else if (!bDragged && DragButton == EKeys::RightMouseButton && OnMakeMenu.IsBound())
	{
		const FKzLevelItem Item = Hit(Position);
		if (Item.IsValid() && !Model->IsSelected(Item))
		{
			Model->Select(Item);
		}
		const FWidgetPath Path = MouseEvent.GetEventPath() ? *MouseEvent.GetEventPath() : FWidgetPath();
		FSlateApplication::Get().PushMenu(SharedThis(this), Path, OnMakeMenu.Execute(Item, FindWorldPoint(Position, 0.0).GridSnap(KzLevelView::GridSnap)), MouseEvent.GetScreenSpacePosition(), FPopupTransitionEffect(FPopupTransitionEffect::ContextMenu));
	}

	FReply Reply = FReply::Handled().ReleaseMouseCapture();
	if (Ended == EDrag::Look)
	{
		Reply.SetMousePos(FVector2D(MyGeometry.LocalToAbsolute(DragStart)).IntPoint());
	}
	return Reply;
}

FReply SKzLevelGraphView::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const FKzLevelItem Item = Hit(FVector2f(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition())));
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && Item.IsValid())
	{
		OnItemActivated.ExecuteIfBound(Item);
		return FReply::Handled();
	}
	return OnMouseButtonDown(MyGeometry, MouseEvent);
}

FReply SKzLevelGraphView::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const float Factor = FMath::Pow(1.1f, MouseEvent.GetWheelDelta());
	if (Mode == EKzLevelGraphMode::Links)
	{
		// What is under the cursor stays there
		const FVector2f Offset = (FVector2f(MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition())) - ViewSize * 0.5f) / KzLevelView::NodeScale;
		const float Zoom = FMath::Clamp(NodeZoom * Factor, 0.1f, 3.0f);
		NodePan += Offset / Zoom - Offset / NodeZoom;
		NodeZoom = Zoom;
	}
	else if (Drag == EDrag::Look)
	{
		FlySpeed = FMath::Clamp(FlySpeed * Factor, 0.02, 10.0);
	}
	else
	{
		Distance = FMath::Clamp(Distance / Factor, 500.0, 10000000.0);
	}
	Redraw();
	return FReply::Handled();
}

FReply SKzLevelGraphView::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
{
	// While it flies they are not shortcuts
	HeldKeys.Add(KeyEvent.GetKey());
	return Drag == EDrag::Look ? FReply::Handled() : SLeafWidget::OnKeyDown(MyGeometry, KeyEvent);
}

FReply SKzLevelGraphView::OnKeyUp(const FGeometry& MyGeometry, const FKeyEvent& KeyEvent)
{
	HeldKeys.Remove(KeyEvent.GetKey());
	return SLeafWidget::OnKeyUp(MyGeometry, KeyEvent);
}

void SKzLevelGraphView::OnFocusLost(const FFocusEvent& FocusEvent)
{
	HeldKeys.Reset();
	SLeafWidget::OnFocusLost(FocusEvent);
}

void SKzLevelGraphView::OnMouseLeave(const FPointerEvent& MouseEvent)
{
	SLeafWidget::OnMouseLeave(MouseEvent);
	if (Drag == EDrag::None && Hovered.IsValid())
	{
		Hovered = FKzLevelItem();
		Redraw();
	}
}

void SKzLevelGraphView::OnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	EndDrag();
}

FCursorReply SKzLevelGraphView::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	if (Drag == EDrag::Look)
	{
		return FCursorReply::Cursor(EMouseCursor::None);
	}
	if (bDragged && Drag != EDrag::None)
	{
		return FCursorReply::Cursor(Drag == EDrag::MoveLevels || Drag == EDrag::MoveAxis || Drag == EDrag::MoveNode ? EMouseCursor::CardinalCross : EMouseCursor::Default);
	}
	return FCursorReply::Cursor(Hovered.IsValid() ? EMouseCursor::Hand : EMouseCursor::Default);
}

void SKzLevelGraphView::FrameBox(const FBox& Box, double Margin)
{
	if (Box.IsValid)
	{
		Target = Box.GetCenter();
		Distance = FMath::Clamp(Box.GetExtent().Size() * Margin, 1500.0, 10000000.0);
	}
}

void SKzLevelGraphView::FrameSelection()
{
	const UKzLevelGraph* Graph = Model->GetGraph();
	TSet<FGuid> Framed;
	for (const FKzLevelItem& Item : Model->GetSelection())
	{
		const FKzLevelConnection* Connection = Graph && Item.Type == EKzLevelItemType::Connection ? Graph->FindConnection(Item.ID) : nullptr;
		for (const FGuid& Gate : { Connection ? Connection->From : Item.ID, Connection ? Connection->To : Item.ID })
		{
			const FKzLevelGateSpot* Spot = Model->FindGateSpot(Gate);
			Framed.Add(Spot ? Spot->Level : Item.ID);
		}
	}
	if (Framed.IsEmpty())
	{
		FrameAll();
		return;
	}

	if (Mode == EKzLevelGraphMode::Links)
	{
		FBox2f Box(ForceInit);
		for (const FLinkNode& Node : Nodes)
		{
			if (Framed.Contains(Node.ID))
			{
				Box += Node.Position;
			}
		}
		NodePan = Box.bIsValid ? -Box.GetCenter() : NodePan;
	}
	else
	{
		FBox Box(ForceInit);
		for (const FGuid& Level : Framed)
		{
			if (const FKzLevelSpot* Spot = Model->FindLevelSpot(Level))
			{
				Box += Spot->Box;
			}
		}
		FrameBox(Box, 3.6);
	}
	Redraw();
}

void SKzLevelGraphView::FrameAll()
{
	FBox2f NodeBox(ForceInit);
	for (const FLinkNode& Node : Nodes)
	{
		NodeBox += Node.Position;
	}
	if (NodeBox.bIsValid)
	{
		const FVector2f Size = NodeBox.GetSize() + FVector2f(200.0f, 150.0f);
		NodePan = -NodeBox.GetCenter();
		NodeZoom = FMath::Clamp(FMath::Min(ViewSize.X / Size.X, ViewSize.Y / Size.Y) / KzLevelView::NodeScale, 0.1f, 1.5f);
	}

	const UKzLevelGraph* Graph = Model->GetGraph();
	FBox Box(ForceInit);
	if (Graph && Mode == EKzLevelGraphMode::Space)
	{
		for (const FKzLevelNode& Level : Graph->Levels)
		{
			if (const FKzLevelSpot* Spot = Model->FindLevelSpot(Level.ID))
			{
				Box += Spot->Box;
			}
		}
		FrameBox(Box, 2.5);
	}
	Redraw();
}

void SKzLevelGraphView::SyncNodes()
{
	const UKzLevelGraph* Graph = Model->GetGraph();
	if (!Graph)
	{
		return;
	}

	const bool bFirst = Nodes.IsEmpty();
	TMap<FGuid, FLinkNode> Old;
	for (const FLinkNode& Node : Nodes)
	{
		Old.Add(Node.ID, Node);
	}

	Nodes.Reset();
	NodeLinks.Reset();
	TMap<FGuid, int32> Indices;
	TArray<int32> Added;
	for (const FKzLevelNode& Level : Graph->Levels)
	{
		FLinkNode Node;
		Node.ID = Level.ID;
		if (const FLinkNode* Known = Old.Find(Level.ID))
		{
			Node = *Known;
			Node.Links = 0;
		}
		else
		{
			// Starts where the 3D view has it, seen from the south and high up
			Node.Position = FVector2f(Level.Position.Y, -Level.Position.X - Level.Position.Z) * 0.07f;
			Added.Add(Nodes.Num());
		}
		Indices.Add(Level.ID, Nodes.Num());
		Nodes.Add(Node);
	}

	TSet<TPair<int32, int32>> Pairs;
	for (const FKzLevelConnection& Connection : Graph->Connections)
	{
		const FKzLevelGateSpot* From = Model->FindGateSpot(Connection.From);
		const FKzLevelGateSpot* To = Model->FindGateSpot(Connection.To);
		if (From && To && From->Level != To->Level)
		{
			const int32 A = Indices.FindChecked(From->Level);
			const int32 B = Indices.FindChecked(To->Level);
			++Nodes[A].Links;
			++Nodes[B].Links;
			Pairs.Add({ FMath::Min(A, B), FMath::Max(A, B) });
		}
	}
	NodeLinks = Pairs.Array();

	if (bFirst)
	{
		// Settled before anyone sees it, within reason when there are many
		const int32 Steps = FMath::Clamp(20000000 / FMath::Max(1, Nodes.Num() * Nodes.Num()), 50, 900);
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			StepNodes();
		}
		return;
	}

	for (const int32 Index : Added)
	{
		const TPair<int32, int32>* Link = NodeLinks.FindByPredicate([Index](const TPair<int32, int32>& Each) { return Each.Key == Index || Each.Value == Index; });
		if (Link)
		{
			const int32 Other = Link->Key == Index ? Link->Value : Link->Key;
			Nodes[Index].Position = Nodes[Other].Position + FVector2f(60.0f, 20.0f + Index % 7);
		}
	}
	if (Mode == EKzLevelGraphMode::Links)
	{
		Animate(KzLevelView::AnimatedFrames);
	}
}

float SKzLevelGraphView::StepNodes()
{
	for (int32 Index = 0; Index < Nodes.Num(); ++Index)
	{
		FLinkNode& Node = Nodes[Index];
		Node.Force = FVector2f(Node.Position.X * -0.004f, Node.Position.Y * -0.006f);
		for (int32 Other = 0; Other < Nodes.Num(); ++Other)
		{
			if (Other != Index)
			{
				// Two on the same spot still part, each to its side
				const FVector2f Away = Node.Position == Nodes[Other].Position ? FVector2f(Index < Other ? -1.0f : 1.0f, 0.5f) : Node.Position - Nodes[Other].Position;
				const float Squared = FMath::Max(400.0f, Away.SizeSquared());
				Node.Force += Away * (7800.0f / (Squared * FMath::Sqrt(Squared)));
			}
		}
	}
	for (const TPair<int32, int32>& Link : NodeLinks)
	{
		const FVector2f Between = Nodes[Link.Value].Position - Nodes[Link.Key].Position;
		const float Length = FMath::Max(Between.Size(), 1.0f);
		const FVector2f Pull = Between * ((Length - 125.0f) * 0.02f / Length);
		Nodes[Link.Key].Force += Pull;
		Nodes[Link.Value].Force -= Pull;
	}

	float Energy = 0.0f;
	for (FLinkNode& Node : Nodes)
	{
		if (Drag == EDrag::MoveNode && Node.ID == DragItem.ID)
		{
			Node.Velocity = FVector2f::ZeroVector;
			continue;
		}
		Node.Velocity = (Node.Velocity + Node.Force) * 0.86f;
		Node.Position += Node.Velocity;
		Energy += FMath::Abs(Node.Velocity.X) + FMath::Abs(Node.Velocity.Y);
	}
	return Energy;
}

void SKzLevelGraphView::Animate(int32 Frames)
{
	FramesLeft = FMath::Max(FramesLeft, Frames);
	if (!NodeTimer.IsValid())
	{
		NodeTimer = RegisterActiveTimer(0.0f, FWidgetActiveTimerDelegate::CreateSP(this, &SKzLevelGraphView::TickNodes));
	}
}

EActiveTimerReturnType SKzLevelGraphView::TickNodes(double CurrentTime, float DeltaTime)
{
	const float Energy = StepNodes();
	FramesLeft = Energy < 0.6f ? 0 : FramesLeft - 1;
	Redraw();
	if (Mode == EKzLevelGraphMode::Links && (FramesLeft > 0 || Drag == EDrag::MoveNode))
	{
		return EActiveTimerReturnType::Continue;
	}
	NodeTimer.Reset();
	return EActiveTimerReturnType::Stop;
}

#undef LOCTEXT_NAMESPACE