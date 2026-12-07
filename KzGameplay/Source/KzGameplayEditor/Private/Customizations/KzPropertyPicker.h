// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"

class IPropertyHandle;
class SWidget;

namespace KzPropertyPicker
{
	/** A dropdown of properties, each with the pill of its Blueprint type, as in My Blueprint. The button shows the picked name, with its pill while the property exists. */
	TSharedRef<SWidget> Make(TFunction<TArray<const FProperty*>()> GetOptions, TFunction<FName()> GetName, TFunction<const FProperty*()> GetPicked, TFunction<void(const FProperty*)> OnPicked);

	FName GetName(const TSharedPtr<IPropertyHandle>& Handle);

	/** The class of the object being edited, such as an Anim Blueprint's in its Class Defaults. */
	const UClass* GetOwnerClass(const TSharedPtr<IPropertyHandle>& Handle);
}