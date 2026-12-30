// Copyright 2026 kirzo

#include "Levels/KzLevelGraphEditor.h"
#include "Levels/KzLevelEditor.h"
#include "Levels/KzLevelGate.h"
#include "Levels/KzLevelGraph.h"
#include "Levels/KzLevelGraphDetails.h"
#include "Levels/SKzLevelGraphTree.h"
#include "Levels/SKzLevelGraphView.h"
#include "Validation/KzAssetValidationUtils.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/Commands/GenericCommands.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "IDetailsView.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "Styling/AppStyle.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SSegmentedControl.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SKzValidationPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "KzLevelGraphEditor"

const FName FKzLevelGraphEditor::AppId(TEXT("KzLevelGraphEditor"));

namespace KzLevelGraphTabs
{
	const FName View(TEXT("KzLevelGraphEditor_View"));
	const FName Levels(TEXT("KzLevelGraphEditor_Levels"));
	const FName Details(TEXT("KzLevelGraphEditor_Details"));
	const FName Validation(TEXT("KzLevelGraphEditor_Validation"));

	FText GetCameraName(EKzLevelGraphCamera Camera)
	{
		switch (Camera)
		{
		case EKzLevelGraphCamera::Top:
			return LOCTEXT("Top", "Top");
		case EKzLevelGraphCamera::Front:
			return LOCTEXT("Front", "Front");
		case EKzLevelGraphCamera::Right:
			return LOCTEXT("Right", "Right");
		default:
			return LOCTEXT("Perspective", "Perspective");
		}
	}
}

FKzLevelGraphEditorCommands::FKzLevelGraphEditorCommands()
	: TCommands<FKzLevelGraphEditorCommands>(TEXT("KzLevelGraphEditor"), LOCTEXT("CommandsContext", "Level Graph Editor"), NAME_None, FAppStyle::GetAppStyleSetName())
{
}

void FKzLevelGraphEditorCommands::RegisterCommands()
{
	UI_COMMAND(Validate, "Validate", "Looks for levels without a map, gates that aren't placed or don't meet, and levels nobody can get to.", EUserInterfaceActionType::Button, FInputChord(EKeys::F7));
	UI_COMMAND(Find, "Find", "Searches the levels, their gates and their facts.", EUserInterfaceActionType::Button, FInputChord(EModifierKey::Control, EKeys::F));
	UI_COMMAND(FrameSelection, "Frame", "Brings what is selected into view.", EUserInterfaceActionType::Button, FInputChord(EKeys::F));
	UI_COMMAND(FrameAll, "Frame All", "Brings every level into view.", EUserInterfaceActionType::Button, FInputChord(EKeys::Home));
}

void FKzLevelGraphEditor::CreateEditor(const EToolkitMode::Type Mode, const TSharedPtr<IToolkitHost>& Host, const TArray<UObject*>& Objects)
{
	for (UObject* Object : Objects)
	{
		if (UKzLevelGraph* Graph = Cast<UKzLevelGraph>(Object))
		{
			MakeShared<FKzLevelGraphEditor>()->Initialize(Mode, Host, Graph);
		}
	}
}

FKzLevelGraphEditor::~FKzLevelGraphEditor()
{
	FTSTicker::GetCoreTicker().RemoveTicker(MapsTicker);
	FCoreUObjectDelegates::OnObjectPropertyChanged.RemoveAll(this);
	FEditorDelegates::OnMapOpened.RemoveAll(this);
	if (GEngine)
	{
		GEngine->OnActorMoved().RemoveAll(this);
		GEngine->OnLevelActorAdded().RemoveAll(this);
		GEngine->OnLevelActorDeleted().RemoveAll(this);
	}
	if (IAssetRegistry* Registry = IAssetRegistry::Get())
	{
		Registry->OnAssetUpdated().RemoveAll(this);
		Registry->OnAssetRemoved().RemoveAll(this);
	}
}

