// Copyright 2026 kirzo

#include "Checkpoint/KzCheckpointEditor.h"
#include "Checkpoint/KzCheckpoint.h"
#include "Checkpoint/KzCheckpointGraph.h"
#include "Checkpoint/KzCheckpointSettings.h"

#include "AssetRegistry/IAssetRegistry.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Framework/Notifications/NotificationManager.h"
#include "KzEdGraphNode.h"
#include "KzGraphEditorUtils.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "PropertyCustomizationHelpers.h"
#include "SourceControlHelpers.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "ToolMenus.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "WorldPartition/WorldPartition.h"

#define LOCTEXT_NAMESPACE "KzCheckpointEditor"

namespace
{
	constexpr float NodeWidth = 224.0f;
	const FName ToolbarName(TEXT("LevelEditor.LevelEditorToolBar.User"));
	const FName OwnerName(TEXT("KzCheckpointEditor"));

	UWorld* GetEditorWorld()
	{
		return GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	}

	AKzCheckpoint* FindLoaded(UWorld* World, const FGuid& ID)
	{
		if (World)
		{
			for (TActorIterator<AKzCheckpoint> It(World); It; ++It)
			{
				if (It->GetCheckpointID() == ID)
				{
					return *It;
				}
			}
		}
		return nullptr;
	}

	/** Each body of a redraw asks: one search per frame serves them all. */
	const TMap<FGuid, TArray<FKzCheckpointPlacement>>& GetPlacements()
	{
		static TMap<FGuid, TArray<FKzCheckpointPlacement>> Placements;
		static uint64 Frame = MAX_uint64;
		if (Frame != GFrameCounter)
		{
			Placements = KzCheckpointEditor::FindPlacements();
			Frame = GFrameCounter;
		}
		return Placements;
	}

	void Notify(const FText& Text)
	{
		FNotificationInfo Info(Text);
		Info.ExpireDuration = 5.0f;
		FSlateNotificationManager::Get().AddNotification(Info);
	}

