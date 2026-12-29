// Copyright 2026 kirzo

#include "Abilities/KzGameplayAbility_Slide.h"
#include "AbilitySystemComponent.h"
#include "Animation/KzAnimNotify_Footstep.h"
#include "Characters/KzCharacterTags.h"
#include "Combat/KzCombatTags.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

UKzGameplayAbility_Slide::UKzGameplayAbility_Slide()
	: Cue(KzTags::Character::GameplayCue_Slide)
{
	ActivationOwnedTags.AddTag(KzTags::Character::State_Sliding);
	ActivationBlockedTags.AddTag(KzTags::Combat::State_Dead);
}

bool UKzGameplayAbility_Slide::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	const ACharacter* Character = ActorInfo ? Cast<ACharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	return Movement && Movement->IsMovingOnGround() && Movement->Velocity.SizeSquared2D() >= FMath::Square(MinSpeed)
		&& Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags);
}

void UKzGameplayAbility_Slide::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo());
	if (!Character || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	Character->OnCharacterMovementUpdated.AddDynamic(this, &ThisClass::OnMovementUpdated);
	CueSurface.Reset();
	UpdateCue(*Character);
}

void UKzGameplayAbility_Slide::InputReleased(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo)
{
	Super::InputReleased(Handle, ActorInfo, ActivationInfo);
	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

void UKzGameplayAbility_Slide::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo()))
	{
		Character->OnCharacterMovementUpdated.RemoveDynamic(this, &ThisClass::OnMovementUpdated);
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UKzGameplayAbility_Slide::OnMovementUpdated(float DeltaSeconds, FVector OldLocation, FVector OldVelocity)
{
	ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo());
	const UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Movement || !Movement->IsMovingOnGround() || Movement->Velocity.SizeSquared2D() < FMath::Square(EndSpeed))
	{
		K2_EndAbility();
		return;
	}

	UpdateCue(*Character);
}

void UKzGameplayAbility_Slide::UpdateCue(ACharacter& Character)
{
	if (!Cue.IsValid() || !Character.GetMesh())
	{
		return;
	}

	// A gap in the ground, such as the edge of a step, keeps the surface it had
	FHitResult Ground;
	if (!UKzAnimNotify_Footstep::FindGround(*Character.GetMesh(), Character.GetMovementComponent()->GetActorFeetLocation(), Ground) && CueSurface.IsSet())
	{
		return;
	}

	const EPhysicalSurface Surface = UPhysicalMaterial::DetermineSurfaceType(Ground.PhysMaterial.Get());
	if (CueSurface == Surface)
	{
		return;
	}

	if (CueSurface.IsSet())
	{
		K2_RemoveGameplayCue(Cue);
	}
	CueSurface = Surface;

	FGameplayCueParameters Parameters;
	Parameters.Instigator = &Character;
	Parameters.TargetAttachComponent = Character.GetMesh();
	Parameters.PhysicalMaterial = Ground.PhysMaterial;
	K2_AddGameplayCueWithParams(Cue, Parameters);
}