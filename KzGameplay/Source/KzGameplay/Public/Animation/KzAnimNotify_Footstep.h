// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "GameplayTagContainer.h"
#include "KzAnimNotify_Footstep.generated.h"

struct FHitResult;

/**
 * A foot touching the ground. Finds the ground under the foot and executes a gameplay cue there, on the owner and only locally, with the ground's
 * physical material, so a Burst can choose sounds, particles and decal by surface type. Nothing plays if there is no ground under the foot.
 */
UCLASS(meta = (DisplayName = "Footstep"))
class KZGAMEPLAY_API UKzAnimNotify_Footstep : public UAnimNotify
{
	GENERATED_BODY()

public:
	UKzAnimNotify_Footstep();

	/** Socket or bone of the foot. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (AnimNotifyBoneName = "true"))
	FName Foot;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (Categories = "GameplayCue"))
	FGameplayTag Cue;

	/** The ground under Location, with its physical material. False with no ground there. */
	static bool FindGround(const USkeletalMeshComponent& Mesh, const FVector& Location, FHitResult& OutGround);

	/** Executes a cue on the mesh's owner, only locally, on the ground under Location and with its physical material. Nothing plays with no ground there. */
	static void ExecuteCue(USkeletalMeshComponent& Mesh, FGameplayTag Cue, const FVector& Location);

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};