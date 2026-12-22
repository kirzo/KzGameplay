// Copyright 2026 kirzo

#include "Camera/ScriptableTask_SwitchToCamera.h"
#include "Camera/KzCameraDirector.h"
#include "GameFramework/Actor.h"

void UScriptableTask_SwitchToCamera::BeginTask()
{
	UKzCameraDirector* Director = UKzCameraDirector::Get(this);
	if (Director && IsValid(Camera))
	{
		if (bRevertOnReset)
		{
			Director->HoldCamera(this, Camera, Blend, Priority);
		}
		else
		{
			Director->SwitchTo(Camera, Blend, this);
		}
	}

	Finish();
}

void UScriptableTask_SwitchToCamera::ResetTask()
{
	if (UKzCameraDirector* Director = UKzCameraDirector::Get(this))
	{
		Director->ReleaseCamera(this, Blend);
	}
}

#if WITH_EDITOR
FText UScriptableTask_SwitchToCamera::GetDisplayTitle() const
{
	FString CameraName;
	if (!GetBindingDisplayText(GET_MEMBER_NAME_CHECKED(UScriptableTask_SwitchToCamera, Camera), CameraName))
	{
		CameraName = Camera ? Camera->GetActorLabel() : TEXT("None");
	}
	return FText::Format(INVTEXT("Switch To {0}"), FText::FromString(CameraName));
}
#endif