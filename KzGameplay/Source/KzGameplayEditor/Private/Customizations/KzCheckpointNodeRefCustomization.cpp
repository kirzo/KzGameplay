// Copyright 2026 kirzo

#include "Customizations/KzCheckpointNodeRefCustomization.h"
#include "Checkpoint/KzCheckpointEditor.h"
#include "Checkpoint/KzCheckpointGraph.h"
#include "KzGameplayEditorStyle.h"

#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "PropertyCustomizationHelpers.h"
#include "PropertyHandle.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/STableRow.h"
#include "Widgets/Views/STreeView.h"

#define LOCTEXT_NAMESPACE "KzCheckpointNodeRefCustomization"

void FKzCheckpointNodeRefCustomization::CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle, FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils& Utils)
{
	IDHandle = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FKzCheckpointNodeRef, ID));

	HeaderRow
	.NameContent()
	[
		PropertyHandle->CreatePropertyNameWidget()
	]
	.ValueContent()
	.MinDesiredWidth(250.0f)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		[
			SAssignNew(ComboButton, SComboButton)
			.OnGetMenuContent(this, &FKzCheckpointNodeRefCustomization::MakeMenu)
			.ButtonContent()
			[
				SNew(STextBlock)
				.Font(IDetailLayoutBuilder::GetDetailFont())
				.Text(this, &FKzCheckpointNodeRefCustomization::GetSelectedText)
			]
		]
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(2.0f, 0.0f, 0.0f, 0.0f)
		[
			PropertyCustomizationHelpers::MakeBrowseButton(
				FSimpleDelegate::CreateSP(this, &FKzCheckpointNodeRefCustomization::ShowInGraph),
				LOCTEXT("ShowInGraph", "Show in the Checkpoint Graph"),
				TAttribute<bool>::CreateSP(this, &FKzCheckpointNodeRefCustomization::CanShowInGraph),
				false,
				FKzGameplayEditorStyle::Get().GetBrush(TEXT("ClassIcon.KzCheckpointGraph")))
		]
	];
}

bool FKzCheckpointNodeRefCustomization::GetPicked(FGuid& OutID) const
{
	FString Value;
	if (!IDHandle.IsValid() || IDHandle->GetValueAsFormattedString(Value) == FPropertyAccess::MultipleValues)
	{
		return false;
	}

	if (!FGuid::Parse(Value, OutID))
	{
		OutID.Invalidate();
	}
	return true;
}

bool FKzCheckpointNodeRefCustomization::CanShowInGraph() const
{
	FGuid ID;
	return GetPicked(ID);
}

void FKzCheckpointNodeRefCustomization::ShowInGraph()
{
	FGuid ID;
	if (GetPicked(ID))
	{
		KzCheckpointEditor::OpenGraph(ID);
	}
}

FText FKzCheckpointNodeRefCustomization::GetSelectedText() const
{
	FGuid ID;
	if (!GetPicked(ID))
	{
		return LOCTEXT("Multiple", "Multiple Values");
	}

	if (!ID.IsValid())
	{
		return LOCTEXT("None", "None");
	}

	const UKzCheckpointGraph* Graph = UKzCheckpointGraph::Get();
	const FKzCheckpointNode* Node = Graph ? Graph->FindCheckpoint(ID) : nullptr;
	return Node ? FText::FromString(Node->Label) : LOCTEXT("Missing", "Missing: not in the Checkpoint Graph");
}

