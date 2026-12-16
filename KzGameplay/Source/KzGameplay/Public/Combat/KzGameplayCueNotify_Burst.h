// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Camera/KzCameraTypes.h"
#include "GameplayCueNotify_Burst.h"
#include "KzGameplayCueNotify_Burst.generated.h"

/**
 * A GCN Burst that can also shake the mesh of the actor it plays on, along the blow, such as a body taking a hit. Not the attacker's: its own cues,
 * and those of hits on what has no ability system, play on it and do not shake. Nor one with State.SuperArmor, which holds steady.
 * It can also turn its decal to where the instigator faces, as a footprint, and play a camera impulse for the local player.
 */
UCLASS(Blueprintable, meta = (DisplayName = "Kz Burst", ShortTooltip = "A GCN Burst that can also shake the target's mesh, turn its decal to the instigator's facing and play a camera impulse."))
class KZGAMEPLAY_API UKzGameplayCueNotify_Burst : public UGameplayCueNotify_Burst
{
	GENERATED_BODY()

protected:
	/** How far the mesh moves at first; zero does not shake it. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mesh Shake", meta = (DisplayName = "Amplitude", ClampMin = "0", Units = "Centimeters"))
	float MeshShakeAmplitude = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mesh Shake", meta = (DisplayName = "Duration", ClampMin = "0", Units = "Seconds"))
	float MeshShakeDuration = 0.15f;

	/** How many times a second it goes back and forth: low sways, high trembles. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mesh Shake", meta = (DisplayName = "Frequency", ClampMin = "0", Units = "Hertz"))
	float MeshShakeFrequency = 30.0f;

	/** Turns the decal so the top of its texture points where the instigator faces. Without it, only the surface orients the decal. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Decal", meta = (DisplayName = "Face Instigator"))
	bool bDecalFacesInstigator = false;

	/** Played on the camera in view when the local player controls the actor Played For names, such as a Push and a Shake on a parry. The same cue again starts them over. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera Impulse", meta = (DisplayName = "Impulses"))
	TArray<FKzCameraImpulse> CameraImpulses;

	/** Whose camera feels the impulses: the target's, such as a defender's on a parry, or the instigator's, such as an attacker's whose blow is blocked. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Camera Impulse", meta = (DisplayName = "Played For"))
	EGameplayCueNotify_LocallyControlledSource CameraImpulsesFor = EGameplayCueNotify_LocallyControlledSource::TargetActor;

	virtual bool OnExecute_Implementation(AActor* Target, const FGameplayCueParameters& Parameters) const override;
};