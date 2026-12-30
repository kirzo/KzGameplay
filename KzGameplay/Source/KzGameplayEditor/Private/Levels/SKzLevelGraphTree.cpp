// Copyright 2026 kirzo

#include "Levels/SKzLevelGraphTree.h"
#include "Levels/KzLevelGraph.h"
#include "KzGameplayEditorStyle.h"

#include "Framework/Application/SlateApplication.h"
#include "Styling/AppStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/STableRow.h"
#include "Widgets/Views/STreeView.h"

#define LOCTEXT_NAMESPACE "SKzLevelGraphTree"

SKzLevelGraphTree::~SKzLevelGraphTree()
{
	if (Model.IsValid())
	{
		Model->OnChanged.RemoveAll(this);
		Model->OnSelectionChanged.RemoveAll(this);
	}
}

void SKzLevelGraphTree::Construct(const FArguments& InArgs, const TSharedRef<FKzLevelGraphModel>& InModel)
{
	Model = InModel;
	OnItemActivated = InArgs._OnItemActivated;
	Model->OnChanged.AddSP(this, &SKzLevelGraphTree::OnModelChanged);
	Model->OnSelectionChanged.AddSP(this, &SKzLevelGraphTree::ShowSelection);

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(6.0f)
		[
			SAssignNew(SearchBox, SSearchBox)
			.HintText(LOCTEXT("SearchHint", "Search levels, gates, facts"))
			.OnTextChanged_Lambda([this](const FText& Text)
			{
				Filter = Text.ToString();
				Rebuild();
			})
		]
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			SAssignNew(TreeView, STreeView<FEntryPtr>)
			.TreeItemsSource(&Roots)
			.SelectionMode(ESelectionMode::Multi)
			.OnGenerateRow(this, &SKzLevelGraphTree::MakeRow)
			.OnGetChildren_Lambda([](FEntryPtr Entry, TArray<FEntryPtr>& OutChildren) { OutChildren = Entry->Children; })
			.OnIsSelectableOrNavigable_Lambda([](FEntryPtr Entry) { return Entry->Level.IsValid(); })
			.OnContextMenuOpening(InArgs._OnContextMenuOpening)
			.OnMouseButtonDoubleClick_Lambda([this](FEntryPtr Entry)
			{
				if (Entry->Level.IsValid())
				{
					OnItemActivated.ExecuteIfBound(FKzLevelItem::Level(Entry->Level));
				}
				else
				{
					TreeView->SetItemExpansion(Entry, !TreeView->IsItemExpanded(Entry));
				}
			})
			.OnExpansionChanged_Lambda([this](FEntryPtr Entry, bool bExpanded)
			{
				if (bRebuilding || !Filter.IsEmpty())
				{
					return;
				}
				if (bExpanded)
				{
					ClosedFolders.Remove(Entry->Path);
				}
				else
				{
					ClosedFolders.Add(Entry->Path);
				}
			})
			.OnSelectionChanged_Lambda([this](FEntryPtr, ESelectInfo::Type Info)
			{
				// Direct is this same list following the selection
				if (Info == ESelectInfo::Direct)
				{
					return;
				}
				TArray<FKzLevelItem> Items;
				for (const FEntryPtr& Entry : TreeView->GetSelectedItems())
				{
					if (Entry->Level.IsValid())
					{
						Items.Add(FKzLevelItem::Level(Entry->Level));
					}
				}
				TGuardValue<bool> Guard(bSelecting, true);
				Model->Select(Items);
			})
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("Brushes.Header"))
			.Padding(FMargin(10.0f, 5.0f))
			[
				SNew(STextBlock)
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				.Text(this, &SKzLevelGraphTree::GetFooter)
			]
		]
	];
	Rebuild();
}

void SKzLevelGraphTree::FocusSearch()
{
	FSlateApplication::Get().SetKeyboardFocus(SearchBox, EFocusCause::SetDirectly);
}

void SKzLevelGraphTree::OnModelChanged(bool bStructure)
{
	if (bStructure)
	{
		Rebuild();
	}
}