void FKzLevelGraphEditor::Initialize(const EToolkitMode::Type Mode, const TSharedPtr<IToolkitHost>& Host, UKzLevelGraph* Graph)
{
	Model = MakeShared<FKzLevelGraphModel>(Graph);
	Model->OnChanged.AddSP(this, &FKzLevelGraphEditor::OnModelChanged);
	Model->OnSelectionChanged.AddSPLambda(this, [this]() { DetailsView->ForceRefresh(); });

	FDetailsViewArgs DetailsArgs;
	DetailsArgs.NameAreaSettings = FDetailsViewArgs::HideNameArea;
	DetailsArgs.bHideSelectionTip = true;
	DetailsView = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor").CreateDetailView(DetailsArgs);
	DetailsView->RegisterInstancedCustomPropertyLayout(UKzLevelGraph::StaticClass(), FOnGetDetailCustomizationInstance::CreateLambda([Model = Model.ToSharedRef()]() -> TSharedRef<IDetailCustomization>
	{
		return MakeShared<FKzLevelGraphDetails>(Model);
	}));
	DetailsView->OnFinishedChangingProperties().AddSP(this, &FKzLevelGraphEditor::OnDetailsChanged);
	DetailsView->SetObject(Graph);

	Tree = SNew(SKzLevelGraphTree, Model.ToSharedRef())
		.OnItemActivated(this, &FKzLevelGraphEditor::JumpTo)
		.OnContextMenuOpening_Lambda([this]() -> TSharedPtr<SWidget> { return MakeMenu(Model->GetSelected(), FVector::ZeroVector); });
	View = SNew(SKzLevelGraphView, Model.ToSharedRef())
		.OnItemActivated(this, &FKzLevelGraphEditor::OpenItem)
		.OnMakeMenu(this, &FKzLevelGraphEditor::MakeMenu);
	ViewPanel = MakeView();
	ValidationPanel = SNew(SKzValidationPanel)
		.OnIssueActivated(this, &FKzLevelGraphEditor::OnIssueActivated)
		.OnRunValidation_Lambda([this]() { return FKzAssetValidationUtils::RunValidation(Model->GetGraph()); });

	FCoreUObjectDelegates::OnObjectPropertyChanged.AddSP(this, &FKzLevelGraphEditor::OnObjectChanged);
	FEditorDelegates::OnMapOpened.AddSPLambda(this, [this](const FString&, bool) { RequestMaps(); });
	GEngine->OnActorMoved().AddSP(this, &FKzLevelGraphEditor::OnActorChanged);
	GEngine->OnLevelActorAdded().AddSP(this, &FKzLevelGraphEditor::OnActorChanged);
	GEngine->OnLevelActorDeleted().AddSP(this, &FKzLevelGraphEditor::OnActorChanged);
	const auto OnAssetChanged = [this](const FAssetData& Asset)
	{
		if (Asset.AssetClassPath == UWorld::StaticClass()->GetClassPathName())
		{
			RequestMaps();
		}
	};
	IAssetRegistry::GetChecked().OnAssetUpdated().AddSPLambda(this, OnAssetChanged);
	IAssetRegistry::GetChecked().OnAssetRemoved().AddSPLambda(this, OnAssetChanged);

	BindCommands();
	const TSharedRef<FExtender> ToolbarExtender = MakeShared<FExtender>();
	ToolbarExtender->AddToolBarExtension("Asset", EExtensionHook::After, GetToolkitCommands(), FToolBarExtensionDelegate::CreateSP(this, &FKzLevelGraphEditor::FillToolbar));
	AddToolbarExtender(ToolbarExtender);

	const TSharedRef<FTabManager::FLayout> Layout = FTabManager::NewLayout("KzLevelGraphEditor_Layout_v1")
	->AddArea
	(
		FTabManager::NewPrimaryArea()
		->SetOrientation(Orient_Horizontal)
		->Split
		(
			FTabManager::NewStack()
			->SetSizeCoefficient(0.15f)
			->AddTab(KzLevelGraphTabs::Levels, ETabState::OpenedTab)
		)
		->Split
		(
			FTabManager::NewSplitter()
			->SetOrientation(Orient_Vertical)
			->SetSizeCoefficient(0.65f)
			->Split
			(
				FTabManager::NewStack()
				->SetSizeCoefficient(0.78f)
				->AddTab(KzLevelGraphTabs::View, ETabState::OpenedTab)
				->SetHideTabWell(true)
			)
			->Split
			(
				FTabManager::NewStack()
				->SetSizeCoefficient(0.22f)
				->AddTab(KzLevelGraphTabs::Validation, ETabState::ClosedTab)
			)
		)
		->Split
		(
			FTabManager::NewStack()
			->SetSizeCoefficient(0.2f)
			->AddTab(KzLevelGraphTabs::Details, ETabState::OpenedTab)
		)
	);
	InitAssetEditor(Mode, Host, AppId, Layout, true, true, Graph);
}

