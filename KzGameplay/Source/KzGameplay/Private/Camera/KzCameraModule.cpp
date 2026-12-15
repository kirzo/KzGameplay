// Copyright 2026 kirzo

#include "Camera/KzCameraModule.h"
#include "UObject/UObjectIterator.h"

UClass* UKzCameraModule::GetSlotClass() const
{
	UClass* Class = GetClass();
	while (Class->GetSuperClass() && Class->GetSuperClass() != UKzCameraModule::StaticClass())
	{
		Class = Class->GetSuperClass();
	}
	return Class;
}

#if WITH_EDITOR
TArray<UClass*> UKzCameraModule::GetImpulseClasses()
{
	TArray<UClass*> Classes;
	for (TObjectIterator<UClass> It; It; ++It)
	{
		UClass* Class = *It;
		// Blueprint skeleton classes have no code to answer GetStage
		if (Class->IsChildOf<UKzCameraModule>() && !Class->HasAnyClassFlags(CLASS_Abstract | CLASS_NewerVersionExists) && !Class->GetName().StartsWith(TEXT("SKEL_"))
			&& Class->GetDefaultObject<UKzCameraModule>()->GetStage() >= EKzCameraStage::Offset)
		{
			Classes.Add(Class);
		}
	}
	return Classes;
}
#endif

UWorld* UKzCameraModule::GetWorld() const
{
	if (IsTemplate()) return nullptr;
	return GetOuter() ? GetOuter()->GetWorld() : nullptr;
}