bool SKzLevelGraphTree::PassesFilter(const FKzLevelNode& Level) const
{
	if (Filter.IsEmpty() || Level.Label.Contains(Filter) || Level.DisplayName.ToString().Contains(Filter))
	{
		return true;
	}

	const auto HasFact = [this](const TMap<FGameplayTag, int32>& Facts)
	{
		for (const TPair<FGameplayTag, int32>& Fact : Facts)
		{
			if (Fact.Key.ToString().Contains(Filter))
			{
				return true;
			}
		}
		return false;
	};
	for (const FKzLevelGateEntry& Gate : Level.Gates)
	{
		if (Gate.Name.Contains(Filter))
		{
			return true;
		}
		for (const FKzLevelConnection& Connection : Model->GetGraph()->Connections)
		{
			if ((Connection.From == Gate.ID || Connection.To == Gate.ID) && (HasFact(Connection.RequiredFacts) || HasFact(Connection.Facts)))
			{
				return true;
			}
		}
	}
	return false;
}

void SKzLevelGraphTree::Rebuild()
{
	Roots.Reset();
	NumShown = 0;
	const UKzLevelGraph* Graph = Model->GetGraph();
	if (!Graph)
	{
		return;
	}

	TMap<FString, FEntryPtr> Folders;
	for (const FKzLevelNode& Level : Graph->Levels)
	{
		if (!PassesFilter(Level))
		{
			continue;
		}
		++NumShown;

		TArray<FString> Parts;
		Level.GetFolder().ParseIntoArray(Parts, TEXT("."));
		TArray<FEntryPtr>* Siblings = &Roots;
		FString Path;
		for (const FString& Part : Parts)
		{
			Path = Path.IsEmpty() ? Part : Path + TEXT(".") + Part;
			FEntryPtr& Folder = Folders.FindOrAdd(Path);
			if (!Folder.IsValid())
			{
				Folder = MakeShared<FEntry>();
				Folder->Name = Part;
				Folder->Path = Path;
				Folder->Color = Model->GetColor(Level);
				Siblings->Add(Folder);
			}
			++Folder->Count;
			Siblings = &Folder->Children;
		}

		const FKzLevelSpot* Spot = Model->FindLevelSpot(Level.ID);
		const FEntryPtr Entry = MakeShared<FEntry>();
		Entry->Name = Level.GetPlaceName().ToString();
		Entry->Path = Level.Label;
		Entry->Level = Level.ID;
		Entry->Count = Level.Gates.Num();
		Entry->bMap = Spot && Spot->Map.bExists;
		Entry->Color = Model->GetColor(Level);
		Siblings->Add(Entry);
	}

	const auto Sort = [](TArray<FEntryPtr>& Items)
	{
		Items.Sort([](const FEntryPtr& A, const FEntryPtr& B)
		{
			return A->Level.IsValid() != B->Level.IsValid() ? !A->Level.IsValid() : A->Name < B->Name;
		});
	};
	Sort(Roots);
	for (const TPair<FString, FEntryPtr>& Folder : Folders)
	{
		Sort(Folder.Value->Children);
	}

	{
		TGuardValue<bool> Guard(bRebuilding, true);
		ApplyExpansion(Roots);
		ShowSelection();
	}
	TreeView->RequestTreeRefresh();
}

void SKzLevelGraphTree::ApplyExpansion(const TArray<FEntryPtr>& Items)
{
	for (const FEntryPtr& Entry : Items)
	{
		if (!Entry->Level.IsValid())
		{
			TreeView->SetItemExpansion(Entry, !Filter.IsEmpty() || !ClosedFolders.Contains(Entry->Path));
			ApplyExpansion(Entry->Children);
		}
	}
}

bool SKzLevelGraphTree::FindSelected(const TArray<FEntryPtr>& Items, TArray<FEntryPtr>& OutEntries)
{
	bool bFound = false;
	for (const FEntryPtr& Entry : Items)
	{
		if (Entry->Level.IsValid() && Model->IsSelected(FKzLevelItem::Level(Entry->Level)))
		{
			OutEntries.Add(Entry);
			bFound = true;
		}
		else if (FindSelected(Entry->Children, OutEntries))
		{
			// Only a new selection opens folders, or any change would open those closed by hand
			if (!bRebuilding)
			{
				TreeView->SetItemExpansion(Entry, true);
			}
			bFound = true;
		}
	}
	return bFound;
}

