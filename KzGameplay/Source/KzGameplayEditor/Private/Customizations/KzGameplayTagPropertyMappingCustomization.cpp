// Copyright 2026 kirzo

#include "Customizations/KzGameplayTagPropertyMappingCustomization.h"
#include "Customizations/KzPropertyPicker.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Engine/Blueprint.h"
#include "GameplayEffectTypes.h"
#include "IDetailChildrenBuilder.h"
#include "IDetailPropertyRow.h"
#include "PropertyHandle.h"
#include "ScopedTransaction.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "KzGameplayTagPropertyMappingCustomization"

namespace KzGameplayTagPropertyMapping
{
	static FGuid GetGuid(const FProperty* Property)
	{
		FGuid Guid;
		UBlueprint::GetGuidFromClassByFieldName<FProperty>(Property->GetOwnerClass(), Property->GetFName(), Guid);
		return Guid;
	}

	/** The value of a single selected mapping, or a default one while several are. */
	template<typename T>
	static T GetSingle(const TSharedPtr<IPropertyHandle>& Handle)
	{
		TArray<void*> RawData;
		Handle->AccessRawData(RawData);
		return RawData.Num() == 1 && RawData[0] ? *static_cast<const T*>(RawData[0]) : T();
	}
}

void FKzGameplayTagPropertyMappingCustomization::CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle, FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils)
{
	TagHandle = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FGameplayTagBlueprintPropertyMapping, TagToMap));
	NameHandle = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FGameplayTagBlueprintPropertyMapping, PropertyName));
	GuidHandle = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FGameplayTagBlueprintPropertyMapping, PropertyGuid));

	// A variable renamed since it was picked keeps its GUID, so the name follows it, as GAS's own customization does
	const FProperty* Picked = FindPicked();
	if (Picked && Picked->GetFName() != KzPropertyPicker::GetName(NameHandle))
	{
		NameHandle->SetValue(Picked->GetFName());
	}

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
				const FGameplayTag Tag = KzGameplayTagPropertyMapping::GetSingle<FGameplayTag>(TagHandle);
				return Tag.IsValid()
					? FText::Format(LOCTEXT("Summary", "{0} -> {1}"), FText::FromName(Tag.GetTagName()), FText::FromName(KzPropertyPicker::GetName(NameHandle)))
					: FText::GetEmpty();
			}))
		];
}

void FKzGameplayTagPropertyMappingCustomization::CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle, IDetailChildrenBuilder& ChildBuilder, IPropertyTypeCustomizationUtils& Utils)
{
	const TSharedRef<FKzGameplayTagPropertyMappingCustomization> Self = StaticCastSharedRef<FKzGameplayTagPropertyMappingCustomization>(AsShared());

	ChildBuilder.AddProperty(TagHandle.ToSharedRef());

	// Reset would clear the name and keep the GUID, which brings the name back; None clears both
	ChildBuilder.AddProperty(NameHandle.ToSharedRef()).CustomWidget()
		.OverrideResetToDefault(FResetToDefaultOverride::Hide())
		.NameContent()
		[
			NameHandle->CreatePropertyNameWidget(LOCTEXT("PropertyToEdit", "Property To Edit"))
		]
		.ValueContent()
		.MinDesiredWidth(200.0f)
		[
			KzPropertyPicker::Make(
				[Self]() { return Self->GetOptions(); },
				[Self]() { return KzPropertyPicker::GetName(Self->NameHandle); },
				[Self]() { return Self->FindPicked(); },
				[Self](const FProperty* Property) { Self->Pick(Property); })
		];
}

TArray<const FProperty*> FKzGameplayTagPropertyMappingCustomization::GetOptions() const
{
	TArray<const FProperty*> Options;
	if (const UClass* Class = KzPropertyPicker::GetOwnerClass(NameHandle))
	{
		for (TFieldIterator<FProperty> It(Class); It; ++It)
		{
			const bool bValidType = It->IsA<FBoolProperty>() || It->IsA<FIntProperty>() || It->IsA<FFloatProperty>();
			if (bValidType && UBlueprint::GetBlueprintFromClass(It->GetOwnerClass()) && KzGameplayTagPropertyMapping::GetGuid(*It).IsValid())
			{
				Options.Add(*It);
			}
		}
	}
	return Options;
}

const FProperty* FKzGameplayTagPropertyMappingCustomization::FindPicked() const
{
	const FGuid Guid = KzGameplayTagPropertyMapping::GetSingle<FGuid>(GuidHandle);
	const FName Name = KzPropertyPicker::GetName(NameHandle);
	for (const FProperty* Option : GetOptions())
	{
		if (Guid.IsValid() ? KzGameplayTagPropertyMapping::GetGuid(Option) == Guid : Option->GetFName() == Name)
		{
			return Option;
		}
	}
	return nullptr;
}

void FKzGameplayTagPropertyMappingCustomization::Pick(const FProperty* Property)
{
	const FScopedTransaction Transaction(LOCTEXT("PickProperty", "Pick Property To Edit"));
	NameHandle->SetValue(Property ? Property->GetFName() : NAME_None);
	GuidHandle->SetValueFromFormattedString((Property ? KzGameplayTagPropertyMapping::GetGuid(Property) : FGuid()).ToString());
}

#undef LOCTEXT_NAMESPACE