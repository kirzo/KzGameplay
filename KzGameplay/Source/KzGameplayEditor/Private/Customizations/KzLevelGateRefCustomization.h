// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "IPropertyTypeCustomization.h"

class IPropertyHandle;
class SWidget;
struct FKzLevelNode;

/** A gate of the game's Level Graph as a dropdown. On an actor, only those of the level its map is. */
class FKzLevelGateRefCustomization : public IPropertyTypeCustomization
{
public:
	static TSharedRef<IPropertyTypeCustomization> MakeInstance() { return MakeShared<FKzLevelGateRefCustomization>(); }

	virtual void CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle, FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils) override;
	virtual void CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle, IDetailChildrenBuilder& ChildBuilder, IPropertyTypeCustomizationUtils& Utils) override {}

private:
	/** The gate picked, invalid for none; false when the objects edited have different ones. */
	bool GetPicked(FGuid& OutID) const;
	FText GetSelectedText() const;

	/** The map the object edited is placed in, as a package name; empty when it isn't in one. */
	FString GetMap() const;
	TSharedRef<SWidget> MakeMenu();
	void Pick(FGuid ID);

	TSharedPtr<IPropertyHandle> IDHandle;
};