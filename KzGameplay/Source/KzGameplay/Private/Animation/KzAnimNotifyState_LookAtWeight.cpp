// Copyright 2026 kirzo

#include "Animation/KzAnimNotifyState_LookAtWeight.h"
#include "Characters/KzLookAtComponent.h"

#include "Components/SkeletalMeshComponent.h"

namespace
{
	UKzLookAtComponent* FindLookAt(const USkeletalMeshComponent* MeshComp)
	{
		const AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
		return Owner ? Owner->FindComponentByClass<UKzLookAtComponent>() : nullptr;
	}
}

void UKzAnimNotifyState_LookAtWeight::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);

	if (UKzLookAtComponent* LookAt = FindLookAt(MeshComp))
	{
		LookAt->AddWeightLimit(this, Weight);
	}
}

void UKzAnimNotifyState_LookAtWeight::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);

	if (UKzLookAtComponent* LookAt = FindLookAt(MeshComp))
	{
		LookAt->RemoveWeightLimit(this);
	}
}

FString UKzAnimNotifyState_LookAtWeight::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("Look At Weight (%g)"), Weight);
}