// Copyright 2026 kirzo

#include "Levels/KzLevelEditor.h"
#include "Levels/KzLevelGate.h"
#include "Levels/KzLevelGraph.h"
#include "Levels/KzLevelGraphEditor.h"
#include "Levels/KzLevelGraphModel.h"
#include "Levels/KzLevelSettings.h"
#include "Levels/KzLevelSubsystem.h"
#include "KzGraphPicker.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ContentBrowserModule.h"
#include "Editor.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Features/IModularFeatures.h"
#include "FileHelpers.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "GameFramework/PlayerStart.h"
#include "IAssetViewport.h"
#include "IContentBrowserSingleton.h"
#include "IPIEAuthorizer.h"
#include "LevelEditor.h"
#include "LevelEditorSubsystem.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "ObjectTools.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "TimerManager.h"
#include "ToolMenus.h"
#include "UObject/AssetRegistryTagsContext.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "KzLevelEditor"

namespace KzLevelEditor
{
	const FName GatesTag(TEXT("KzLevelGates"));
	const FName ToolbarName(TEXT("LevelEditor.LevelEditorToolBar.User"));
	const FName OwnerName(TEXT("KzLevelEditor"));
	FDelegateHandle AssetTagsHandle;

	UWorld* GetEditorWorld()
	{
		return GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	}

	bool HasGraph()
	{
		return !UKzLevelSettings::Get()->Graph.IsNull();
	}

	void GatherGates(const UWorld* World, TMap<FGuid, FKzPlacedLevelGate>& OutGates)
	{
		if (World && World->PersistentLevel)
		{
			for (const AActor* Actor : World->PersistentLevel->Actors)
			{
				const AKzLevelGate* Gate = Cast<AKzLevelGate>(Actor);
				if (Gate && Gate->GetGateID().IsValid())
				{
					OutGates.Add(Gate->GetGateID(), { Gate->GetActorLocation(), Gate->GetActorForwardVector() });
				}
			}
		}
	}

	/** One gate after another, as "ID X Y Z DX DY DZ", between semicolons. */
	void AddGatesTag(const UWorld* World, FAssetRegistryTagsContext Context)
	{
		if (!HasGraph())
		{
			return;
		}

		TMap<FGuid, FKzPlacedLevelGate> Gates;
		GatherGates(World, Gates);
		if (Gates.IsEmpty())
		{
			return;
		}

		TArray<FString> Parts;
		for (const TPair<FGuid, FKzPlacedLevelGate>& Gate : Gates)
		{
			const FVector& L = Gate.Value.Location;
			const FVector& D = Gate.Value.Direction;
			Parts.Add(FString::Printf(TEXT("%s %.1f %.1f %.1f %.3f %.3f %.3f"), *Gate.Key.ToString(EGuidFormats::Digits), L.X, L.Y, L.Z, D.X, D.Y, D.Z));
		}
		Parts.Sort();
		Context.AddTag(UObject::FAssetRegistryTag(GatesTag, FString::Join(Parts, TEXT(";")), UObject::FAssetRegistryTag::TT_Hidden));
	}

	void ReadGatesTag(const FString& Value, TMap<FGuid, FKzPlacedLevelGate>& OutGates)
	{
		TArray<FString> Parts;
		Value.ParseIntoArray(Parts, TEXT(";"));
		for (const FString& Part : Parts)
		{
			TArray<FString> Words;
			Part.ParseIntoArray(Words, TEXT(" "));
			FGuid ID;
			if (Words.Num() == 7 && FGuid::Parse(Words[0], ID))
			{
				OutGates.Add(ID, { FVector(FCString::Atod(*Words[1]), FCString::Atod(*Words[2]), FCString::Atod(*Words[3])), FVector(FCString::Atod(*Words[4]), FCString::Atod(*Words[5]), FCString::Atod(*Words[6])) });
			}
		}
	}

	/** Plays the Persistent Map as Params ask, starting at a level or a gate. */
	void RequestPlay(FRequestPlaySessionParams Params, const FGuid& ID)
	{
		Params.GlobalMapOverride = UKzLevelSettings::Get()->PersistentMap.ToString();
		Params.AdditionalUrlOptions += FString::Printf(TEXT("?%s%s"), UKzLevelSubsystem::StartOption, *ID.ToString());
		GEditor->RequestPlaySession(Params);
	}

