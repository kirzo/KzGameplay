// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Abilities/KzEffectApplication.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "KzAnimNotify_ApplyGameplayEffect.generated.h"

/** Applies a gameplay effect to the mesh's owner, which lasts as long as the effect says. */
UCLASS(meta = (DisplayName = "Apply Gameplay Effect"))
class KZGAMEPLAY_API UKzAnimNotify_ApplyGameplayEffect : public UAnimNotify
{
	GENERATED_BODY()

public:
	UKzAnimNotify_ApplyGameplayEffect();

	UPROPERTY(EditAnywhere, Category = "Gameplay Effect", meta = (ShowOnlyInnerProperties))
	FKzEffectApplication Effect;

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};