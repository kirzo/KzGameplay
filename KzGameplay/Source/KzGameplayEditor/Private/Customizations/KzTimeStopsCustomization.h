// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "IPropertyTypeCustomization.h"
#include "PropertyHandle.h"
#include "Styling/SlateTypes.h"

class UKzTimeStop;

/**
 * A Time Stop in one row: the asset with its thumbnail and, beside its buttons, its own duration. Off, the box shows the asset's; turned on, it starts
 * from it.
 */
class FKzTimeStopsCustomization : public IPropertyTypeCustomization
{
public:
	static TSharedRef<IPropertyTypeCustomization> MakeInstance() { return MakeShared<FKzTimeStopsCustomization>(); }

	virtual void CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle, FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils) override;
	virtual void CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle, IDetailChildrenBuilder& ChildBuilder, IPropertyTypeCustomizationUtils& Utils) override {}

private:
	FPropertyAccess::Result GetTimeStop(const UKzTimeStop*& OutTimeStop) const;

	EVisibility GetDurationVisibility() const;
	ECheckBoxState GetOverrideState() const;
	void OnOverrideChanged(ECheckBoxState NewState);
	int32 GetDurationIndex() const;
	TOptional<float> GetAssetDuration() const;

	TSharedPtr<IPropertyHandle> TimeStopHandle;
	TSharedPtr<IPropertyHandle> OverrideHandle;
	TSharedPtr<IPropertyHandle> DurationHandle;
};