	TSharedPtr<SWidget> MakeBody(const UKzEdGraphNode& Node)
	{
		const FKzCheckpointNode* Checkpoint = Node.Node.GetPtr<FKzCheckpointNode>();
		if (!Checkpoint)
		{
			return nullptr;
		}

		const FSlateFontInfo Font = FAppStyle::GetFontStyle(TEXT("SmallFont"));
		const FSlateFontInfo Italic = FCoreStyle::GetDefaultFontStyle(TEXT("Italic"), 8);
		const FLinearColor Muted(0.45f, 0.45f, 0.45f);

		TSharedRef<SVerticalBox> Facts = SNew(SVerticalBox);
		TArray<FGameplayTag> Tags;
		Checkpoint->Facts.GetKeys(Tags);
		Tags.Sort([](const FGameplayTag& A, const FGameplayTag& B) { return A.ToString() < B.ToString(); });
		for (const FGameplayTag& Tag : Tags)
		{
			const int32 Count = Checkpoint->Facts[Tag];
			const FString Text = Count == 1 ? Tag.ToString() : FString::Printf(TEXT("%s = %d"), *Tag.ToString(), Count);
			Facts->AddSlot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.0f, 0.0f, 5.0f, 0.0f)
				[
					SNew(STextBlock)
					.Font(Font)
					.Text(INVTEXT("\u25CF"))
					.ColorAndOpacity(FLinearColor::FromSRGBColor(FColor(79, 163, 165)))
				]
				+ SHorizontalBox::Slot()
				[
					SNew(STextBlock)
					.Font(Font)
					.Text(FText::FromString(Text))
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
			];
		}
		if (Tags.IsEmpty())
		{
			Facts->AddSlot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Font(Italic)
				.Text(LOCTEXT("NoFacts", "No facts"))
				.ColorAndOpacity(Muted)
			];
		}

		const TArray<FKzCheckpointPlacement>* Placed = GetPlacements().Find(Node.NodeGuid);
		FText Where = LOCTEXT("NotPlaced", "Not placed");
		bool bProblem = true;
		if (Placed && Placed->Num() == 1)
		{
			Where = FText::FromString(FPackageName::GetShortName((*Placed)[0].Map));
			bProblem = false;
		}
		else if (Placed && Placed->Num() > 1)
		{
			Where = FText::Format(LOCTEXT("PlacedMany", "Placed {0} times"), Placed->Num());
		}

		return SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(8.0f, 5.0f)
			[
				Facts
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SSeparator)
				.Thickness(1.0f)
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(8.0f, 3.0f, 8.0f, 4.0f)
			[
				SNew(STextBlock)
				.Font(bProblem ? Italic : Font)
				.Text(Where)
				.ColorAndOpacity(bProblem ? FLinearColor::FromSRGBColor(FColor(199, 107, 91)) : Muted)
			];
	}

	/** Opens the map the checkpoint is placed in, asking to save first, and selects its actor. */
	void OpenPlacement(const UKzEdGraphNode& Node)
	{
		const TMap<FGuid, TArray<FKzCheckpointPlacement>> Placements = KzCheckpointEditor::FindPlacements();
		const TArray<FKzCheckpointPlacement>* Placed = Placements.Find(Node.NodeGuid);
		if (!Placed || Placed->IsEmpty())
		{
			Notify(LOCTEXT("NowhereToOpen", "This checkpoint isn't placed in the map open, nor in any saved with one file per actor."));
			return;
		}

		const FKzCheckpointPlacement& Placement = (*Placed)[0];
		UWorld* World = GetEditorWorld();
		if (!World || World->GetPackage()->GetName() != Placement.Map)
		{
			if (!FEditorFileUtils::SaveDirtyPackages(true, true, false))
			{
				return;
			}
			FEditorFileUtils::LoadMap(FPackageName::LongPackageNameToFilename(Placement.Map, FPackageName::GetMapPackageExtension()));
			World = GetEditorWorld();
		}

		AKzCheckpoint* Actor = FindLoaded(World, Node.NodeGuid);
		UWorldPartition* Partition = World ? World->GetWorldPartition() : nullptr;
		if (!Actor && Partition && Placement.Actor.IsValid())
		{
			Partition->PinActors({ Placement.Actor });
			Actor = FindLoaded(World, Node.NodeGuid);
		}
		if (Actor)
		{
			GEditor->SelectNone(false, true);
			GEditor->SelectActor(Actor, true, true);
			GEditor->MoveViewportCamerasToActor(*Actor, false);
		}
	}

	/** Sets the game's graph and saves it to the project config, checking the file out if it has to. */
	void SetGraph(const FAssetData& Asset)
	{
		UKzCheckpointSettings* Settings = GetMutableDefault<UKzCheckpointSettings>();
		Settings->Graph = TSoftObjectPtr<UKzCheckpointGraph>(Asset.GetSoftObjectPath());

		const FString ConfigFile = Settings->GetDefaultConfigFilename();
		if (IFileManager::Get().IsReadOnly(*ConfigFile))
		{
			USourceControlHelpers::CheckOutOrAddFile(ConfigFile);
		}
		if (!Settings->TryUpdateDefaultConfigFile())
		{
			Notify(FText::Format(LOCTEXT("ConfigReadOnly", "{0} is read-only: the Checkpoint Graph is set until the editor closes. Check it out and pick it again to keep it."), FText::FromString(FPaths::GetCleanFilename(ConfigFile))));
		}
	}

	TSharedRef<SWidget> MakeGraphMenu()
	{
		FMenuBuilder MenuBuilder(true, nullptr);
		MenuBuilder.BeginSection(NAME_None, LOCTEXT("GraphSection", "Checkpoint Graph"));
		MenuBuilder.AddWidget(
			SNew(SBox)
			.WidthOverride(300.0f)
			.Padding(8.0f, 2.0f)
			[
				SNew(SObjectPropertyEntryBox)
				.AllowedClass(UKzCheckpointGraph::StaticClass())
				.ObjectPath_Lambda([]() { return UKzCheckpointSettings::Get()->Graph.ToSoftObjectPath().ToString(); })
				.OnObjectChanged_Static(&SetGraph)
				.DisplayThumbnail(false)
			],
			FText::GetEmpty());
		MenuBuilder.EndSection();
		return MenuBuilder.MakeWidget();
	}

	void RegisterToolbar()
	{
		FToolMenuOwnerScoped Owner(OwnerName);
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(ToolbarName);
		FToolMenuSection& Section = Menu->FindOrAddSection(TEXT("Kz"));

		FToolMenuEntry& Button = Section.AddEntry(FToolMenuEntry::InitToolBarButton(TEXT("KzCheckpointGraph"), FUIAction(FExecuteAction::CreateLambda([]() { KzCheckpointEditor::OpenGraph(FGuid()); })),
			LOCTEXT("Checkpoints", "Checkpoints"), LOCTEXT("CheckpointsTooltip", "Opens the game's Checkpoint Graph."),
			FSlateIcon(TEXT("KzGameplayEditorStyle"), TEXT("ClassIcon.KzCheckpointGraph"))));
		Button.StyleNameOverride = "CalloutToolbar";
		Button.ToolBarData.LabelOverride = FText::GetEmpty();

		FToolMenuEntry& Options = Section.AddEntry(FToolMenuEntry::InitComboButton(TEXT("KzCheckpointGraphOptions"), FUIAction(),
			FOnGetContent::CreateStatic(&MakeGraphMenu), LOCTEXT("CheckpointsOptions", "Checkpoint Graph"),
			LOCTEXT("CheckpointsOptionsTooltip", "Which Checkpoint Graph is the game's.")));
		Options.StyleNameOverride = "CalloutToolbar";
		Options.ToolBarData.bSimpleComboBox = true;
	}
}