	/** Has Play, in the map of a level, play the game from it: the engine has no way to change the map of a request, so it is turned down and made again. */
	class FPlayAuthorizer : public IPIEAuthorizer
	{
	protected:
		virtual TValueOrError<bool, FText> IsPIEAuthorizedInternal(bool bIsSimulateInEditor) const override { return MakeValue(true); }

		virtual TValueOrError<bool, FText> RequestPIEPermissionInternal(bool bIsSimulateInEditor) const override
		{
			const UWorld* World = GetEditorWorld();
			const UKzLevelGraph* Graph = UKzLevelGraph::Get();
			const FKzLevelNode* Level = !bIsSimulateInEditor && World && KzLevelEditor::CanPlay(Graph) ? Graph->FindLevelByMap(World->GetPackage()->GetName()) : nullptr;
			const TOptional<FPlayInEditorSessionInfo> Session = GEditor->GetPlayInEditorSessionInfo();
			if (!Level || !Session)
			{
				return MakeValue(true);
			}

			// Network clients don't load the levels; tests and captures play the map they ask for
			FRequestPlaySessionParams Params = Session->OriginalRequestParams;
			EPlayNetMode NetMode = PIE_Standalone;
			Params.EditorPlaySettings->GetPlayNetMode(NetMode);
			if (NetMode != PIE_Standalone || GIsAutomationTesting || Params.CustomPIEWindow.IsValid() || !Params.GlobalMapOverride.IsEmpty())
			{
				return MakeValue(true);
			}

			if (Params.StartLocation)
			{
				// From here, or from the camera
				*Params.StartLocation += Level->Position;
			}
			GEditor->GetTimerManager()->SetTimerForNextTick([Params, Settings = TStrongObjectPtr<ULevelEditorPlaySettings>(Params.EditorPlaySettings), ID = Level->ID]()
			{
				RequestPlay(Params, ID);
			});
			return MakeValue(false);
		}
	};
	FPlayAuthorizer PlayAuthorizer;

	void FillMap(UWorld& World, const UKzLevelGraph& Graph, const FKzLevelNode& Level, const FKzLevelGraphModel& Model)
	{
		const FBox Box = Model.FindLevelSpot(Level.ID)->Box.ShiftBy(-Level.Position);
		const FVector Center(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z);

		constexpr double Thickness = 20.0;
		AStaticMeshActor* Floor = World.SpawnActor<AStaticMeshActor>(Center - FVector(0.0, 0.0, Thickness * 0.5), FRotator::ZeroRotator);
		Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Floor->SetActorScale3D(FVector(Box.GetSize().X, Box.GetSize().Y, Thickness) / 100.0);
		Floor->SetActorLabel(TEXT("Floor"));

		for (const FKzLevelGateEntry& Gate : Level.Gates)
		{
			const FKzLevelGateSpot* Spot = Model.FindGateSpot(Gate.ID);
			AKzLevelGate* Actor = World.SpawnActor<AKzLevelGate>(Spot->Location - Level.Position, Spot->Direction.Rotation());
			Actor->Gate.ID = Gate.ID;
			Actor->SetActorLabel(Gate.Name);
		}

		if (Graph.StartLevel == Level.ID)
		{
			World.SpawnActor<APlayerStart>(Center + FVector(0.0, 0.0, GetDefault<APlayerStart>()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), FRotator::ZeroRotator);
		}
	}

	void CreateMapAt(FKzLevelGraphModel* Model, const FGuid& LevelID, const FString& Map)
	{
		// The graph could be edited, or closed, with the dialog open
		const UKzLevelGraph* Graph = Model ? Model->GetGraph() : nullptr;
		const FKzLevelNode* Level = Graph ? Graph->FindLevel(LevelID) : nullptr;
		if (!Level)
		{
			KzLevelEditor::Notify(LOCTEXT("LevelGone", "The map wasn't created: its level isn't open in the Level Graph anymore."));
			return;
		}
		if (!FEditorFileUtils::SaveDirtyPackages(true, true, false))
		{
			return;
		}

		const bool bCreated = GEditor->GetEditorSubsystem<ULevelEditorSubsystem>()->NewLevel(Map);
		UWorld* World = GetEditorWorld();
		if (!bCreated || !World)
		{
			KzLevelEditor::Notify(LOCTEXT("NotCreated", "The map couldn't be created: the Output Log says why."));
			return;
		}

		FillMap(*World, *Graph, *Level, *Model);
		FEditorFileUtils::SaveLevel(World->PersistentLevel);
		Model->SetMap(LevelID, World);
	}

