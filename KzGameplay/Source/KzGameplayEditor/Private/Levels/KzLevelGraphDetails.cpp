// Copyright 2026 kirzo

#include "Levels/KzLevelGraphDetails.h"
#include "Checkpoint/KzCheckpointEditor.h"
#include "Checkpoint/KzCheckpointGraph.h"
#include "KzGameplayEditorStyle.h"
#include "Levels/KzLevelGraph.h"

#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Engine/World.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "IDetailPropertyRow.h"
#include "PropertyHandle.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "KzLevelGraphDetails"

namespace
{
	const FName LevelIcon(TEXT("KzGameplay.LevelGraph.3D"));
	const FName LinksIcon(TEXT("KzGameplay.LevelGraph.2D"));
	const FName GateIcon(TEXT("ClassIcon.KzLevelGate"));

	FText AsMeters(double Units)
	{
		FNumberFormattingOptions Format;
		Format.SetMaximumFractionalDigits(1);
		return FText::AsNumber(Units / 100.0, &Format);
	}
}

void FKzLevelGraphDetails::CustomizeDetails(IDetailLayoutBuilder& Builder)
{
	const TSharedRef<IPropertyHandle> Levels = Builder.GetProperty(GET_MEMBER_NAME_CHECKED(UKzLevelGraph, Levels));
	const TSharedRef<IPropertyHandle> Connections = Builder.GetProperty(GET_MEMBER_NAME_CHECKED(UKzLevelGraph, Connections));
	Builder.HideProperty(Levels);
	Builder.HideProperty(Connections);

	const UKzLevelGraph* Graph = Model->GetGraph();
	if (!Graph)
	{
		return;
	}
	if (Model->GetSelection().Num() > 1)
	{
		AddTitle(Builder.EditCategory("Selection", LOCTEXT("Selection", "Selection")), FText::Format(LOCTEXT("Several", "{0} selected"), Model->GetSelection().Num()), FText::GetEmpty(), LinksIcon, FLinearColor::White);
		return;
	}

	const FKzLevelItem Item = Model->GetSelected();
	const auto GetLevelHandle = [&](const FKzLevelNode& Level)
	{
		return Levels->AsArray()->GetElement(Graph->Levels.IndexOfByPredicate([&Level](const FKzLevelNode& Each) { return &Each == &Level; }));
	};

	if (const FKzLevelNode* Level = Item.Type == EKzLevelItemType::Level ? Graph->FindLevel(Item.ID) : nullptr)
	{
		AddLevel(Builder, *Level, GetLevelHandle(*Level));
	}
	else if (const FKzLevelGateEntry* Gate = Item.Type == EKzLevelItemType::Gate ? Graph->FindGate(Item.ID) : nullptr)
	{
		const FKzLevelNode& GateLevel = *Graph->FindLevelOfGate(Item.ID);
		AddGate(Builder, GateLevel, *Gate, GetLevelHandle(GateLevel));
	}
	else if (const FKzLevelConnection* Connection = Item.Type == EKzLevelItemType::Connection ? Graph->FindConnection(Item.ID) : nullptr)
	{
		const int32 Index = Graph->Connections.IndexOfByPredicate([&Item](const FKzLevelConnection& Each) { return Each.ID == Item.ID; });
		AddConnection(Builder, *Connection, Connections->AsArray()->GetElement(Index));
	}
	else
	{
		AddGraph(Builder);
	}
}

void FKzLevelGraphDetails::AddGraph(IDetailLayoutBuilder& Builder)
{
	Builder.EditCategory("Graph", LOCTEXT("Graph", "Level Graph")).AddCustomRow(LOCTEXT("StartLevel", "Start Level"))
	.NameContent()
	[
		SNew(STextBlock)
		.Font(IDetailLayoutBuilder::GetDetailFont())
		.Text(LOCTEXT("StartLevel", "Start Level"))
		.ToolTipText(LOCTEXT("StartLevelTooltip", "Where a new game starts."))
	]
	.ValueContent()
	.MinDesiredWidth(250.0f)
	[
		SNew(SComboButton)
		.OnGetMenuContent(this, &FKzLevelGraphDetails::MakeStartLevelMenu)
		.ButtonContent()
		[
			SNew(STextBlock)
			.Font(IDetailLayoutBuilder::GetDetailFont())
			.Text_Lambda([Model = Model]()
			{
				const FText Name = Model->GetGraph() ? Model->Describe(FKzLevelItem::Level(Model->GetGraph()->StartLevel)) : FText::GetEmpty();
				return Name.IsEmpty() ? LOCTEXT("None", "None") : Name;
			})
		]
	];
}