void FKzLevelGraphEditor::BindCommands()
{
	const TSharedRef<FUICommandList>& Commands = GetToolkitCommands();
	const FGenericCommands& Generic = FGenericCommands::Get();
	const FKzLevelGraphEditorCommands& Own = FKzLevelGraphEditorCommands::Get();

	Commands->MapAction(Generic.Delete, FExecuteAction::CreateSP(Model.ToSharedRef(), &FKzLevelGraphModel::DeleteSelection), FCanExecuteAction::CreateSPLambda(this, [this]() { return !Model->GetSelection().IsEmpty(); }));
	Commands->MapAction(Generic.Duplicate, FExecuteAction::CreateSP(Model.ToSharedRef(), &FKzLevelGraphModel::DuplicateSelection), FCanExecuteAction::CreateSPLambda(this, [this]()
	{
		return Model->GetSelection().ContainsByPredicate([](const FKzLevelItem& Item) { return Item.Type == EKzLevelItemType::Level; });
	}));
	Commands->MapAction(Own.Validate, FExecuteAction::CreateSP(this, &FKzLevelGraphEditor::Validate));
	Commands->MapAction(Own.Find, FExecuteAction::CreateSPLambda(this, [this]()
	{
		TabManager->TryInvokeTab(KzLevelGraphTabs::Levels);
		Tree->FocusSearch();
	}));
	Commands->MapAction(Own.FrameSelection, FExecuteAction::CreateSP(View.ToSharedRef(), &SKzLevelGraphView::FrameSelection));
	Commands->MapAction(Own.FrameAll, FExecuteAction::CreateSP(View.ToSharedRef(), &SKzLevelGraphView::FrameAll));
}