	void RegisterToolbar()
	{
		FToolMenuOwnerScoped Owner(OwnerName);
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(ToolbarName);
		FToolMenuSection& Section = Menu->FindOrAddSection(TEXT("Kz"));

		const FUIAction Action(FExecuteAction::CreateLambda([]() { KzLevelEditor::OpenGraph(); }), FCanExecuteAction(), FIsActionChecked(), FIsActionButtonVisible::CreateStatic(&HasGraph));
		FToolMenuEntry& Button = Section.AddEntry(FToolMenuEntry::InitToolBarButton(TEXT("KzLevelGraph"), Action,
			LOCTEXT("Levels", "Levels"), LOCTEXT("LevelsTooltip", "Opens the game's Level Graph."),
			FSlateIcon(TEXT("KzGameplayEditorStyle"), TEXT("ClassIcon.KzLevelGraph"))));
		Button.StyleNameOverride = "CalloutToolbar";
		Button.ToolBarData.LabelOverride = FText::GetEmpty();

		// Clearing it would hide the button and this with it: that is for the Project Settings
		KzGraphPicker::AddToToolbar(Section, TEXT("KzLevelGraphOptions"), *GetMutableDefault<UKzLevelSettings>(), LOCTEXT("LevelsOptions", "Level Graph"), false, FIsActionButtonVisible::CreateStatic(&HasGraph));
	}
}

FKzLevelMapInfo KzLevelEditor::FindMapInfo(const FKzLevelNode& Level)
{
	FKzLevelMapInfo Info;
	if (Level.Map.IsNull())
	{
		return Info;
	}

	// As last saved: asking for the map open would gather all its tags again each time.
	const FAssetData Asset = IAssetRegistry::GetChecked().GetAssetByObjectPath(Level.Map.ToSoftObjectPath(), true);
	Info.bExists = Asset.IsValid();
	if (!Info.bExists)
	{
		return Info;
	}

	// An empty map saves bounds without a size.
	FBox Bounds(ForceInit);
	if (ULevel::GetLevelBoundsFromAsset(Asset, Bounds) && Bounds.GetSize().GetMax() > 1.0)
	{
		Info.Bounds = Bounds;
	}

	const UWorld* World = GetEditorWorld();
	FString Gates;
	if (World && World->GetPackage()->GetFName() == Asset.PackageName)
	{
		GatherGates(World, Info.Gates);
	}
	else if (Asset.GetTagValue(GatesTag, Gates))
	{
		ReadGatesTag(Gates, Info.Gates);
	}
	return Info;
}

void KzLevelEditor::OpenMap(const FKzLevelNode& Level, const FGuid& GateID)
{
	const FString Map = Level.Map.GetLongPackageName();
	if (Map.IsEmpty() || !FPackageName::DoesPackageExist(Map))
	{
		Notify(FText::Format(LOCTEXT("NoMap", "{0} has no map yet: pick one in its Map, or create it from its menu."), Level.GetPlaceName()));
		return;
	}

	UWorld* World = GetEditorWorld();
	if (!World || World->GetPackage()->GetName() != Map)
	{
		if (!FEditorFileUtils::SaveDirtyPackages(true, true, false))
		{
			return;
		}
		FEditorFileUtils::LoadMap(FPackageName::LongPackageNameToFilename(Map, FPackageName::GetMapPackageExtension()));
		World = GetEditorWorld();
	}

	if (World && GateID.IsValid())
	{
		for (TActorIterator<AKzLevelGate> It(World); It; ++It)
		{
			if (It->GetGateID() == GateID)
			{
				GEditor->SelectNone(false, true);
				GEditor->SelectActor(*It, true, true);
				GEditor->MoveViewportCamerasToActor(**It, false);
				break;
			}
		}
	}
}