TMap<FGuid, TArray<FKzCheckpointPlacement>> KzCheckpointEditor::FindPlacements()
{
	TMap<FGuid, TArray<FKzCheckpointPlacement>> Placements;
	UWorld* World = GetEditorWorld();
	const FString OpenMap = World ? World->GetPackage()->GetName() : FString();

	// The actors loaded answer for themselves, with what isn't saved yet.
	TSet<FGuid> Loaded;
	if (World)
	{
		for (TActorIterator<AKzCheckpoint> It(World); It; ++It)
		{
			Loaded.Add(It->GetActorGuid());
			if (It->GetCheckpointID().IsValid())
			{
				Placements.FindOrAdd(It->GetCheckpointID()).Add({ OpenMap, It->GetActorGuid() });
			}
		}
	}

	TArray<FAssetData> Assets;
	IAssetRegistry::GetChecked().GetAssetsByTags({ AKzCheckpoint::CheckpointTag }, Assets);
	for (const FAssetData& Asset : Assets)
	{
		FString ID;
		FString Map;
		FString Actor;
		Asset.GetTagValue(AKzCheckpoint::CheckpointTag, ID);
		Asset.GetTagValue(AKzCheckpoint::MapTag, Map);
		Asset.GetTagValue(AKzCheckpoint::ActorTag, Actor);

		FGuid NodeID;
		FGuid ActorID;
		FGuid::Parse(Actor, ActorID);
		if (FGuid::Parse(ID, NodeID) && !(Map == OpenMap && Loaded.Contains(ActorID)))
		{
			Placements.FindOrAdd(NodeID).Add({ Map, ActorID });
		}
	}
	return Placements;
}

void KzCheckpointEditor::OpenGraph(const FGuid& NodeID)
{
	if (UKzCheckpointGraph* Graph = UKzCheckpointSettings::Get()->Graph.LoadSynchronous())
	{
		KzGraphEditor::OpenAtNode(Graph, NodeID);
	}
	else
	{
		Notify(LOCTEXT("NoGraph", "Pick the game's Checkpoint Graph in the menu next to its button in the toolbar."));
	}
}

void KzCheckpointEditor::Register()
{
	KzGraphEditor::RegisterNodeBody(FKzCheckpointNode::StaticStruct(), FKzOnMakeGraphNodeBody::CreateStatic(&MakeBody), NodeWidth);
	KzGraphEditor::RegisterNodeDoubleClick(FKzCheckpointNode::StaticStruct(), FKzOnGraphNodeDoubleClicked::CreateStatic(&OpenPlacement));
	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&RegisterToolbar));
}

void KzCheckpointEditor::Unregister()
{
	KzGraphEditor::UnregisterNodeBody(FKzCheckpointNode::StaticStruct());
	KzGraphEditor::UnregisterNodeDoubleClick(FKzCheckpointNode::StaticStruct());
	UToolMenus::UnregisterOwner(OwnerName);
}

#undef LOCTEXT_NAMESPACE