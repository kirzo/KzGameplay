// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "IPropertyTypeCustomization.h"

class IPropertyHandle;

/** Source Property lists the source class's Blueprint-visible properties; Target Property, the Anim Blueprint variables that can take its value. */
class FKzAnimPropertyMappingCustomization : public IPropertyTypeCustomization
{
public:
	static TSharedRef<IPropertyTypeCustomization> MakeInstance() { return MakeShared<FKzAnimPropertyMappingCustomization>(); }

	virtual void CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle, FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils) override;
	virtual void CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle, IDetailChildrenBuilder& ChildBuilder, IPropertyTypeCustomizationUtils& Utils) override;

private:
	using FGetOptions = TArray<const FProperty*> (FKzAnimPropertyMappingCustomization::*)() const;

	UClass* GetSourceClass() const;
	TArray<const FProperty*> GetSourceOptions() const;
	TArray<const FProperty*> GetTargetOptions() const;
	void AddPicker(IDetailChildrenBuilder& ChildBuilder, TSharedRef<IPropertyHandle> Handle, FGetOptions GetOptions);

	TSharedPtr<IPropertyHandle> SourceClassHandle;
	TSharedPtr<IPropertyHandle> SourcePropertyHandle;
	TSharedPtr<IPropertyHandle> TargetPropertyHandle;
};