TSharedRef<SWidget> FKzLevelGraphDetails::MakeStartLevelMenu() const
{
	TArray<const FKzLevelNode*> Levels;
	for (const FKzLevelNode& Level : Model->GetGraph()->Levels)
	{
		Levels.Add(&Level);
	}
	Levels.Sort([](const FKzLevelNode& A, const FKzLevelNode& B) { return A.Label < B.Label; });

	FMenuBuilder Menu(true, nullptr);
	for (const FKzLevelNode* Level : Levels)
	{
		Menu.AddMenuEntry(Level->GetPlaceName(), FText::FromString(Level->Label), FSlateIcon(TEXT("KzGameplayEditorStyle"), LevelIcon), FUIAction(FExecuteAction::CreateLambda([Model = Model, ID = Level->ID]() { Model->SetStartLevel(ID); })));
	}
	return Menu.MakeWidget();
}

void FKzLevelGraphDetails::AddLevel(IDetailLayoutBuilder& Builder, const FKzLevelNode& Level, const TSharedRef<IPropertyHandle>& Handle)
{
	const UKzLevelGraph* Graph = Model->GetGraph();
	const FGuid ID = Level.ID;
	const auto HasBounds = [Model = Model, ID]()
	{
		const FKzLevelSpot* Spot = Model->FindLevelSpot(ID);
		return Spot && Spot->Map.Bounds.IsValid;
	};
	const auto HasMap = [Model = Model, ID]()
	{
		const FKzLevelSpot* Spot = Model->FindLevelSpot(ID);
		return Spot && Spot->Map.bExists;
	};

	IDetailCategoryBuilder& Main = Builder.EditCategory("Level", LOCTEXT("Level", "Level"));
	// What is edited right below changes them without building the panel again
	const auto FindThis = [Model = Model, ID]() { return Model->GetGraph() ? Model->GetGraph()->FindLevel(ID) : nullptr; };
	AddTitle(Main,
		TAttribute<FText>::CreateLambda([Model = Model, ID]() { return Model->Describe(FKzLevelItem::Level(ID)); }),
		TAttribute<FText>::CreateLambda([FindThis]() { return FindThis() ? FText::FromString(FindThis()->GetFolder()) : FText::GetEmpty(); }),
		LevelIcon,
		TAttribute<FSlateColor>::CreateLambda([Model = Model, FindThis]() { return FindThis() ? FSlateColor(Model->GetColor(*FindThis())) : FSlateColor::UseForeground(); }));
	Main.AddProperty(Handle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzLevelNode, Label)));
	Main.AddProperty(Handle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzLevelNode, DisplayName)));
	Main.AddProperty(Handle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzLevelNode, Map)));
	AddWarning(Main, LOCTEXT("NoMap", "It has no map yet."), TAttribute<EVisibility>::CreateLambda([HasMap]() { return HasMap() ? EVisibility::Collapsed : EVisibility::Visible; }), LOCTEXT("CreateMap", "Create Map..."), [Model = Model, ID]() { KzLevelEditor::CreateMap(Model, ID); });
	Main.AddCustomRow(LOCTEXT("StartLevel", "Start Level"))
	.NameContent()
	[
		SNew(STextBlock)
		.Font(IDetailLayoutBuilder::GetDetailFont())
		.Text(LOCTEXT("StartLevel", "Start Level"))
		.ToolTipText(LOCTEXT("StartLevelTooltip", "Where a new game starts."))
	]
	.ValueContent()
	[
		SNew(SCheckBox)
		.IsChecked_Lambda([Model = Model, ID]() { return Model->GetGraph() && Model->GetGraph()->StartLevel == ID ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
		.OnCheckStateChanged_Lambda([Model = Model, ID](ECheckBoxState State) { Model->SetStartLevel(State == ECheckBoxState::Checked ? ID : FGuid()); })
	];

	IDetailCategoryBuilder& Transform = Builder.EditCategory("Transform", LOCTEXT("Transform", "Transform"));
	Transform.AddProperty(Handle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzLevelNode, Position)));
	Transform.AddProperty(Handle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzLevelNode, Size)))
	.Visibility(TAttribute<EVisibility>::CreateLambda([HasBounds]() { return HasBounds() ? EVisibility::Collapsed : EVisibility::Visible; }));
	AddText(Transform, LOCTEXT("Size", "Size"), TAttribute<FText>::CreateLambda([Model = Model, ID, HasBounds]()
	{
		const FVector Size = HasBounds() ? Model->FindLevelSpot(ID)->Map.Bounds.GetSize() : FVector::ZeroVector;
		return FText::Format(LOCTEXT("SizeValue", "{0} x {1} x {2} m, from its map"), AsMeters(Size.X), AsMeters(Size.Y), AsMeters(Size.Z));
	}))
	.Visibility(TAttribute<EVisibility>::CreateLambda([HasBounds]() { return HasBounds() ? EVisibility::Visible : EVisibility::Collapsed; }));

	IDetailCategoryBuilder& Gates = Builder.EditCategory("Gates", LOCTEXT("Gates", "Gates"));
	for (const FKzLevelGateEntry& Gate : Level.Gates)
	{
		const FKzLevelConnection* Exit = Graph->FindExit(Gate.ID);
		const FKzLevelNode* To = Exit ? Graph->FindLevelOfGate(Exit->To) : nullptr;
		const FText Extra = To ? FText::Format(LOCTEXT("LeadsTo", "\u2192 {0}"), To->GetPlaceName()) : LOCTEXT("ArrivalOnly", "arrival only");
		AddLink(Gates, FText::FromString(Gate.Name), TAttribute<FText>::CreateLambda([Model = Model, HasMap, GateID = Gate.ID, Extra]()
		{
			const FKzLevelGateSpot* Spot = Model->FindGateSpot(GateID);
			return HasMap() && Spot && !Spot->bPlaced ? FText::Format(LOCTEXT("NotPlacedExtra", "not placed  {0}"), Extra) : Extra;
		}), GateIcon, FKzLevelItem::Gate(Gate.ID));
	}
	AddButton(Gates, LOCTEXT("AddGate", "Add Gate"), [Model = Model, ID]() { Model->AddGate(ID); });

	// Only where the game also has a Checkpoint Graph
	if (const UKzCheckpointGraph* CheckpointGraph = UKzCheckpointGraph::Get())
	{
		IDetailCategoryBuilder& Checkpoints = Builder.EditCategory("Checkpoints", LOCTEXT("Checkpoints", "Checkpoints"));
		const FString Map = Level.Map.GetLongPackageName();
		bool bAny = false;
		for (const TPair<FGuid, TArray<FKzCheckpointPlacement>>& Placements : KzCheckpointEditor::FindPlacements())
		{
			const FKzCheckpointNode* Node = CheckpointGraph->FindCheckpoint(Placements.Key);
			if (Node && !Map.IsEmpty() && Placements.Value.ContainsByPredicate([&Map](const FKzCheckpointPlacement& Each) { return Each.Map == Map; }))
			{
				bAny = true;
				AddLink(Checkpoints, FText::FromString(Node->Label), FText::GetEmpty(), TEXT("ClassIcon.KzCheckpoint"), [NodeID = Placements.Key]() { KzCheckpointEditor::OpenGraph(NodeID); });
			}
		}
		if (!bAny)
		{
			AddText(Checkpoints, LOCTEXT("NonePlaced", "None placed"), FText::GetEmpty());
		}
	}
}

