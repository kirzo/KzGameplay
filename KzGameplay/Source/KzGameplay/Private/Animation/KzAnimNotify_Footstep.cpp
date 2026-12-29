// Copyright 2026 kirzo

#include "Animation/KzAnimNotify_Footstep.h"
#include "AbilitySystemGlobals.h"
#include "Characters/KzCharacterTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameplayCueManager.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

namespace
{
	// From a little above the foot, in case it sinks into the ground, to well below it
	constexpr float TraceAbove = 20.0f;
	constexpr float TraceBelow = 50.0f;
}

UKzAnimNotify_Footstep::UKzAnimNotify_Footstep()
	: Cue(KzTags::Character::GameplayCue_Footstep)
{
}

void UKzAnimNotify_Footstep::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::Notify(MeshComp, Animation, EventReference);

	if (MeshComp)
	{
		ExecuteCue(*MeshComp, Cue, MeshComp->GetSocketLocation(Foot));
	}
}

bool UKzAnimNotify_Footstep::FindGround(const USkeletalMeshComponent& Mesh, const FVector& Location, FHitResult& OutGround)
{
	const UWorld* World = Mesh.GetWorld();
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(KzFootstep), false, Mesh.GetOwner());
	QueryParams.bReturnPhysicalMaterial = true;
	return World && World->LineTraceSingleByChannel(OutGround, Location + FVector::UpVector * TraceAbove, Location - FVector::UpVector * TraceBelow, ECC_Visibility, QueryParams);
}

void UKzAnimNotify_Footstep::ExecuteCue(USkeletalMeshComponent& Mesh, FGameplayTag Cue, const FVector& Location)
{
	AActor* Owner = Mesh.GetOwner();
	UWorld* World = Mesh.GetWorld();
	if (!Owner || !World || !Cue.IsValid())
	{
		return;
	}

	FHitResult Hit;
	FGameplayCueParameters Parameters;
	Parameters.Instigator = Owner;
	Parameters.TargetAttachComponent = &Mesh;

	if (FindGround(Mesh, Location, Hit))
	{
		Parameters.Location = Hit.ImpactPoint;
		Parameters.Normal = Hit.ImpactNormal;
		Parameters.PhysicalMaterial = Hit.PhysMaterial.Get();
	}
	else if (World->IsPreviewWorld())
	{
		// The animation editors may have no floor to step on
		Parameters.Location = Location;
		Parameters.Normal = FVector::UpVector;
	}
	else
	{
		return;
	}

#if WITH_EDITOR
	if (World->IsPreviewWorld())
	{
		if (UGameplayCueManager* Manager = UAbilitySystemGlobals::Get().GetGameplayCueManager())
		{
			Manager->LoadNotifyForEditorPreview(Cue);
		}
	}
#endif

	UGameplayCueManager::ExecuteGameplayCue_NonReplicated(Owner, Cue, Parameters);
}

FString UKzAnimNotify_Footstep::GetNotifyName_Implementation() const
{
	return Foot.IsNone() ? TEXT("Footstep") : FString::Printf(TEXT("Footstep (%s)"), *Foot.ToString());
}