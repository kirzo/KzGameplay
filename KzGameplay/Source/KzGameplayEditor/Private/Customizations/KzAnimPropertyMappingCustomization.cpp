// Copyright 2026 kirzo

#include "Customizations/KzAnimPropertyMappingCustomization.h"
#include "Animation/KzAnimInstance.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Engine/Blueprint.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "IDetailChildrenBuilder.h"
#include "IDetailPropertyRow.h"
#include "PropertyHandle.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "KzAnimPropertyMappingCustomization"

namespace
{
	FName GetName(const TSharedPtr<IPropertyHandle>& Handle)
	{
		FName Value;
		Handle->GetValue(Value);
		return Value;
	}
}

void FKzAnimPropertyMappingCustomization::CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle, FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils)
{
	SourceClassHandle = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzAnimPropertyMapping, SourceClass));
	SourcePropertyHandle = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzAnimPropertyMapping, SourceProperty));
	TargetPropertyHandle = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzAnimPropertyMapping, TargetProperty));

	HeaderRow
		.NameContent()
		[
			PropertyHandle->CreatePropertyNameWidget()
		]
		.ValueContent()
		[
			SNew(STextBlock)
			.Font(IDetailLayoutBuilder::GetDetailFont())
			.Text(TAttribute<FText>::CreateSPLambda(this, [this]()
			{
				const UClass* Class = GetSourceClass();
				return Class
					? FText::Format(LOCTEXT("Summary", "{0}.{1} -> {2}"), Class->GetDisplayNameText(), FText::FromName(GetName(SourcePropertyHandle)), FText::FromName(GetName(TargetPropertyHandle)))
					: FText::GetEmpty();
			}))
		];
}

void FKzAnimPropertyMappingCustomization::CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle, IDetailChildrenBuilder& ChildBuilder, IPropertyTypeCustomizationUtils& Utils)
{
	ChildBuilder.AddProperty(SourceClassHandle.ToSharedRef());
	AddPicker(ChildBuilder, SourcePropertyHandle.ToSharedRef(), &FKzAnimPropertyMappingCustomization::GetSourceOptions);
	AddPicker(ChildBuilder, TargetPropertyHandle.ToSharedRef(), &FKzAnimPropertyMappingCustomization::GetTargetOptions);
}

UClass* FKzAnimPropertyMappingCustomization::GetSourceClass() const
{
	UObject* Value = nullptr;
	SourceClassHandle->GetValue(Value);
	return Cast<UClass>(Value);
}

TArray<const FProperty*> FKzAnimPropertyMappingCustomization::GetSourceOptions() const
{
	TArray<const FProperty*> Options;
	if (const UClass* Class = GetSourceClass())
	{
		for (TFieldIterator<FProperty> It(Class); It; ++It)
		{
			if (It->HasAnyPropertyFlags(CPF_BlueprintVisible))
			{
				Options.Add(*It);
			}
		}
	}
	return Options;
}

TArray<const FProperty*> FKzAnimPropertyMappingCustomization::GetTargetOptions() const
{
	TArray<const FProperty*> Options;

	const UClass* SourceClass = GetSourceClass();
	const FProperty* Source = SourceClass ? SourceClass->FindPropertyByName(GetName(SourcePropertyHandle)) : nullptr;
	TArray<UObject*> Outers;
	TargetPropertyHandle->GetOuterObjects(Outers);
	if (!Source || Outers.IsEmpty() || !Outers[0])
	{
		return Options;
	}

	for (TFieldIterator<FProperty> It(Outers[0]->GetClass()); It; ++It)
	{
		if (It->HasAnyPropertyFlags(CPF_BlueprintVisible) && UBlueprint::GetBlueprintFromClass(It->GetOwnerClass()) && FKzAnimPropertyMap::CanCopy(Source, *It))
		{
			Options.Add(*It);
		}
	}
	return Options;
}

void FKzAnimPropertyMappingCustomization::AddPicker(IDetailChildrenBuilder& ChildBuilder, TSharedRef<IPropertyHandle> Handle, FGetOptions GetOptions)
{
	ChildBuilder.AddProperty(Handle).CustomWidget()
		.NameContent()
		[
			Handle->CreatePropertyNameWidget()
		]
		.ValueContent()
		.MinDesiredWidth(200.0f)
		[
			SNew(SComboButton)
			.OnGetMenuContent(FOnGetContent::CreateSPLambda(this, [this, Handle, GetOptions]()
			{
				TArray<const FProperty*> Options = (this->*GetOptions)();
				Options.Sort([](const FProperty& A, const FProperty& B) { return A.GetName() < B.GetName(); });

				FMenuBuilder Menu(true, nullptr);
				Menu.AddMenuEntry(LOCTEXT("None", "None"), FText::GetEmpty(), FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([Handle]() { Handle->SetValue(FName()); })));
				for (const FProperty* Option : Options)
				{
					const FName Name = Option->GetFName();
					Menu.AddMenuEntry(FText::FromName(Name), Option->GetToolTipText(), FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([Handle, Name]() { Handle->SetValue(Name); })));
				}
				return Menu.MakeWidget();
			}))
			.ButtonContent()
			[
				SNew(STextBlock)
				.Font(IDetailLayoutBuilder::GetDetailFont())
				.Text_Lambda([Handle]() { return FText::FromName(GetName(Handle)); })
			]
		];
}

#undef LOCTEXT_NAMESPACE