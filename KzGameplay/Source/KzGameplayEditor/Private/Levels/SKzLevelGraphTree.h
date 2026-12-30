// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Framework/SlateDelegates.h"
#include "Levels/KzLevelGraphModel.h"
#include "Widgets/SCompoundWidget.h"

class ITableRow;
class SSearchBox;
class STableViewBase;
template<typename ItemType> class STreeView;

/** Every level of a Level Graph, filed by its Label. Only the rows in sight exist, so it holds any number of them. */
class SKzLevelGraphTree : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnItemActivated, const FKzLevelItem&);

	SLATE_BEGIN_ARGS(SKzLevelGraphTree) {}
		/** Double click on a level. */
		SLATE_EVENT(FOnItemActivated, OnItemActivated)
		SLATE_EVENT(FOnContextMenuOpening, OnContextMenuOpening)
	SLATE_END_ARGS()

	virtual ~SKzLevelGraphTree() override;
	void Construct(const FArguments& InArgs, const TSharedRef<FKzLevelGraphModel>& InModel);

	void FocusSearch();

private:
	/** A level when it has one, and a folder otherwise. */
	struct FEntry
	{
		FString Name;
		FString Path;
		FGuid Level;

		/** The levels in it, or the gates of the level. */
		int32 Count = 0;
		bool bMap = true;
		FLinearColor Color = FLinearColor::White;
		TArray<TSharedPtr<FEntry>> Children;
	};
	using FEntryPtr = TSharedPtr<FEntry>;

	void OnModelChanged(bool bStructure);
	void Rebuild();
	bool PassesFilter(const FKzLevelNode& Level) const;

	/** Folders open but for those closed by hand; all of them while searching. */
	void ApplyExpansion(const TArray<FEntryPtr>& Items);
	void ShowSelection();
	bool FindSelected(const TArray<FEntryPtr>& Items, TArray<FEntryPtr>& OutEntries);
	TSharedRef<ITableRow> MakeRow(FEntryPtr Entry, const TSharedRef<STableViewBase>& Owner);
	FText GetFooter() const;

	TSharedPtr<FKzLevelGraphModel> Model;
	FOnItemActivated OnItemActivated;
	TSharedPtr<SSearchBox> SearchBox;
	TSharedPtr<STreeView<FEntryPtr>> TreeView;
	TArray<FEntryPtr> Roots;
	TSet<FString> ClosedFolders;
	FString Filter;
	int32 NumShown = 0;
	bool bRebuilding = false;

	/** The selection is changing from this list, which already shows it. */
	bool bSelecting = false;
};