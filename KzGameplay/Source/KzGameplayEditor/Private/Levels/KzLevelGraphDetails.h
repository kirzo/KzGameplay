// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "IDetailCustomization.h"
#include "Levels/KzLevelGraphModel.h"

class IDetailCategoryBuilder;
class FDetailWidgetRow;
class IPropertyHandle;
class SWidget;
struct FKzLevelGateEntry;

/** The details of what is selected in a Level Graph's editor: a level, a gate or a connection. With nothing selected, those of the graph. */
class FKzLevelGraphDetails : public IDetailCustomization
{
public:
	explicit FKzLevelGraphDetails(const TSharedRef<FKzLevelGraphModel>& InModel) : Model(InModel) {}

	virtual void CustomizeDetails(IDetailLayoutBuilder& Builder) override;

private:
	void AddGraph(IDetailLayoutBuilder& Builder);
	void AddLevel(IDetailLayoutBuilder& Builder, const FKzLevelNode& Level, const TSharedRef<IPropertyHandle>& Handle);
	void AddGate(IDetailLayoutBuilder& Builder, const FKzLevelNode& Level, const FKzLevelGateEntry& Gate, const TSharedRef<IPropertyHandle>& LevelHandle);
	void AddConnection(IDetailLayoutBuilder& Builder, const FKzLevelConnection& Connection, const TSharedRef<IPropertyHandle>& Handle);

	void AddTitle(IDetailCategoryBuilder& Category, const TAttribute<FText>& Title, const TAttribute<FText>& Subtitle, FName Icon, const TAttribute<FSlateColor>& Color) const;
	FDetailWidgetRow& AddText(IDetailCategoryBuilder& Category, const FText& Name, const TAttribute<FText>& Text) const;

	/** A row that does something when clicked, such as selecting what it names. */
	void AddLink(IDetailCategoryBuilder& Category, const FText& Text, const TAttribute<FText>& Extra, FName Icon, TFunction<void()> OnClicked) const;
	void AddLink(IDetailCategoryBuilder& Category, const FText& Text, const TAttribute<FText>& Extra, FName Icon, const FKzLevelItem& Item) const;
	void AddButton(IDetailCategoryBuilder& Category, const FText& Text, TFunction<void()> OnClicked) const;
	void AddWarning(IDetailCategoryBuilder& Category, const TAttribute<FText>& Text, const TAttribute<EVisibility>& Visibility, const FText& Fix, TFunction<void()> OnFix) const;
	TSharedRef<SWidget> MakeStartLevelMenu() const;

	TSharedRef<FKzLevelGraphModel> Model;
};