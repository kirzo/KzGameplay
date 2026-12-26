// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "Camera/KzCameraTypes.h"
#include "KzCameraModule.generated.h"

/**
 * A piece of camera behaviour, added to a camera rig or to a layer (volume, marker, Blueprint).
 * Its kind is the class right below UKzCameraModule: in upper layers it replaces the module of its kind,
 * so a game subclass of a Kz module replaces that module instead of adding a new kind. In an impulse it adds to it.
 */
UCLASS(Abstract, DefaultToInstanced, EditInlineNew, Blueprintable, BlueprintType, CollapseCategories)
class KZGAMEPLAY_API UKzCameraModule : public UObject
{
	GENERATED_BODY()

public:
	/** Returns the pose changed by this module. */
	UFUNCTION(BlueprintNativeEvent, Category = "Camera Module")
	FKzCameraPose Evaluate(const FKzCameraContext& Context, const FKzCameraPose& Pose);

	UFUNCTION(BlueprintNativeEvent, Category = "Camera Module")
	EKzCameraStage GetStage() const;

	/** Modules that remember between frames get a copy per rig, so two cameras on the same layer don't share memory. */
	UFUNCTION(BlueprintNativeEvent, Category = "Camera Module")
	bool HasState() const;

	/**
	 * Takes over the memory of From, the module of its kind in effect right below it, as this one starts working in a layer:
	 * a new layer, or one weighing again after another hid it. Also From in the camera in view, as this camera takes over from it.
	 * An impulse's module always starts afresh.
	 * With no From, or one that never ran, it starts afresh.
	 */
	UFUNCTION(BlueprintNativeEvent, Category = "Camera Module")
	void InheritState(const UKzCameraModule* From);

	UClass* GetSlotClass() const;

#if WITH_EDITOR
	/** The kinds a camera impulse can play: those that adjust a camera already placed, from the Offset stage on. */
	UFUNCTION()
	static TArray<UClass*> GetImpulseClasses();
#endif

	/**
	 * Draws what its kind of module did this frame. The rig calls it on the top module of each kind that weighs, with the pose before
	 * and after the kind, blended over every layer: draw from them, not from the module's own state, which may not be the one in effect.
	 * The rig draws while the camera is selected in the editor, with Draw Debug, or with the camera debugger.
	 */
	virtual void DrawDebug(const FKzCameraContext& Context, const FKzCameraPose& In, const FKzCameraPose& Out) const {}

	virtual UWorld* GetWorld() const override;

protected:
	/** Class traits, set by each module's constructor; Blueprint modules override the getters instead. */
	EKzCameraStage Stage = EKzCameraStage::Position;
	bool bHasState = false;

	virtual FKzCameraPose Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose) { return Pose; }
	virtual EKzCameraStage GetStage_Implementation() const { return Stage; }
	virtual bool HasState_Implementation() const { return bHasState; }
	virtual void InheritState_Implementation(const UKzCameraModule* From) {}

private:
	friend class UKzCameraRigComponent;

	/** The rig update this copy last ran in. One that missed the last update inherits before running again. */
	uint32 LastUpdate = 0;
};
