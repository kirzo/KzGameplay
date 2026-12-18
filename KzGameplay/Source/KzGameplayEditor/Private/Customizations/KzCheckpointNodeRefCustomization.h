// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "IPropertyTypeCustomization.h"

class IPropertyHandle;
class SComboButton;
class SWidget;
template<typename ItemType> class STreeView;

/** A checkpoint of the game's Checkpoint Graph as a dropdown: a tree of the Labels by their parts, with a search box, as gameplay tags pick. */
class FKzCheckpointNodeRefCustomization : public IPropertyTypeCustomization
{
public:
	static TSharedRef<IPropertyTypeCustomization> MakeInstance() { return MakeShared<FKzCheckpointNodeRefCustomization>(); }

	virtual void CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle, FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils) override;
	virtual void CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle, IDetailChildrenBuilder& ChildBuilder, IPropertyTypeCustomizationUtils& Utils) override {}

private:
	/** A part of a Label: a checkpoint when ID is valid, and the parent of those whose Labels go on. */
	struct FItem
	{
		FString Name;
		FString Path;
		FGuid ID;
		TArray<TSharedPtr<FItem>> Children;
	};

	/** The checkpoint picked, invalid for none; false when the objects edited have different ones. */
	bool GetPicked(FGuid& OutID) const;
	FText GetSelectedText() const;
	bool CanShowInGraph() const;
	void ShowInGraph();
	TSharedRef<SWidget> MakeMenu();
	void BuildItems(const FString& Filter);
	void Pick(const FGuid& ID);

	TSharedPtr<IPropertyHandle> IDHandle;
	TSharedPtr<SComboButton> ComboButton;
	TSharedPtr<STreeView<TSharedPtr<FItem>>> TreeView;
	TArray<TSharedPtr<FItem>> Roots;
};