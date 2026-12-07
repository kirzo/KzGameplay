// Copyright 2026 kirzo

#include "Customizations/KzPropertyPicker.h"
#include "DetailLayoutBuilder.h"
#include "EdGraphSchema_K2.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "PropertyHandle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "KzPropertyPicker"

namespace KzPropertyPicker
{
	static bool GetPinType(const FProperty* Property, FEdGraphPinType& OutPinType)
	{
		return Property && GetDefault<UEdGraphSchema_K2>()->ConvertPropertyToPinType(Property, OutPinType);
	}

	static TSharedRef<SWidget> MakeRow(TSharedRef<SImage> Pill, TSharedRef<STextBlock> Name)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 6.0f, 0.0f)
			[
				Pill
			]
			+ SHorizontalBox::Slot()
			.VAlign(VAlign_Center)
			[
				Name
			];
	}
}

TSharedRef<SWidget> KzPropertyPicker::Make(TFunction<TArray<const FProperty*>()> GetOptions, TFunction<FName()> GetName, TFunction<const FProperty*()> GetPicked, TFunction<void(const FProperty*)> OnPicked)
{
	return SNew(SComboButton)
		.OnGetMenuContent_Lambda([GetOptions, OnPicked]()
		{
			TArray<const FProperty*> Options = GetOptions();
			Options.Sort([](const FProperty& A, const FProperty& B) { return A.GetName() < B.GetName(); });

			FMenuBuilder Menu(true, nullptr);
			Menu.AddMenuEntry(LOCTEXT("None", "None"), FText::GetEmpty(), FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([OnPicked]() { OnPicked(nullptr); })));
			for (const FProperty* Option : Options)
			{
				FEdGraphPinType PinType;
				GetPinType(Option, PinType);
				Menu.AddMenuEntry(
					FUIAction(FExecuteAction::CreateLambda([OnPicked, Option]() { OnPicked(Option); })),
					MakeRow(
						SNew(SImage).Image(FBlueprintEditorUtils::GetIconFromPin(PinType)).ColorAndOpacity(GetDefault<UEdGraphSchema_K2>()->GetPinTypeColor(PinType)),
						SNew(STextBlock).Text(FText::FromName(Option->GetFName()))),
					NAME_None,
					Option->GetToolTipText());
			}
			return Menu.MakeWidget();
		})
		.ButtonContent()
		[
			MakeRow(
				SNew(SImage)
				.Visibility_Lambda([GetPicked]() { return GetPicked() ? EVisibility::Visible : EVisibility::Collapsed; })
				.Image_Lambda([GetPicked]() { FEdGraphPinType PinType; return GetPinType(GetPicked(), PinType) ? FBlueprintEditorUtils::GetIconFromPin(PinType) : nullptr; })
				.ColorAndOpacity_Lambda([GetPicked]() { FEdGraphPinType PinType; return FSlateColor(GetPinType(GetPicked(), PinType) ? GetDefault<UEdGraphSchema_K2>()->GetPinTypeColor(PinType) : FLinearColor::Transparent); }),
				SNew(STextBlock)
				.Font(IDetailLayoutBuilder::GetDetailFont())
				.Text_Lambda([GetName]() { return FText::FromName(GetName()); }))
		];
}

FName KzPropertyPicker::GetName(const TSharedPtr<IPropertyHandle>& Handle)
{
	FName Value;
	Handle->GetValue(Value);
	return Value;
}

const UClass* KzPropertyPicker::GetOwnerClass(const TSharedPtr<IPropertyHandle>& Handle)
{
	TArray<UObject*> Outers;
	Handle->GetOuterObjects(Outers);
	return !Outers.IsEmpty() && Outers[0] ? Outers[0]->GetClass() : nullptr;
}

#undef LOCTEXT_NAMESPACE