void FKzLevelGraphEditor::FillToolbar(FToolBarBuilder& ToolbarBuilder)
{
	ToolbarBuilder.BeginSection("Validate");
	ToolbarBuilder.AddToolBarButton(FKzLevelGraphEditorCommands::Get().Validate, NAME_None, TAttribute<FText>(), TAttribute<FText>(), FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.SuccessWithColor"));
	ToolbarBuilder.EndSection();

	ToolbarBuilder.BeginSection("Mode");
	ToolbarBuilder.AddWidget(
		SNew(SSegmentedControl<EKzLevelGraphMode>)
		.Value_Lambda([this]() { return View->GetMode(); })
		.OnValueChanged_Lambda([this](EKzLevelGraphMode Mode) { View->SetMode(Mode); })
		+ SSegmentedControl<EKzLevelGraphMode>::Slot(EKzLevelGraphMode::Space)
		.Icon(FSlateIcon(TEXT("KzGameplayEditorStyle"), TEXT("KzGameplay.LevelGraph.3D")).GetIcon())
		.Text(LOCTEXT("Mode3D", "3D"))
		.ToolTip(LOCTEXT("Mode3DTooltip", "Every level where it is in the world"))
		+ SSegmentedControl<EKzLevelGraphMode>::Slot(EKzLevelGraphMode::Links)
		.Icon(FSlateIcon(TEXT("KzGameplayEditorStyle"), TEXT("KzGameplay.LevelGraph.2D")).GetIcon())
		.Text(LOCTEXT("Mode2D", "2D"))
		.ToolTip(LOCTEXT("Mode2DTooltip", "What leads to what, laid out by itself. Moving a level here changes nothing.")));
	ToolbarBuilder.EndSection();
}

TSharedRef<SWidget> FKzLevelGraphEditor::MakeView()
{
	const auto MakeToggle = [](const FText& Text, const FText& Tooltip, FName Icon, TFunction<bool()> Get, TFunction<void(bool)> Set)
	{
		return SNew(SCheckBox)
			.Style(FAppStyle::Get(), "ToggleButtonCheckbox")
			.Padding(FMargin(8.0f, 4.0f))
			.ToolTipText(Tooltip)
			.IsChecked_Lambda([Get]() { return Get() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([Set](ECheckBoxState State) { Set(State == ECheckBoxState::Checked); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.0f, 0.0f, 6.0f, 0.0f)
				[
					SNew(SImage)
					.Image(FSlateIcon(Icon == NAME_None ? FAppStyle::GetAppStyleSetName() : FName(TEXT("KzGameplayEditorStyle")), Icon == NAME_None ? FName(TEXT("EditorViewport.LocationGridSnap")) : Icon).GetIcon())
					.DesiredSizeOverride(FVector2D(16.0, 16.0))
					.ColorAndOpacity(FSlateColor::UseForeground())
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(Text)
				]
			];
	};
	const TAttribute<EVisibility> Only3D = TAttribute<EVisibility>::CreateSPLambda(this, [this]() { return View->GetMode() == EKzLevelGraphMode::Space ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; });

	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			View.ToSharedRef()
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Bottom)
		.Padding(20.0f)
		[
			SNew(STextBlock)
			.Visibility(EVisibility::HitTestInvisible)
			.TextStyle(FAppStyle::Get(), "Graph.CornerText")
			.Text(LOCTEXT("Watermark", "LEVEL GRAPH"))
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(8.0f)
		[
			SNew(SHorizontalBox)
			.Visibility(Only3D)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				MakeToggle(LOCTEXT("SnapGrid", "1 m"), LOCTEXT("SnapGridTooltip", "Levels move by whole meters"), NAME_None, [this]() { return View->IsSnappingGrid(); }, [this](bool bSnap) { View->SetSnappingGrid(bSnap); })
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				MakeToggle(LOCTEXT("SnapGates", "Snap gates"), LOCTEXT("SnapGatesTooltip", "A level dragged near makes the gates of its seamless connections meet"), TEXT("ClassIcon.KzLevelGate"), [this]() { return View->IsSnappingGates(); }, [this](bool bSnap) { View->SetSnappingGates(bSnap); })
			]
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Top)
		.Padding(8.0f)
		[
			SNew(SComboButton)
			.Visibility_Lambda([this]() { return View->GetMode() == EKzLevelGraphMode::Space ? EVisibility::Visible : EVisibility::Collapsed; })
			.OnGetMenuContent(this, &FKzLevelGraphEditor::MakeCameraMenu)
			.ButtonContent()
			[
				SNew(STextBlock)
				.Text_Lambda([this]() { return KzLevelGraphTabs::GetCameraName(View->GetCamera()); })
			]
		];
}

TSharedRef<SWidget> FKzLevelGraphEditor::MakeCameraMenu()
{
	FMenuBuilder Menu(true, nullptr);
	for (const EKzLevelGraphCamera Camera : { EKzLevelGraphCamera::Perspective, EKzLevelGraphCamera::Top, EKzLevelGraphCamera::Front, EKzLevelGraphCamera::Right })
	{
		const FUIAction Action(FExecuteAction::CreateSP(View.ToSharedRef(), &SKzLevelGraphView::SetCamera, Camera), FCanExecuteAction(), FIsActionChecked::CreateSPLambda(this, [this, Camera]() { return View->GetCamera() == Camera; }));
		Menu.AddMenuEntry(KzLevelGraphTabs::GetCameraName(Camera), FText::GetEmpty(), FSlateIcon(), Action, NAME_None, EUserInterfaceActionType::RadioButton);
	}
	return Menu.MakeWidget();
}

TSharedRef<SWidget> FKzLevelGraphEditor::MakeMenu(const FKzLevelItem& Item, const FVector& Location)
{
	const FGenericCommands& Generic = FGenericCommands::Get();
	const FKzLevelGraphEditorCommands& Own = FKzLevelGraphEditorCommands::Get();
	const UKzLevelGraph* Graph = Model->GetGraph();
	const FGuid ID = Item.ID;
	const FKzLevelSpot* Spot = Model->FindLevelSpot(ID);
	const FKzLevelGateSpot* GateSpot = Model->FindGateSpot(ID);

	FMenuBuilder Menu(true, GetToolkitCommands());
	const auto Add = [this, &Menu](const FText& Text, const FText& Tooltip, TFunction<void()> Do, bool bEnabled = true)
	{
		Menu.AddMenuEntry(Text, Tooltip, FSlateIcon(), FUIAction(FExecuteAction::CreateSPLambda(this, MoveTemp(Do)), FCanExecuteAction::CreateLambda([bEnabled]() { return bEnabled; })));
	};

	if (Item.Type == EKzLevelItemType::Level)
	{
		Menu.BeginSection(NAME_None, LOCTEXT("LevelSection", "Level"));
		if (Spot && Spot->Map.bExists)
		{
			Add(LOCTEXT("OpenMap", "Open Map"), LOCTEXT("OpenMapTooltip", "Opens its map in the level editor. So does a double click."), [this, Item]() { OpenItem(Item); });
			Add(LOCTEXT("PlayLevel", "Play From Here"), LOCTEXT("PlayLevelTooltip", "Plays the game from this level. So does Play in its map."), [ID]() { KzLevelEditor::PlayFrom(ID); }, KzLevelEditor::CanPlay(Graph));
		}
		else
		{
			Add(LOCTEXT("CreateMap", "Create Map..."), LOCTEXT("CreateMapTooltip", "Makes its map and opens it, with a floor as big as the level and its gates in place."), [this, ID]() { KzLevelEditor::CreateMap(Model.ToSharedRef(), ID); });
		}
		Add(LOCTEXT("AddGate", "Add Gate"), LOCTEXT("AddGateTooltip", "Adds a gate that leads nowhere yet: drag it to another level to connect them."), [this, ID]() { Model->AddGate(ID); });
		Add(LOCTEXT("SetStart", "Set as Start Level"), LOCTEXT("SetStartTooltip", "A new game starts in it."), [this, ID]() { Model->SetStartLevel(ID); }, Graph && Graph->StartLevel != ID);
		Menu.AddMenuEntry(Own.FrameSelection);
		Menu.AddMenuEntry(Generic.Duplicate);
		Menu.AddMenuEntry(Generic.Delete);
	}
	else if (Item.Type == EKzLevelItemType::Connection)
	{
		const FKzLevelConnection* Connection = Graph ? Graph->FindConnection(ID) : nullptr;
		Menu.BeginSection(NAME_None, LOCTEXT("ConnectionSection", "Connection"));
		Add(LOCTEXT("AddWayBack", "Add Way Back"), LOCTEXT("AddWayBackTooltip", "Connects the same two gates the other way round."), [this, ID]() { Model->AddWayBack(ID); }, Connection && !Graph->FindExit(Connection->To));
		Add(LOCTEXT("BringTogether", "Bring Gates Together"), LOCTEXT("BringTogetherTooltip", "Moves the level it leads to until the two gates meet."), [this, ID]() { Model->BringGatesTogether(ID); }, Connection && Model->GetGap(*Connection) > 1.0);
		Menu.AddMenuEntry(Own.FrameSelection);
		Menu.AddMenuEntry(Generic.Delete);
	}
	else if (Item.Type == EKzLevelItemType::Gate)
	{
		Menu.BeginSection(NAME_None, LOCTEXT("GateSection", "Gate"));
		Add(LOCTEXT("GoToActor", "Go To Actor"), LOCTEXT("GoToActorTooltip", "Opens its level's map and selects its actor. So does a double click."), [this, Item]() { OpenItem(Item); });
		Add(LOCTEXT("PlayGate", "Play From Here"), LOCTEXT("PlayGateTooltip", "Plays the game from this gate, as if they had just come in by it."), [ID]() { KzLevelEditor::PlayFrom(ID); }, KzLevelEditor::CanPlay(Graph) && GateSpot && GateSpot->bPlaced);
		Menu.AddMenuEntry(Own.FrameSelection);
		Menu.AddMenuEntry(Generic.Delete);
	}
	else
	{
		Menu.BeginSection(NAME_None, LOCTEXT("GraphSection", "Graph"));
		Add(LOCTEXT("AddLevel", "Add Level"), LOCTEXT("AddLevelTooltip", "Adds a level without a map yet."), [this, Location]() { Model->AddLevel(Location); });
		Menu.AddMenuEntry(Own.FrameAll);
	}
	Menu.EndSection();
	return Menu.MakeWidget();
}

void FKzLevelGraphEditor::JumpTo(const FKzLevelItem& Item)
{
	TabManager->TryInvokeTab(KzLevelGraphTabs::View);
	Model->Select(Item);
	View->FrameSelection();
}

void FKzLevelGraphEditor::OpenItem(const FKzLevelItem& Item)
{
	const UKzLevelGraph* Graph = Model->GetGraph();
	const bool bGate = Item.Type == EKzLevelItemType::Gate;
	const FKzLevelNode* Level = !Graph ? nullptr : bGate ? Graph->FindLevelOfGate(Item.ID) : Graph->FindLevel(Item.ID);
	if (Level)
	{
		// A copy: opening a map can save and reload what this points at
		const FKzLevelNode Copy = *Level;
		KzLevelEditor::OpenMap(Copy, bGate ? Item.ID : FGuid());
	}
	else
	{
		View->FrameSelection();
	}
}

void FKzLevelGraphEditor::Validate()
{
	TabManager->TryInvokeTab(KzLevelGraphTabs::Validation);
	ValidationPanel->RefreshIssues();
}

void FKzLevelGraphEditor::OnIssueActivated(const FKzValidationIssue& Issue)
{
	const UKzLevelGraph* Graph = Model->GetGraph();
	if (Graph && Graph->FindLevel(Issue.ContextId))
	{
		JumpTo(FKzLevelItem::Level(Issue.ContextId));
	}
	else if (Graph && Graph->FindGate(Issue.ContextId))
	{
		JumpTo(FKzLevelItem::Gate(Issue.ContextId));
	}
	else if (Graph && Graph->FindConnection(Issue.ContextId))
	{
		JumpTo(FKzLevelItem::Connection(Issue.ContextId));
	}
}

void FKzLevelGraphEditor::OnModelChanged(bool bStructure)
{
	if (bStructure && !bChangingDetails)
	{
		DetailsView->ForceRefresh();
	}
}

void FKzLevelGraphEditor::OnDetailsChanged(const FPropertyChangedEvent& Event)
{
	TGuardValue<bool> Guard(bChangingDetails, true);
	Model->NotifyChanged(Event.ChangeType != EPropertyChangeType::Interactive);
}

void FKzLevelGraphEditor::RequestMaps()
{
	if (!MapsTicker.IsValid())
	{
		MapsTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateSPLambda(this, [this](float)
		{
			MapsTicker.Reset();
			Model->NotifyChanged(true);
			return false;
		}));
	}
}

void FKzLevelGraphEditor::OnActorChanged(AActor* Actor)
{
	if (Cast<AKzLevelGate>(Actor))
	{
		RequestMaps();
	}
}

void FKzLevelGraphEditor::OnObjectChanged(UObject* Object, FPropertyChangedEvent& Event)
{
	OnActorChanged(Cast<AActor>(Object));
}

FName FKzLevelGraphEditor::GetToolkitFName() const
{
	return AppId;
}

FText FKzLevelGraphEditor::GetBaseToolkitName() const
{
	return LOCTEXT("AppLabel", "Level Graph Editor");
}

FString FKzLevelGraphEditor::GetWorldCentricTabPrefix() const
{
	return LOCTEXT("WorldCentricTabPrefix", "Level Graph ").ToString();
}

FLinearColor FKzLevelGraphEditor::GetWorldCentricTabColorScale() const
{
	return FLinearColor::White;
}

void FKzLevelGraphEditor::RegisterTabSpawners(const TSharedRef<FTabManager>& InTabManager)
{
	FAssetEditorToolkit::RegisterTabSpawners(InTabManager);

	const TSharedRef<FWorkspaceItem> Category = InTabManager->AddLocalWorkspaceMenuCategory(LOCTEXT("WorkspaceMenu", "Level Graph Editor"));
	const auto Register = [this, &InTabManager, &Category](FName Id, const FText& Label, const FSlateIcon& Icon, TFunction<TSharedRef<SWidget>()> GetContent)
	{
		InTabManager->RegisterTabSpawner(Id, FOnSpawnTab::CreateSPLambda(this, [Label, GetContent = MoveTemp(GetContent)](const FSpawnTabArgs&)
		{
			return SNew(SDockTab).Label(Label)[GetContent()];
		})).SetDisplayName(Label).SetIcon(Icon).SetGroup(Category);
	};
	Register(KzLevelGraphTabs::View, LOCTEXT("ViewTab", "Graph"), FSlateIcon(TEXT("KzGameplayEditorStyle"), TEXT("KzGameplay.LevelGraph.3D")), [this]() { return ViewPanel.ToSharedRef(); });
	Register(KzLevelGraphTabs::Levels, LOCTEXT("LevelsTab", "Levels"), FSlateIcon(TEXT("KzGameplayEditorStyle"), TEXT("ClassIcon.KzLevelGraph")), [this]() -> TSharedRef<SWidget> { return Tree.ToSharedRef(); });
	Register(KzLevelGraphTabs::Details, LOCTEXT("DetailsTab", "Details"), FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Details"), [this]() -> TSharedRef<SWidget> { return DetailsView.ToSharedRef(); });
	Register(KzLevelGraphTabs::Validation, LOCTEXT("ValidationTab", "Validation"), FSlateIcon(FAppStyle::GetAppStyleSetName(), "Kismet.Tabs.CompilerResults"), [this]() -> TSharedRef<SWidget> { return ValidationPanel.ToSharedRef(); });
}

void FKzLevelGraphEditor::UnregisterTabSpawners(const TSharedRef<FTabManager>& InTabManager)
{
	FAssetEditorToolkit::UnregisterTabSpawners(InTabManager);
	InTabManager->UnregisterTabSpawner(KzLevelGraphTabs::View);
	InTabManager->UnregisterTabSpawner(KzLevelGraphTabs::Levels);
	InTabManager->UnregisterTabSpawner(KzLevelGraphTabs::Details);
	InTabManager->UnregisterTabSpawner(KzLevelGraphTabs::Validation);
}

void FKzLevelGraphEditor::PostUndo(bool bSuccess)
{
	Model->NotifyChanged(true);
}

void FKzLevelGraphEditor::PostRedo(bool bSuccess)
{
	PostUndo(bSuccess);
}

#undef LOCTEXT_NAMESPACE