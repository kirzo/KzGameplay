// Copyright 2026 kirzo

#include "Customizations/KzLevelGateRefCustomization.h"
#include "KzGameplayEditorStyle.h"
#include "Levels/KzLevelEditor.h"
#include "Levels/KzLevelGraph.h"

#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Engine/World.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "GameFramework/Actor.h"
#include "PropertyCustomizationHelpers.h"
#include "PropertyHandle.h"
#include "UObject/Package.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "KzLevelGateRefCustomization"

void FKzLevelGateRefCustomization::CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle, FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils)
{
	IDHandle = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzLevelGateRef, ID));

	HeaderRow
	.NameContent()
	[
		PropertyHandle->CreatePropertyNameWidget()
	]
	.ValueContent()
	.MinDesiredWidth(250.0f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		[
			SNew(SComboButton)
			.OnGetMenuContent(this, &FKzLevelGateRefCustomization::MakeMenu)
			.ButtonContent()
			[
				SNew(STextBlock)
				.Font(IDetailLayoutBuilder::GetDetailFont())
				.Text(this, &FKzLevelGateRefCustomization::GetSelectedText)
			]
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(2.0f, 0.0f, 0.0f, 0.0f)
		[
			PropertyCustomizationHelpers::MakeBrowseButton(
				FSimpleDelegate::CreateSPLambda(this, [this]()
				{
					FGuid ID;
					GetPicked(ID);
					KzLevelEditor::OpenGraph(ID);
				}),
				LOCTEXT("ShowInGraph", "Show in the Level Graph"),
				true,
				false,
				FKzGameplayEditorStyle::Get().GetBrush(TEXT("ClassIcon.KzLevelGraph")))
		]
	];
}

bool FKzLevelGateRefCustomization::GetPicked(FGuid& OutID) const
{
	FString Value;
	if (!IDHandle.IsValid() || IDHandle->GetValueAsFormattedString(Value) == FPropertyAccess::MultipleValues)
	{
		return false;
	}
	if (!FGuid::Parse(Value, OutID))
	{
		OutID.Invalidate();
	}
	return true;
}

FString FKzLevelGateRefCustomization::GetMap() const
{
	TArray<UObject*> Objects;
	IDHandle->GetOuterObjects(Objects);
	const UWorld* World = !Objects.IsEmpty() && Objects[0] ? Objects[0]->GetTypedOuter<UWorld>() : nullptr;
	return World ? World->GetPackage()->GetName() : FString();
}

FText FKzLevelGateRefCustomization::GetSelectedText() const
{
	FGuid ID;
	if (!GetPicked(ID))
	{
		return LOCTEXT("Multiple", "Multiple Values");
	}
	if (!ID.IsValid())
	{
		return LOCTEXT("None", "None");
	}

	const UKzLevelGraph* Graph = UKzLevelGraph::Get();
	const FKzLevelNode* Level = Graph ? Graph->FindLevelOfGate(ID) : nullptr;
	if (!Level)
	{
		return LOCTEXT("Missing", "Missing: not in the Level Graph");
	}
	const FText Name = FText::FromString(Graph->FindGate(ID)->Name);
	return Level->Map.GetLongPackageName() == GetMap() ? Name : FText::Format(LOCTEXT("OfLevel", "{0}: {1}"), Level->GetPlaceName(), Name);
}

TSharedRef<SWidget> FKzLevelGateRefCustomization::MakeMenu()
{
	FMenuBuilder Menu(true, nullptr);
	const UKzLevelGraph* Graph = UKzLevelGraph::Get();
	const FString Map = GetMap();
	const FKzLevelNode* MapLevel = Graph ? Graph->FindLevelByMap(Map) : nullptr;

	const auto AddNote = [&Menu](const FText& Text)
	{
		Menu.AddMenuEntry(Text, FText::GetEmpty(), FSlateIcon(), FUIAction(FExecuteAction(), FCanExecuteAction::CreateLambda([]() { return false; })));
	};

	if (!Graph)
	{
		AddNote(LOCTEXT("NoGraph", "Pick the game's Level Graph in Project Settings -> Kz Levels"));
		return Menu.MakeWidget();
	}
	if (!Map.IsEmpty() && !MapLevel)
	{
		AddNote(LOCTEXT("NoLevel", "No level of the Level Graph has this map"));
		return Menu.MakeWidget();
	}

	Menu.AddMenuEntry(LOCTEXT("None", "None"), FText::GetEmpty(), FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &FKzLevelGateRefCustomization::Pick, FGuid())));
	for (const FKzLevelNode& Level : Graph->Levels)
	{
		if (MapLevel && MapLevel != &Level)
		{
			continue;
		}

		const FKzLevelMapInfo Info = MapLevel ? KzLevelEditor::FindMapInfo(Level) : FKzLevelMapInfo();
		Menu.BeginSection(NAME_None, Level.GetPlaceName());
		for (const FKzLevelGateEntry& Gate : Level.Gates)
		{
			const FKzLevelConnection* Exit = Graph->FindExit(Gate.ID);
			const FKzLevelNode* To = Exit ? Graph->FindLevelOfGate(Exit->To) : nullptr;
			const FText Tooltip = To ? FText::Format(LOCTEXT("LeadsTo", "Leads to {0}"), To->GetPlaceName()) : LOCTEXT("ArrivalOnly", "Arrival only");
			const FText Name = FText::FromString(Gate.Name);
			Menu.AddMenuEntry(Info.Gates.Contains(Gate.ID) ? FText::Format(LOCTEXT("Placed", "{0} (placed)"), Name) : Name, Tooltip, FSlateIcon(TEXT("KzGameplayEditorStyle"), TEXT("ClassIcon.KzLevelGate")), FUIAction(FExecuteAction::CreateSP(this, &FKzLevelGateRefCustomization::Pick, Gate.ID)));
		}
		if (MapLevel && Level.Gates.IsEmpty())
		{
			AddNote(LOCTEXT("NoGates", "It has no gates: add them in the Level Graph"));
		}
		Menu.EndSection();
	}
	return Menu.MakeWidget();
}

void FKzLevelGateRefCustomization::Pick(FGuid ID)
{
	IDHandle->SetValueFromFormattedString(ID.ToString(EGuidFormats::Digits));
}

#undef LOCTEXT_NAMESPACE