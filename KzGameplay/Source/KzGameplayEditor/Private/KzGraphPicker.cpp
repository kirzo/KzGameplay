// Copyright 2026 kirzo

#include "KzGraphPicker.h"

#include "AssetRegistry/AssetData.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "PropertyCustomizationHelpers.h"
#include "SourceControlHelpers.h"
#include "ToolMenuEntry.h"
#include "ToolMenuSection.h"
#include "UObject/UnrealType.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "KzGraphPicker"

namespace
{
	/** Sets the game's graph and saves it to the project config, checking the file out if it has to. */
	void SetGraph(const FAssetData& Asset, UObject* Settings, const FSoftObjectProperty* Property, FText GraphName)
	{
		Property->SetPropertyValue_InContainer(Settings, FSoftObjectPtr(Asset.GetSoftObjectPath()));

		const FString ConfigFile = Settings->GetDefaultConfigFilename();
		if (IFileManager::Get().IsReadOnly(*ConfigFile))
		{
			USourceControlHelpers::CheckOutOrAddFile(ConfigFile);
		}
		if (!Settings->TryUpdateDefaultConfigFile())
		{
			FNotificationInfo Info(FText::Format(LOCTEXT("ConfigReadOnly", "{0} is read-only: the {1} is set until the editor closes. Check it out and pick it again to keep it."), FText::FromString(FPaths::GetCleanFilename(ConfigFile)), GraphName));
			Info.ExpireDuration = 5.0f;
			FSlateNotificationManager::Get().AddNotification(Info);
		}
	}

	TSharedRef<SWidget> MakeMenu(UObject* Settings, const FSoftObjectProperty* Property, FText GraphName, bool bAllowClear)
	{
		FMenuBuilder MenuBuilder(true, nullptr);
		MenuBuilder.BeginSection(NAME_None, GraphName);
		MenuBuilder.AddWidget(
			SNew(SBox)
			.WidthOverride(300.0f)
			.Padding(8.0f, 2.0f)
			[
				SNew(SObjectPropertyEntryBox)
				.AllowedClass(Property->PropertyClass)
				.AllowClear(bAllowClear)
				.ObjectPath_Lambda([Settings, Property]() { return Property->GetPropertyValue_InContainer(Settings).ToString(); })
				.OnObjectChanged_Static(&SetGraph, Settings, Property, GraphName)
				.DisplayThumbnail(false)
			],
			FText::GetEmpty());
		MenuBuilder.EndSection();
		return MenuBuilder.MakeWidget();
	}
}

void KzGraphPicker::AddToToolbar(FToolMenuSection& Section, FName Name, UObject& Settings, const FText& GraphName, bool bAllowClear, FIsActionButtonVisible IsVisible)
{
	const FSoftObjectProperty* Property = FindFProperty<FSoftObjectProperty>(Settings.GetClass(), TEXT("Graph"));
	check(Property);

	FToolMenuEntry& Options = Section.AddEntry(FToolMenuEntry::InitComboButton(Name, FUIAction(FExecuteAction(), FCanExecuteAction(), FIsActionChecked(), IsVisible),
		FOnGetContent::CreateStatic(&MakeMenu, &Settings, Property, GraphName, bAllowClear), GraphName,
		FText::Format(LOCTEXT("OptionsTooltip", "Which {0} is the game's."), GraphName)));
	Options.StyleNameOverride = "CalloutToolbar";
	Options.ToolBarData.bSimpleComboBox = true;
}

#undef LOCTEXT_NAMESPACE