void SKzLevelGraphTree::ShowSelection()
{
	if (bSelecting)
	{
		return;
	}

	TArray<FEntryPtr> Entries;
	FindSelected(Roots, Entries);
	TreeView->ClearSelection();
	if (!Entries.IsEmpty())
	{
		TreeView->SetItemSelection(Entries, true, ESelectInfo::Direct);
		if (!bRebuilding)
		{
			TreeView->RequestScrollIntoView(Entries[0]);
		}
	}
}

TSharedRef<ITableRow> SKzLevelGraphTree::MakeRow(FEntryPtr Entry, const TSharedRef<STableViewBase>& Owner)
{
	const bool bFolder = !Entry->Level.IsValid();
	const TWeakPtr<STreeView<FEntryPtr>> Tree = TreeView;

	const TSharedRef<SHorizontalBox> Content = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(0.0f, 3.0f, 6.0f, 3.0f)
		[
			SNew(SImage)
			.DesiredSizeOverride(FVector2D(16.0, 16.0))
			.ColorAndOpacity(Entry->Color)
			.Image_Lambda([Entry, bFolder, Tree]()
			{
				if (!bFolder)
				{
					return FKzGameplayEditorStyle::Get().GetBrush("KzGameplay.LevelGraph.3D");
				}
				const TSharedPtr<STreeView<FEntryPtr>> View = Tree.Pin();
				return FAppStyle::GetBrush(View.IsValid() && View->IsItemExpanded(Entry) ? "Icons.FolderOpen" : "Icons.FolderClosed");
			})
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Entry->Name))
			.HighlightText_Lambda([this]() { return FText::FromString(Filter); })
		];

	const TSharedRef<SWidget> Count = SNew(STextBlock)
		.Text(FText::AsNumber(Entry->Count))
		.ToolTipText(bFolder ? LOCTEXT("LevelCount", "Levels in it") : LOCTEXT("GateCount", "Its gates"))
		.ColorAndOpacity(FSlateColor::UseSubduedForeground());

	if (bFolder)
	{
		Content->AddSlot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(6.0f, 0.0f)[Count];
		Content->AddSlot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(0.0f, 0.0f, 4.0f, 0.0f)
		[
			SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.ContentPadding(FMargin(2.0f, 0.0f))
			.ToolTipText(LOCTEXT("ToggleVisible", "Shows or hides these levels in the graph. Nothing is saved."))
			.OnClicked_Lambda([this, Path = Entry->Path]()
			{
				Model->SetFolderHidden(Path, !Model->IsFolderHidden(Path));
				return FReply::Handled();
			})
			[
				SNew(SImage)
				.DesiredSizeOverride(FVector2D(14.0, 14.0))
				.ColorAndOpacity(FSlateColor::UseSubduedForeground())
				.Image_Lambda([this, Path = Entry->Path]() { return FAppStyle::GetBrush(Model->IsFolderHidden(Path) ? "Icons.Hidden" : "Icons.Visible"); })
			]
		];
	}
	else
	{
		Content->AddSlot()
		.FillWidth(1.0f)
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Center)
		.Padding(6.0f, 0.0f)
		[
			SNew(SImage)
			.Visibility(Entry->bMap ? EVisibility::Hidden : EVisibility::Visible)
			.ToolTipText(LOCTEXT("NoMap", "It has no map"))
			.DesiredSizeOverride(FVector2D(14.0, 14.0))
			.Image(FAppStyle::GetBrush("Icons.WarningWithColor"))
		];
		Content->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 8.0f, 0.0f)[Count];
	}

	return SNew(STableRow<FEntryPtr>, Owner)
		.ToolTipText(FText::FromString(Entry->Path))
		[
			Content
		];
}

FText SKzLevelGraphTree::GetFooter() const
{
	const UKzLevelGraph* Graph = Model->GetGraph();
	const int32 Levels = Graph ? Graph->Levels.Num() : 0;
	return NumShown != Levels
		? FText::Format(LOCTEXT("FooterFiltered", "{0} of {1} levels"), NumShown, Levels)
		: FText::Format(LOCTEXT("Footer", "{0} {0}|plural(one=level,other=levels), {1} {1}|plural(one=connection,other=connections)"), Levels, Graph ? Graph->Connections.Num() : 0);
}

#undef LOCTEXT_NAMESPACE