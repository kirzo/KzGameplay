// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "KzAnimNotifyState_LookAtWeight.generated.h"

/** Caps the owner's Look At while it lasts, such as during the swing of an attack. */
UCLASS(meta = (DisplayName = "Look At Weight"))
class KZGAMEPLAY_API UKzAnimNotifyState_LookAtWeight : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	/** The most it looks meanwhile: 0 turns it off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Look At", meta = (ClampMin = 0, ClampMax = 1))
	float Weight = 0.0f;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};