// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "KzAnimNotify_Effort.generated.h"

/** Tires the owner at that frame, such as the swing of an attack, through its Breathing component. */
UCLASS(meta = (DisplayName = "Effort"))
class KZGAMEPLAY_API UKzAnimNotify_Effort : public UAnimNotify
{
	GENERATED_BODY()

public:
	/** Effort added, on the Breathing component's scale from 0 to 1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effort", meta = (ClampMin = 0, ClampMax = 1))
	float Amount = 0.1f;

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};