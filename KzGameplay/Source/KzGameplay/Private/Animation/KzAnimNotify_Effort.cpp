// Copyright 2026 kirzo

#include "Animation/KzAnimNotify_Effort.h"
#include "Characters/KzBreathingComponent.h"

#include "Components/SkeletalMeshComponent.h"

void UKzAnimNotify_Effort::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	const AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	if (UKzBreathingComponent* Breathing = Owner ? Owner->FindComponentByClass<UKzBreathingComponent>() : nullptr)
	{
		Breathing->AddEffort(Amount);
	}
}

FString UKzAnimNotify_Effort::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("Effort (+%g)"), Amount);
}