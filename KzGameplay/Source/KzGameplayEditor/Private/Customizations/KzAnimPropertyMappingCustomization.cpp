// Copyright 2026 kirzo

#include "Customizations/KzAnimPropertyMappingCustomization.h"
#include "Customizations/KzPropertyPicker.h"
#include "Animation/KzAnimInstance.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Engine/Blueprint.h"
#include "IDetailChildrenBuilder.h"
#include "IDetailPropertyRow.h"
#include "PropertyHandle.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "KzAnimPropertyMappingCustomization"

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
					? FText::Format(LOCTEXT("Summary", "{0}.{1} -> {2}"), Class->GetDisplayNameText(), FText::FromName(KzPropertyPicker::GetName(SourcePropertyHandle)), FText::FromName(KzPropertyPicker::GetName(TargetPropertyHandle)))
					: FText::GetEmpty();
			}))
		];
}

void FKzAnimPropertyMappingCustomization::CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle, IDetailChildrenBuilder& ChildBuilder, IPropertyTypeCustomizationUtils& Utils)
{
	ChildBuilder.AddProperty(SourceClassHandle.ToSharedRef());
	AddPicker(ChildBuilder, SourcePropertyHandle, &FKzAnimPropertyMappingCustomization::GetSourceOptions, &FKzAnimPropertyMappingCustomization::FindSource);
	AddPicker(ChildBuilder, TargetPropertyHandle, &FKzAnimPropertyMappingCustomization::GetTargetOptions, &FKzAnimPropertyMappingCustomization::FindTarget);
}

UClass* FKzAnimPropertyMappingCustomization::GetSourceClass() const
{
	UObject* Value = nullptr;
	SourceClassHandle->GetValue(Value);
	return Cast<UClass>(Value);
}

const FProperty* FKzAnimPropertyMappingCustomization::FindSource() const
{
	const UClass* Class = GetSourceClass();
	return Class ? Class->FindPropertyByName(KzPropertyPicker::GetName(SourcePropertyHandle)) : nullptr;
}

const FProperty* FKzAnimPropertyMappingCustomization::FindTarget() const
{
	const UClass* Class = KzPropertyPicker::GetOwnerClass(TargetPropertyHandle);
	return Class ? Class->FindPropertyByName(KzPropertyPicker::GetName(TargetPropertyHandle)) : nullptr;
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
	const FProperty* Source = FindSource();
	const UClass* Class = KzPropertyPicker::GetOwnerClass(TargetPropertyHandle);
	if (!Source || !Class)
	{
		return Options;
	}

	for (TFieldIterator<FProperty> It(Class); It; ++It)
	{
		if (It->HasAnyPropertyFlags(CPF_BlueprintVisible) && UBlueprint::GetBlueprintFromClass(It->GetOwnerClass()) && FKzAnimPropertyMap::CanCopy(Source, *It))
		{
			Options.Add(*It);
		}
	}
	return Options;
}

void FKzAnimPropertyMappingCustomization::AddPicker(IDetailChildrenBuilder& ChildBuilder, TSharedPtr<IPropertyHandle> Handle, FGetOptions GetOptions, FFindProperty FindPicked)
{
	const TSharedRef<FKzAnimPropertyMappingCustomization> Self = StaticCastSharedRef<FKzAnimPropertyMappingCustomization>(AsShared());

	ChildBuilder.AddProperty(Handle.ToSharedRef()).CustomWidget()
		.NameContent()
		[
			Handle->CreatePropertyNameWidget()
		]
		.ValueContent()
		.MinDesiredWidth(200.0f)
		[
			KzPropertyPicker::Make(
				[Self, GetOptions]() { return (Self.Get().*GetOptions)(); },
				[Handle]() { return KzPropertyPicker::GetName(Handle); },
				[Self, FindPicked]() { return (Self.Get().*FindPicked)(); },
				[Handle](const FProperty* Property) { Handle->SetValue(Property ? Property->GetFName() : NAME_None); })
		];
}

#undef LOCTEXT_NAMESPACE