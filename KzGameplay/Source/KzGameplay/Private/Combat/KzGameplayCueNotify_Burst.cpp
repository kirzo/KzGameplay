// Copyright 2026 kirzo

#include "Combat/KzGameplayCueNotify_Burst.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Camera/KzCameraDirector.h"
#include "Combat/KzCombatTags.h"
#include "Combat/KzMeshShakeSubsystem.h"
#include "Components/DecalComponent.h"

namespace
{
	// A decal projects along its X and puts the top of its texture at its -Y
	void FaceInstigator(UDecalComponent* Decal, const FGameplayCueParameters& Parameters)
	{
		const AActor* Instigator = Parameters.Instigator.Get();
		if (!Decal || !Instigator)
		{
			return;
		}

		const FVector Into = Parameters.Normal.IsNearlyZero() ? Decal->GetForwardVector() : -Parameters.Normal;
		Decal->SetWorldRotation(FRotationMatrix::MakeFromXY(Into, -Instigator->GetActorForwardVector()).Rotator());
	}
}

bool UKzGameplayCueNotify_Burst::OnExecute_Implementation(AActor* Target, const FGameplayCueParameters& Parameters) const
{
	// Super's, to reach the decal it spawns
	FGameplayCueNotify_SpawnContext SpawnContext(Target ? Target->GetWorld() : GetWorld(), Target, Parameters);
	SpawnContext.SetDefaultSpawnCondition(&DefaultSpawnCondition);
	SpawnContext.SetDefaultPlacementInfo(&DefaultPlacementInfo);
	if (DefaultSpawnCondition.ShouldSpawn(SpawnContext))
	{
		FGameplayCueNotify_SpawnResult SpawnResult;
		BurstEffects.ExecuteEffects(SpawnContext, SpawnResult);
		if (bDecalFacesInstigator)
		{
			FaceInstigator(SpawnResult.DecalComponent, Parameters);
		}
		OnBurst(Target, Parameters, SpawnResult);

		// Like the burst's camera shake, only for a target the local player controls
		const bool bLocalTarget = !CameraImpulses.IsEmpty() && SpawnContext.FindLocalPlayerController(EGameplayCueNotify_LocallyControlledSource::TargetActor);
		if (UKzCameraDirector* Director = bLocalTarget ? UKzCameraDirector::Get(SpawnContext.World) : nullptr)
		{
			for (const FKzCameraImpulse& Impulse : CameraImpulses)
			{
				Director->PlayImpulse(GetClass(), Impulse);
			}
		}
	}

	if (MeshShakeAmplitude <= 0.0f || !Target || Target == Parameters.Instigator.Get())
	{
		return false;
	}

	const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	if (ASC && ASC->HasMatchingGameplayTag(KzTags::Combat::State_SuperArmor))
	{
		return false;
	}

	// The blow travels from its context's origin to the impact; without one, into the surface hit
	const FGameplayEffectContextHandle& Context = Parameters.EffectContext;
	const FVector Direction = Context.IsValid() && Context.HasOrigin() ? Parameters.Location - Context.GetOrigin() : -Parameters.Normal;
	UKzMeshShakeSubsystem::ShakeMesh(Target, Direction.GetSafeNormal(), MeshShakeAmplitude, MeshShakeDuration, MeshShakeFrequency);
	return false;
}