void FKzLevelGraphDetails::AddGate(IDetailLayoutBuilder& Builder, const FKzLevelNode& Level, const FKzLevelGateEntry& Gate, const TSharedRef<IPropertyHandle>& LevelHandle)
{
	const UKzLevelGraph* Graph = Model->GetGraph();
	const int32 Index = Level.Gates.IndexOfByPredicate([&Gate](const FKzLevelGateEntry& Each) { return Each.ID == Gate.ID; });
	const TSharedPtr<IPropertyHandle> Gates = LevelHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzLevelNode, Gates));
	const FGuid ID = Gate.ID;

	IDetailCategoryBuilder& Main = Builder.EditCategory("Gate", LOCTEXT("Gate", "Gate"));
	AddTitle(Main, TAttribute<FText>::CreateLambda([Model = Model, ID]() { return Model->Describe(FKzLevelItem::Gate(ID)); }), Level.GetPlaceName(), GateIcon, FLinearColor::White);
	if (Gates.IsValid())
	{
		Main.AddProperty(Gates->AsArray()->GetElement(Index)->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzLevelGateEntry, Name)));
	}
	AddLink(Main, Level.GetPlaceName(), LOCTEXT("ItsLevel", "its level"), LevelIcon, FKzLevelItem::Level(Level.ID));
	const FText Map = Level.Map.IsNull() ? LOCTEXT("NoMapName", "no map yet") : FText::FromString(Level.Map.GetAssetName());
	AddText(Main, LOCTEXT("PlacedIn", "Placed In"), TAttribute<FText>::CreateLambda([Model = Model, ID, Map]()
	{
		const FKzLevelGateSpot* Spot = Model->FindGateSpot(ID);
		return Spot && Spot->bPlaced ? Map : FText::Format(LOCTEXT("NotPlaced", "Not placed ({0})"), Map);
	}));

	IDetailCategoryBuilder& Exit = Builder.EditCategory("Exit", LOCTEXT("Exit", "Exit"));
	if (const FKzLevelConnection* Connection = Graph->FindExit(ID))
	{
		AddLink(Exit, Model->Describe(FKzLevelItem::Connection(Connection->ID)), Model->Describe(FKzLevelItem::Gate(Connection->To)), LinksIcon, FKzLevelItem::Connection(Connection->ID));
	}
	else
	{
		AddText(Exit, LOCTEXT("NoExit", "None: arrival only"), FText::GetEmpty());
	}

	IDetailCategoryBuilder& Entrances = Builder.EditCategory("Entrances", LOCTEXT("Entrances", "Entrances"));
	bool bAny = false;
	for (const FKzLevelConnection& Connection : Graph->Connections)
	{
		if (Connection.To == ID)
		{
			bAny = true;
			AddLink(Entrances, Model->Describe(FKzLevelItem::Connection(Connection.ID)), Model->Describe(FKzLevelItem::Gate(Connection.From)), LinksIcon, FKzLevelItem::Connection(Connection.ID));
		}
	}
	if (!bAny)
	{
		AddText(Entrances, LOCTEXT("None", "None"), FText::GetEmpty());
	}
}

