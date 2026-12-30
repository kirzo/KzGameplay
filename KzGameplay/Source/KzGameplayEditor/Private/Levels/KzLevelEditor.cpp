// Copyright 2026 kirzo

#include "Levels/KzLevelEditor.h"
#include "Levels/KzLevelGate.h"
#include "Levels/KzLevelGraph.h"
#include "Levels/KzLevelGraphEditor.h"
#include "Levels/KzLevelSettings.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Editor.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Misc/PackageName.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "ToolMenus.h"
#include "UObject/AssetRegistryTagsContext.h"
#include "UObject/Package.h"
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
		Notify(FText::Format(LOCTEXT("NoMap", "{0} has no map yet: pick one in its Map."), Level.GetPlaceName()));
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
	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&RegisterToolbar));
}

void KzLevelEditor::Unregister()
{
	FWorldDelegates::GetAssetTagsWithContext.Remove(AssetTagsHandle);
	UToolMenus::UnregisterOwner(OwnerName);
	FKzLevelGraphEditorCommands::Unregister();
}

#undef LOCTEXT_NAMESPACE