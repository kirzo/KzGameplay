// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "ScriptableTasks/ScriptableTask.h"
#include "ScriptableTask_SwitchToCamera.generated.h"

/**
 * Task that shows a camera through the camera director, blending from the current view, such as an arena's camera.
 * A camera with a camera rig becomes the gameplay camera; one without is a fixed shot. With Revert On Reset it is held until then, over
 * the camera zones around it.
 */
UCLASS(DisplayName = "Switch To Camera", meta = (TaskCategory = "Gameplay|Camera"))
class KZGAMEPLAY_API UScriptableTask_SwitchToCamera : public UScriptableTask
{
	GENERATED_BODY()

public:
	/** The camera to show, such as one placed in the level. */
	UPROPERTY(EditAnywhere, Category = "Camera")
	TObjectPtr<AActor> Camera;

	/** How it blends in, and back on reset. */
	UPROPERTY(EditAnywhere, Category = "Camera")
	FViewTargetTransitionParams Blend;

	/** If true, the camera stays until Reset() is called on this task: then the view goes to the camera of the zone the player is in, or else the latest one. */
	UPROPERTY(EditAnywhere, Category = "Camera")
	bool bRevertOnReset = false;

	/** Against the camera zones and the other cameras held. A zone takes the view only with a higher one; between two held, the highest wins, then the latest. */
	UPROPERTY(EditAnywhere, Category = "Camera", meta = (EditCondition = "bRevertOnReset", EditConditionHides))
	int32 Priority = 0;

	virtual bool IsStoppable() const override { return false; }

protected:
	virtual void BeginTask() override;
	virtual void ResetTask() override;

private:
#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif
};