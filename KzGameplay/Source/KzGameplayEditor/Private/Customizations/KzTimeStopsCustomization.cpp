// Copyright 2026 kirzo

#include "Customizations/KzTimeStopsCustomization.h"
#include "Combat/KzTimeStop.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "PropertyCustomizationHelpers.h"
#include "ScopedTransaction.h"
#include "Widgets/Input/NumericUnitTypeInterface.inl"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SNumericEntryBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"

#define LOCTEXT_NAMESPACE "KzTimeStopsCustomization"

void FKzTimeStopsCustomization::CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle, FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils)
{
	TimeStopHandle = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzTimeStops, TimeStop));
	OverrideHandle = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzTimeStops, bOverrideDuration));
	DurationHandle = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzTimeStops, Duration));

	// The picker's custom slot is the row of its buttons, under the asset's name
	const TSharedRef<SObjectPropertyEntryBox> EntryBox = SNew(SObjectPropertyEntryBox)
		.PropertyHandle(TimeStopHandle)
		.AllowedClass(UKzTimeStop::StaticClass())
		.ThumbnailPool(Utils.GetThumbnailPool())
		.CustomContentSlot()
		[
			SNew(SHorizontalBox)
			.Visibility(this, &FKzTimeStopsCustomization::GetDurationVisibility)
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				SNullWidget::NullWidget
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				SNew(SCheckBox)
				.ToolTipText(LOCTEXT("OverrideTooltip", "Its own duration rather than the asset's."))
				.IsChecked(this, &FKzTimeStopsCustomization::GetOverrideState)
				.OnCheckStateChanged(this, &FKzTimeStopsCustomization::OnOverrideChanged)
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(80.0f)
				[
					SNew(SWidgetSwitcher)
					.WidgetIndex(this, &FKzTimeStopsCustomization::GetDurationIndex)
					+ SWidgetSwitcher::Slot()
					[
						SNew(SNumericEntryBox<float>)
						.IsEnabled(false)
						.Font(IDetailLayoutBuilder::GetDetailFont())
						.TypeInterface(MakeShared<TNumericUnitTypeInterface<float>>(EUnit::Seconds))
						.Value(this, &FKzTimeStopsCustomization::GetAssetDuration)
					]
					+ SWidgetSwitcher::Slot()
					[
						DurationHandle->CreatePropertyValueWidget()
					]
				]
			]
		];

	float MinWidth = 0.0f;
	float MaxWidth = 0.0f;
	EntryBox->GetDesiredWidth(MinWidth, MaxWidth);

	HeaderRow
		.NameContent()
		[
			PropertyHandle->CreatePropertyNameWidget()
		]
		.ValueContent()
		.MinDesiredWidth(MinWidth)
		.MaxDesiredWidth(MaxWidth)
		[
			EntryBox
		];
}

FPropertyAccess::Result FKzTimeStopsCustomization::GetTimeStop(const UKzTimeStop*& OutTimeStop) const
{
	const UObject* Object = nullptr;
	const FPropertyAccess::Result Result = TimeStopHandle->GetValue(Object);
	OutTimeStop = Cast<UKzTimeStop>(Object);
	return Result;
}

EVisibility FKzTimeStopsCustomization::GetDurationVisibility() const
{
	const UKzTimeStop* TimeStop = nullptr;
	return GetTimeStop(TimeStop) == FPropertyAccess::Success && !TimeStop ? EVisibility::Collapsed : EVisibility::Visible;
}

ECheckBoxState FKzTimeStopsCustomization::GetOverrideState() const
{
	bool bOverride = false;
	if (OverrideHandle->GetValue(bOverride) == FPropertyAccess::MultipleValues)
	{
		return ECheckBoxState::Undetermined;
	}
	return bOverride ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
}

void FKzTimeStopsCustomization::OnOverrideChanged(ECheckBoxState NewState)
{
	const bool bOverride = NewState == ECheckBoxState::Checked;
	const FScopedTransaction Transaction(LOCTEXT("OverrideDuration", "Override Time Stop Duration"));

	const UKzTimeStop* TimeStop = nullptr;
	if (bOverride && GetTimeStop(TimeStop) == FPropertyAccess::Success && TimeStop)
	{
		DurationHandle->SetValue(TimeStop->Duration);
	}
	OverrideHandle->SetValue(bOverride);
}

int32 FKzTimeStopsCustomization::GetDurationIndex() const
{
	return GetOverrideState() == ECheckBoxState::Unchecked ? 0 : 1;
}

TOptional<float> FKzTimeStopsCustomization::GetAssetDuration() const
{
	const UKzTimeStop* TimeStop = nullptr;
	return GetTimeStop(TimeStop) == FPropertyAccess::Success && TimeStop ? TOptional<float>(TimeStop->Duration) : TOptional<float>();
}

#undef LOCTEXT_NAMESPACE