void FKzLevelGraphDetails::AddConnection(IDetailLayoutBuilder& Builder, const FKzLevelConnection& Connection, const TSharedRef<IPropertyHandle>& Handle)
{
	const UKzLevelGraph* Graph = Model->GetGraph();
	const FGuid ID = Connection.ID;
	const FKzLevelNode* From = Graph->FindLevelOfGate(Connection.From);
	const FKzLevelNode* To = Graph->FindLevelOfGate(Connection.To);

	IDetailCategoryBuilder& Main = Builder.EditCategory("Connection", LOCTEXT("Connection", "Connection"));
	AddTitle(Main, Model->Describe(FKzLevelItem::Connection(ID)), FText::GetEmpty(), LinksIcon, FLinearColor::White);
	AddLink(Main, FText::Format(LOCTEXT("From", "From: {0}"), Model->Describe(FKzLevelItem::Gate(Connection.From))), From ? From->GetPlaceName() : FText::GetEmpty(), GateIcon, FKzLevelItem::Gate(Connection.From));
	AddLink(Main, FText::Format(LOCTEXT("To", "To: {0}"), Model->Describe(FKzLevelItem::Gate(Connection.To))), To ? To->GetPlaceName() : FText::GetEmpty(), GateIcon, FKzLevelItem::Gate(Connection.To));
	if (const FKzLevelConnection* Back = Graph->FindWayBack(Connection))
	{
		AddLink(Main, LOCTEXT("WayBack", "Way back"), Model->Describe(FKzLevelItem::Connection(Back->ID)), LinksIcon, FKzLevelItem::Connection(Back->ID));
	}
	else if (const FKzLevelConnection* Other = Graph->FindExit(Connection.To))
	{
		AddText(Main, LOCTEXT("WayBackName", "Way Back"), FText::Format(LOCTEXT("OtherExit", "None: that gate leads to {0}"), Model->Describe(FKzLevelItem::Gate(Other->To))));
	}
	else
	{
		AddButton(Main, LOCTEXT("AddWayBack", "Add Way Back"), [Model = Model, ID]() { Model->AddWayBack(ID); });
	}

	IDetailCategoryBuilder& Facts = Builder.EditCategory("Facts", LOCTEXT("Facts", "Facts"));
	Facts.AddProperty(Handle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzLevelConnection, RequiredFacts)));
	Facts.AddProperty(Handle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzLevelConnection, Facts)));

	const auto GetGap = [Model = Model, ID]()
	{
		const FKzLevelConnection* Each = Model->GetGraph() ? Model->GetGraph()->FindConnection(ID) : nullptr;
		return Each && Each->Transition == EKzLevelTransition::Seamless ? Model->GetGap(*Each) : 0.0;
	};
	IDetailCategoryBuilder& Transition = Builder.EditCategory("Transition", LOCTEXT("Transition", "Transition"));
	Transition.AddProperty(Handle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzLevelConnection, Transition)));
	AddWarning(Transition,
		TAttribute<FText>::CreateLambda([GetGap]() { return FText::Format(LOCTEXT("Apart", "The gates are {0} m apart. Bring them together, or pick Fade."), AsMeters(GetGap())); }),
		TAttribute<EVisibility>::CreateLambda([GetGap]() { return GetGap() > FKzLevelGraphModel::MeetDistance ? EVisibility::Visible : EVisibility::Collapsed; }),
		LOCTEXT("BringTogether", "Bring Together"), [Model = Model, ID]() { Model->BringGatesTogether(ID); });
}

