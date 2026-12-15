// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Abilities/KzEffectApplication.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "KzAnimNotifyState_GameplayEffect.generated.h"

/** Applies a gameplay effect to the mesh's owner as it opens and removes it as it closes, if it is still on. */
UCLASS(meta = (DisplayName = "Gameplay Effect Window"))
class KZGAMEPLAY_API UKzAnimNotifyState_GameplayEffect : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UKzAnimNotifyState_GameplayEffect();

	UPROPERTY(EditAnywhere, Category = "Gameplay Effect", meta = (ShowOnlyInnerProperties))
	FKzEffectApplication Effect;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};