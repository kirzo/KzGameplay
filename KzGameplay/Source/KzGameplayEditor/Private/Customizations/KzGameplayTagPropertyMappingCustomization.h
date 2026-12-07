// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "IPropertyTypeCustomization.h"

class IPropertyHandle;

/**
 * Replaces GAS's for its gameplay tag property maps: the same Blueprint variables, kept by name and GUID so the existing mappings stay,
 * now with their type pills and the mapping summed up in its header.
 */
class FKzGameplayTagPropertyMappingCustomization : public IPropertyTypeCustomization
{
public:
	static TSharedRef<IPropertyTypeCustomization> MakeInstance() { return MakeShared<FKzGameplayTagPropertyMappingCustomization>(); }

	virtual void CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle, FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils) override;
	virtual void CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle, IDetailChildrenBuilder& ChildBuilder, IPropertyTypeCustomizationUtils& Utils) override;

private:
	/** The variables GAS can write: bool, int and float of a Blueprint, with a GUID. */
	TArray<const FProperty*> GetOptions() const;

	/** By GUID, which follows a renamed variable, or by name without one. */
	const FProperty* FindPicked() const;

	void Pick(const FProperty* Property);

	TSharedPtr<IPropertyHandle> TagHandle;
	TSharedPtr<IPropertyHandle> NameHandle;
	TSharedPtr<IPropertyHandle> GuidHandle;
};