void FKzCheckpointNodeRefCustomization::BuildItems(const FString& Filter)
{
	Roots.Reset();
	const UKzCheckpointGraph* Graph = UKzCheckpointGraph::Get();
	if (!Graph)
	{
		return;
	}

	const FKzGraphData& Data = Graph->GetData();
	for (int32 Index = 0; Index < Data.NumNodes(); ++Index)
	{
		const FKzCheckpointNode* Node = Data.GetNode<FKzCheckpointNode>(Index);
		if (!Node || Node->Label.IsEmpty() || (!Filter.IsEmpty() && !Node->Label.Contains(Filter)))
		{
			continue;
		}

		TArray<FString> Parts;
		Node->Label.ParseIntoArray(Parts, TEXT("."));
		TArray<TSharedPtr<FItem>>* Level = &Roots;
		FString Path;
		TSharedPtr<FItem> Item;
		for (const FString& Part : Parts)
		{
			Path = Path.IsEmpty() ? Part : Path + TEXT(".") + Part;
			TSharedPtr<FItem>* Found = Level->FindByPredicate([&Part](const TSharedPtr<FItem>& Each) { return Each->Name == Part; });
			Item = Found ? *Found : Level->Add_GetRef(MakeShared<FItem>(FItem{ Part, Path }));
			Level = &Item->Children;
		}
		if (Item.IsValid())
		{
			Item->ID = Data.GetNodeGuid(Index);
		}
	}

	TFunction<void(TArray<TSharedPtr<FItem>>&)> Sort = [&Sort](TArray<TSharedPtr<FItem>>& Items)
	{
		Items.Sort([](const TSharedPtr<FItem>& A, const TSharedPtr<FItem>& B) { return A->Name < B->Name; });
		for (const TSharedPtr<FItem>& Each : Items)
		{
			Sort(Each->Children);
		}
	};
	Sort(Roots);
}

TSharedRef<SWidget> FKzCheckpointNodeRefCustomization::MakeMenu()
{
	BuildItems(FString());

	auto ExpandAll = [this]()
	{
		TFunction<void(const TArray<TSharedPtr<FItem>>&)> Expand = [this, &Expand](const TArray<TSharedPtr<FItem>>& Items)
		{
			for (const TSharedPtr<FItem>& Each : Items)
			{
				TreeView->SetItemExpansion(Each, true);
				Expand(Each->Children);
			}
		};
		Expand(Roots);
	};

	TSharedRef<SWidget> Menu = SNew(SBox)
	.MinDesiredWidth(300.0f)
	.MaxDesiredHeight(420.0f)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(4.0f)
		[
			SNew(SSearchBox)
			.OnTextChanged_Lambda([this, ExpandAll](const FText& Text)
			{
				BuildItems(Text.ToString());
				TreeView->RequestTreeRefresh();
				ExpandAll();
			})
		]
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			SAssignNew(TreeView, STreeView<TSharedPtr<FItem>>)
			.TreeItemsSource(&Roots)
			.SelectionMode(ESelectionMode::Single)
			.OnGetChildren_Lambda([](TSharedPtr<FItem> Item, TArray<TSharedPtr<FItem>>& OutChildren) { OutChildren = Item->Children; })
			.OnGenerateRow_Lambda([](TSharedPtr<FItem> Item, const TSharedRef<STableViewBase>& Owner)
			{
				return SNew(STableRow<TSharedPtr<FItem>>, Owner)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Item->Name))
					.ToolTipText(FText::FromString(Item->Path))
					.ColorAndOpacity(Item->ID.IsValid() ? FSlateColor::UseForeground() : FSlateColor::UseSubduedForeground())
				];
			})
			.OnMouseButtonClick_Lambda([this](TSharedPtr<FItem> Item)
			{
				if (Item->ID.IsValid())
				{
					Pick(Item->ID);
				}
				else
				{
					TreeView->SetItemExpansion(Item, !TreeView->IsItemExpanded(Item));
				}
			})
		]
	];

	// Open at the checkpoint picked, if any.
	FGuid Current;
	if (GetPicked(Current) && Current.IsValid())
	{
		TFunction<bool(const TArray<TSharedPtr<FItem>>&)> ExpandTo = [this, &ExpandTo, &Current](const TArray<TSharedPtr<FItem>>& Items)
		{
			for (const TSharedPtr<FItem>& Each : Items)
			{
				if (Each->ID == Current)
				{
					TreeView->SetSelection(Each);
					return true;
				}
				if (ExpandTo(Each->Children))
				{
					TreeView->SetItemExpansion(Each, true);
					return true;
				}
			}
			return false;
		};
		ExpandTo(Roots);
	}
	return Menu;
}

void FKzCheckpointNodeRefCustomization::Pick(const FGuid& ID)
{
	IDHandle->SetValueFromFormattedString(ID.ToString(EGuidFormats::Digits));
	ComboButton->SetIsOpen(false);
}

#undef LOCTEXT_NAMESPACE