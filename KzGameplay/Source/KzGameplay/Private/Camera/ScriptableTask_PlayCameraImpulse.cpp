// Copyright 2026 kirzo

#include "Camera/ScriptableTask_PlayCameraImpulse.h"
#include "Camera/KzCameraDirector.h"
#include "Camera/KzCameraModule.h"

void UScriptableTask_PlayCameraImpulse::BeginTask()
{
	if (UKzCameraDirector* Director = UKzCameraDirector::Get(this))
	{
		for (const FKzCameraImpulse& Impulse : Impulses)
		{
			Director->PlayImpulse(this, Impulse);
		}
	}

	Finish();
}

#if WITH_EDITOR
FText UScriptableTask_PlayCameraImpulse::GetDisplayTitle() const
{
	TArray<FString> Names;
	for (const FKzCameraImpulse& Impulse : Impulses)
	{
		if (Impulse.Module)
		{
			Names.Add(Impulse.Module->GetClass()->GetDisplayNameText().ToString());
		}
	}
	return Names.IsEmpty() ? INVTEXT("Play Camera Impulse") : FText::Format(INVTEXT("Camera Impulse: {0}"), FText::FromString(FString::Join(Names, TEXT(", "))));
}
#endif