void KzLevelEditor::CreateMap(const TSharedRef<FKzLevelGraphModel>& Model, const FGuid& LevelID)
{
	const UKzLevelGraph* Graph = Model->GetGraph();
	const FKzLevelNode* Level = Graph ? Graph->FindLevel(LevelID) : nullptr;
	if (!Level)
	{
		return;
	}

	// The map it is missing, or one beside the others
	FString Map = Level->Map.GetLongPackageName();
	if (Map.IsEmpty())
	{
		const FKzLevelNode* Other = Graph->Levels.FindByPredicate([](const FKzLevelNode& Each) { return !Each.Map.IsNull(); });
		const FString Name = Level->Label.RightChop(Level->Label.Find(TEXT("."), ESearchCase::CaseSensitive, ESearchDir::FromEnd) + 1);
		Map = FPackageName::GetLongPackagePath(Other ? Other->Map.GetLongPackageName() : Graph->GetPackage()->GetName()) / ObjectTools::SanitizeObjectName(TEXT("L_") + Name);
	}

	FSaveAssetDialogConfig Config;
	Config.DialogTitleOverride = FText::Format(LOCTEXT("CreateMapTitle", "Create Map of {0}"), Level->GetPlaceName());
	Config.DefaultPath = FPackageName::GetLongPackagePath(Map);
	Config.DefaultAssetName = FPackageName::GetShortName(Map);
	Config.AssetClassNames.Add(UWorld::StaticClass()->GetClassPathName());
	FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser").Get().CreateSaveAssetDialog(Config, FOnObjectPathChosenForSave::CreateLambda([WeakModel = TWeakPtr<FKzLevelGraphModel>(Model), LevelID](const FString& Path)
	{
		// Once the dialog has closed
		GEditor->GetTimerManager()->SetTimerForNextTick([WeakModel, LevelID, Path]()
		{
			CreateMapAt(WeakModel.Pin().Get(), LevelID, FPackageName::ObjectPathToPackageName(Path));
		});
	}), FOnAssetDialogCancelled());
}

bool KzLevelEditor::CanPlay(const UKzLevelGraph* Graph)
{
	return Graph && Graph == UKzLevelGraph::Get() && !UKzLevelSettings::Get()->PersistentMap.IsNull();
}

void KzLevelEditor::PlayFrom(const FGuid& ID)
{
	// In the level editor's viewport, or in a window of its own while that one can't be seen
	FRequestPlaySessionParams Params;
	const TSharedPtr<IAssetViewport> Viewport = FModuleManager::GetModuleChecked<FLevelEditorModule>("LevelEditor").GetFirstActiveViewport();
	if (Viewport && FSlateApplication::Get().FindWidgetWindow(Viewport->AsWidget()))
	{
		Params.DestinationSlateViewport = Viewport;
	}

	// One player, here: network clients don't load the levels, and other processes don't open the Persistent Map
	Params.EditorPlaySettings = DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage());
	Params.EditorPlaySettings->SetPlayNetMode(PIE_Standalone);
	Params.EditorPlaySettings->SetPlayNumberOfClients(1);
	RequestPlay(Params, ID);
}

void KzLevelEditor::OpenGraph(const FGuid& GateID)
{
	UKzLevelGraph* Graph = UKzLevelSettings::Get()->Graph.LoadSynchronous();
	UAssetEditorSubsystem* Editors = GEditor ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr;
	if (!Graph || !Editors || !Editors->OpenEditorForAsset(Graph))
	{
		Notify(LOCTEXT("NoGraph", "Pick the game's Level Graph in Project Settings -> Kz Levels."));
		return;
	}

	IAssetEditorInstance* Editor = Editors->FindEditorForAsset(Graph, true);
	if (GateID.IsValid() && Editor && Editor->GetEditorName() == FKzLevelGraphEditor::AppId)
	{
		static_cast<FKzLevelGraphEditor*>(Editor)->JumpToGate(GateID);
	}
}

void KzLevelEditor::Notify(const FText& Text)
{
	FNotificationInfo Info(Text);
	Info.ExpireDuration = 5.0f;
	FSlateNotificationManager::Get().AddNotification(Info);
}

void KzLevelEditor::Register()
{
	FKzLevelGraphEditorCommands::Register();
	AssetTagsHandle = FWorldDelegates::GetAssetTagsWithContext.AddStatic(&AddGatesTag);
	IModularFeatures::Get().RegisterModularFeature(IPIEAuthorizer::GetModularFeatureName(), &PlayAuthorizer);
	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&RegisterToolbar));
}

void KzLevelEditor::Unregister()
{
	FWorldDelegates::GetAssetTagsWithContext.Remove(AssetTagsHandle);
	IModularFeatures::Get().UnregisterModularFeature(IPIEAuthorizer::GetModularFeatureName(), &PlayAuthorizer);
	UToolMenus::UnregisterOwner(OwnerName);
	FKzLevelGraphEditorCommands::Unregister();
}

#undef LOCTEXT_NAMESPACE