void FKzLevelGraphDetails::AddTitle(IDetailCategoryBuilder& Category, const TAttribute<FText>& Title, const TAttribute<FText>& Subtitle, FName Icon, const TAttribute<FSlateColor>& Color) const
{
	Category.AddCustomRow(Title.Get())
	.WholeRowContent()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(0.0f, 6.0f, 8.0f, 6.0f)
		[
			SNew(SImage)
			.Image(FKzGameplayEditorStyle::Get().GetBrush(Icon))
			.ColorAndOpacity(Color)
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
			.Text(Title)
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(8.0f, 0.0f)
		[
			SNew(STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Italic", 9))
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
			.Text(Subtitle)
		]
	];
}

FDetailWidgetRow& FKzLevelGraphDetails::AddText(IDetailCategoryBuilder& Category, const FText& Name, const TAttribute<FText>& Text) const
{
	FDetailWidgetRow& Row = Category.AddCustomRow(Name);
	Row.NameContent()
	[
		SNew(STextBlock)
		.Font(IDetailLayoutBuilder::GetDetailFont())
		.Text(Name)
	]
	.ValueContent()
	.MinDesiredWidth(250.0f)
	[
		SNew(STextBlock)
		.Font(IDetailLayoutBuilder::GetDetailFont())
		.ColorAndOpacity(FSlateColor::UseSubduedForeground())
		.Text(Text)
	];
	return Row;
}

void FKzLevelGraphDetails::AddLink(IDetailCategoryBuilder& Category, const FText& Text, const TAttribute<FText>& Extra, FName Icon, TFunction<void()> OnClicked) const
{
	Category.AddCustomRow(Text)
	.WholeRowContent()
	.HAlign(HAlign_Fill)
	[
		SNew(SButton)
		.ButtonStyle(FAppStyle::Get(), "SimpleButton")
		.ContentPadding(FMargin(0.0f, 2.0f))
		.OnClicked_Lambda([OnClicked = MoveTemp(OnClicked)]()
		{
			OnClicked();
			return FReply::Handled();
		})
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 8.0f, 0.0f)
			[
				SNew(SImage)
				.Image(FKzGameplayEditorStyle::Get().GetBrush(Icon))
				.ColorAndOpacity(FSlateColor::UseForeground())
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Font(IDetailLayoutBuilder::GetDetailFont())
				.Text(Text)
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(8.0f, 0.0f)
			[
				SNew(STextBlock)
				.Font(IDetailLayoutBuilder::GetDetailFont())
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				.Text(Extra)
			]
		]
	];
}

void FKzLevelGraphDetails::AddLink(IDetailCategoryBuilder& Category, const FText& Text, const TAttribute<FText>& Extra, FName Icon, const FKzLevelItem& Item) const
{
	AddLink(Category, Text, Extra, Icon, [Model = Model, Item]() { Model->Select(Item); });
}

void FKzLevelGraphDetails::AddButton(IDetailCategoryBuilder& Category, const FText& Text, TFunction<void()> OnClicked) const
{
	Category.AddCustomRow(Text)
	.WholeRowContent()
	.HAlign(HAlign_Left)
	[
		SNew(SButton)
		.Text(Text)
		.OnClicked_Lambda([OnClicked = MoveTemp(OnClicked)]()
		{
			OnClicked();
			return FReply::Handled();
		})
	];
}

void FKzLevelGraphDetails::AddWarning(IDetailCategoryBuilder& Category, const TAttribute<FText>& Text, const TAttribute<EVisibility>& Visibility, const FText& Fix, TFunction<void()> OnFix) const
{
	Category.AddCustomRow(LOCTEXT("Warning", "Warning"))
	.Visibility(Visibility)
	.WholeRowContent()
	.HAlign(HAlign_Fill)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(0.0f, 6.0f, 8.0f, 6.0f)
		[
			SNew(SImage)
			.Image(FAppStyle::GetBrush("Icons.WarningWithColor"))
		]
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Font(IDetailLayoutBuilder::GetDetailFont())
			.AutoWrapText(true)
			.Text(Text)
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(8.0f, 0.0f)
		[
			SNew(SButton)
			.Visibility(OnFix ? EVisibility::Visible : EVisibility::Collapsed)
			.Text(Fix)
			.OnClicked_Lambda([OnFix = MoveTemp(OnFix)]()
			{
				OnFix();
				return FReply::Handled();
			})
		]
	];
}

#undef LOCTEXT_NAMESPACE