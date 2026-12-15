// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Camera/KzCameraTypes.h"
#include "ScriptableTasks/ScriptableTask.h"
#include "ScriptableTask_PlayCameraImpulse.generated.h"

/** Task that plays camera impulses on the camera in view, such as a jolt when a wall falls. It finishes at once; the impulses play out on their own. */
UCLASS(DisplayName = "Play Camera Impulse", meta = (TaskCategory = "Gameplay|Camera"))
class KZGAMEPLAY_API UScriptableTask_PlayCameraImpulse : public UScriptableTask
{
	GENERATED_BODY()

public:
	/** Played on the camera in view, or on the one a blend goes to, if it has a camera rig. Running the task again starts them over. */
	UPROPERTY(EditAnywhere, Category = "Camera")
	TArray<FKzCameraImpulse> Impulses;

	virtual bool IsStoppable() const override { return false; }

protected:
	virtual void BeginTask() override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif
};