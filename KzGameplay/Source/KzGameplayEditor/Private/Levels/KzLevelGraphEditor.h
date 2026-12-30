// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Core/KzValidationTypes.h"
#include "EditorUndoClient.h"
#include "Framework/Commands/Commands.h"
#include "Levels/KzLevelGraphModel.h"
#include "Toolkits/AssetEditorToolkit.h"

class AActor;
class FToolBarBuilder;
class IDetailsView;
class SDockTab;
class SKzLevelGraphTree;
class SKzLevelGraphView;
class SKzValidationPanel;
class SWidget;
class UKzLevelGraph;
struct FAssetData;
struct FPropertyChangedEvent;

class FKzLevelGraphEditorCommands : public TCommands<FKzLevelGraphEditorCommands>
{
public:
	FKzLevelGraphEditorCommands();

	virtual void RegisterCommands() override;

	TSharedPtr<FUICommandInfo> Validate;
	TSharedPtr<FUICommandInfo> Find;
	TSharedPtr<FUICommandInfo> FrameSelection;
	TSharedPtr<FUICommandInfo> FrameAll;
};

/** The editor of a Level Graph: its levels in 3D or in 2D, the list of them all, the details of what is selected and what Validate finds. */
class FKzLevelGraphEditor : public FAssetEditorToolkit, public FSelfRegisteringEditorUndoClient
{
public:
	static const FName AppId;

	static void CreateEditor(const EToolkitMode::Type Mode, const TSharedPtr<IToolkitHost>& Host, const TArray<UObject*>& Objects);

	virtual ~FKzLevelGraphEditor() override;

	void Initialize(const EToolkitMode::Type Mode, const TSharedPtr<IToolkitHost>& Host, UKzLevelGraph* Graph);

	/** Selects the gate and brings it into view. */
	void JumpToGate(const FGuid& GateID) { JumpTo(FKzLevelItem::Gate(GateID)); }

	virtual FName GetToolkitFName() const override;
	virtual FText GetBaseToolkitName() const override;
	virtual FString GetWorldCentricTabPrefix() const override;
	virtual FLinearColor GetWorldCentricTabColorScale() const override;
	virtual void RegisterTabSpawners(const TSharedRef<FTabManager>& InTabManager) override;
	virtual void UnregisterTabSpawners(const TSharedRef<FTabManager>& InTabManager) override;
	virtual void PostUndo(bool bSuccess) override;
	virtual void PostRedo(bool bSuccess) override;

private:
	void BindCommands();
	void FillToolbar(FToolBarBuilder& ToolbarBuilder);
	TSharedRef<SWidget> MakeView();
	TSharedRef<SWidget> MakeCameraMenu();
	TSharedRef<SWidget> MakeMenu(const FKzLevelItem& Item, const FVector& Location);

	void JumpTo(const FKzLevelItem& Item);

	/** Opens the map of a level, on the actor of a gate if it is one. */
	void OpenItem(const FKzLevelItem& Item);

	void Validate();
	void OnIssueActivated(const FKzValidationIssue& Issue);
	void OnModelChanged(bool bStructure);
	void OnDetailsChanged(const FPropertyChangedEvent& Event);

	/** Reads the maps again on the next tick, once whatever changed in them is done. */
	void RequestMaps();
	void OnActorChanged(AActor* Actor);
	void OnObjectChanged(UObject* Object, FPropertyChangedEvent& Event);

	TSharedPtr<FKzLevelGraphModel> Model;
	TSharedPtr<SKzLevelGraphView> View;
	TSharedPtr<SWidget> ViewPanel;
	TSharedPtr<SKzLevelGraphTree> Tree;
	TSharedPtr<IDetailsView> DetailsView;
	TSharedPtr<SKzValidationPanel> ValidationPanel;
	FTSTicker::FDelegateHandle MapsTicker;

	/** The change comes from the details panel, which already shows it. */
	bool bChangingDetails = false;
};