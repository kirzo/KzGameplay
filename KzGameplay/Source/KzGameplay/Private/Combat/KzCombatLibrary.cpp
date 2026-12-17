// Copyright 2026 kirzo

#include "Combat/KzCombatLibrary.h"
#include "Abilities/KzGameplayAbility_Block.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Combat/KzCombatSettings.h"
#include "Combat/KzCombatTags.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Equipment/KzEquipmentComponent.h"
#include "Factions/KzFactionLibrary.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameplayEffect.h"
#include "Items/Fragments/KzItemFragment_Defense.h"
#include "Items/Fragments/KzItemFragment_Equippable.h"
#include "Items/KzItemDefinition.h"

namespace
{
	/** The equipped Defense item whose angle, as GetAngle reads it, is widest, and that angle; zero without one. */
	float FindWidestDefense(const AActor& Holder, TFunctionRef<float(const UKzItemFragment_Defense&)> GetAngle, FKzHitDefense& OutDefense)
	{
		const UKzEquipmentComponent* Equipment = Holder.FindComponentByClass<UKzEquipmentComponent>();
		if (!Equipment)
		{
			return 0.0f;
		}

		float BestAngle = 0.0f;
		for (const FEquippedSlot& Slot : Equipment->GetSlots())
		{
			const UKzItemDefinition* Item = Slot.Instance.IsValid() ? Slot.Instance.ItemDef.Get() : nullptr;
			const UKzItemFragment_Defense* Defense = Item ? Item->FindFragmentByClass<UKzItemFragment_Defense>() : nullptr;
			const UKzItemFragment_Equippable* Equippable = Item ? Item->FindFragmentByClass<UKzItemFragment_Equippable>() : nullptr;
			// Put away, it defends nothing
			const float Angle = Defense && !(Equippable && Equipment->IsStowed(Slot, *Equippable)) ? GetAngle(*Defense) : 0.0f;
			if (Angle > BestAngle)
			{
				BestAngle = Angle;
				OutDefense.Item = Item;
				OutDefense.Component = Slot.Instance.SpawnedActor ? Slot.Instance.SpawnedActor->GetRootComponent() : Slot.Instance.SpawnedComponent.Get();
			}
		}
		return BestAngle;
	}

	/** That item, if From lies within its angle. */
	bool FindDefense(const AActor& Target, const FVector& From, TFunctionRef<float(const UKzItemFragment_Defense&)> GetAngle, FKzHitDefense& OutDefense)
	{
		FKzHitDefense Best;
		const float Angle = FindWidestDefense(Target, GetAngle, Best);
		if (Angle <= 0.0f || !UKzCombatLibrary::IsInFront(Target, From, Angle))
		{
			return false;
		}
		OutDefense = Best;
		return true;
	}

	/** Adds who a hit from Center could reach within Radius and that has an ability system: not friendly, invulnerable or dead. */
	void GatherAround(const AActor& Center, float Radius, TArray<AActor*, TInlineAllocator<4>>& InOutActors)
	{
		UWorld* World = Center.GetWorld();
		if (!World)
		{
			return;
		}

		FCollisionQueryParams Params(SCENE_QUERY_STAT(KzParryAround), false, &Center);
		TArray<FOverlapResult> Overlaps;
		World->OverlapMultiByObjectType(Overlaps, Center.GetActorLocation(), FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(Radius), Params);

		const bool bFriendlyFire = UKzCombatSettings::Get()->bFriendlyFire;
		FGameplayTagContainer Spared;
		Spared.AddTag(KzTags::Combat::State_Invulnerable);
		Spared.AddTag(KzTags::Combat::State_Dead);
		for (const FOverlapResult& Overlap : Overlaps)
		{
			AActor* Actor = Overlap.GetActor();
			const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor);
			if (!ASC || InOutActors.Contains(Actor) || ASC->HasAnyMatchingGameplayTags(Spared))
			{
				continue;
			}
			if (!bFriendlyFire && UKzFactionLibrary::GetAttitude(&Center, Actor) == EKzAttitude::Friendly)
			{
				continue;
			}
			InOutActors.Add(Actor);
		}
	}

	/**
	 * Direction is the blow's for its target; zero for the attacker's own reactions, which come from the defender. Magnitudes go only with the hit's
	 * own reaction.
	 */
	void SendReaction(AActor* Reactor, AActor* Instigator, FGameplayTag Reaction, const FKzComboHit& Hit, const FVector& Direction, float Damage, const UObject* SourceObject, const TMap<FGameplayTag, FKzFloatRange>* Magnitudes = nullptr)
	{
		UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Reactor);
		if (!ASC)
		{
			return;
		}

		FKzHitReactionTargetData* Data = new FKzHitReactionTargetData();
		Data->HitResult = Hit.Hit;
		Data->Direction = Direction;
		Data->Knockback = Hit.Knockback;
		if (Magnitudes)
		{
			for (const TPair<FGameplayTag, FKzFloatRange>& Magnitude : *Magnitudes)
			{
				Data->Magnitudes.Add(Magnitude.Key, Magnitude.Value.GetRandom());
			}
		}

		FGameplayEventData Payload;
		Payload.EventTag = Reaction;
		Payload.Instigator = Instigator;
		Payload.Target = Reactor;
		Payload.OptionalObject = SourceObject;
		Payload.InstigatorTags = Hit.AttackTags;
		Payload.EventMagnitude = Damage;
		Payload.TargetData = FGameplayAbilityTargetDataHandle(Data);

		FScopedPredictionWindow PredictionWindow(ASC, true);
		ASC->HandleGameplayEvent(Reaction, &Payload);
	}

	/** One of the attack's cues, at the point it hit and with the surface it hit. */
	void ExecuteImpactCue(UAbilitySystemComponent* ASC, FGameplayTag Cue, AActor* Attacker, const FKzComboHit& Hit, float Damage, const UObject* SourceObject)
	{
		if (!ASC || !Cue.IsValid())
		{
			return;
		}

		// The way the blow travels, for a Kz Burst's mesh shake: from a point behind the impact
		FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
		Context.AddInstigator(Attacker, Attacker);
		Context.AddOrigin(Hit.Hit.ImpactPoint - Hit.Direction);

		FGameplayCueParameters Parameters;
		Parameters.Location = Hit.Hit.ImpactPoint;
		Parameters.Normal = Hit.Hit.ImpactNormal;
		Parameters.Instigator = Attacker;
		Parameters.EffectCauser = Attacker;
		Parameters.SourceObject = SourceObject;
		Parameters.PhysicalMaterial = Hit.Hit.PhysMaterial.Get();
		Parameters.RawMagnitude = Damage;
		Parameters.AggregatedSourceTags = Hit.AttackTags;
		Parameters.EffectContext = Context;
		ASC->ExecuteGameplayCue(Cue, Parameters);
	}

	/** A defense cue, where the blow landed: the item may still face elsewhere, until the defender turns to the blow. */
	void ExecuteDefenseCue(UAbilitySystemComponent* ASC, FGameplayTag Cue, AActor* Attacker, const FKzComboHit& Hit, float Damage, const UObject* SourceObject)
	{
		if (!ASC || !Cue.IsValid())
		{
			return;
		}

		FGameplayCueParameters Parameters;
		Parameters.Location = Hit.Hit.ImpactPoint;
		Parameters.Normal = Hit.Hit.ImpactNormal;
		Parameters.TargetAttachComponent = Hit.Defense.Component.Get();
		Parameters.Instigator = Attacker;
		Parameters.EffectCauser = Attacker;
		Parameters.SourceObject = SourceObject;
		Parameters.RawMagnitude = Damage;
		Parameters.AggregatedSourceTags = Hit.AttackTags;
		ASC->ExecuteGameplayCue(Cue, Parameters);
	}
}

EKzHitResult UKzCombatLibrary::ResolveHit(const AActor* Attacker, const AActor* Target, const FGameplayTagContainer& AttackTags, float GuardDamage, FKzHitDefense& OutDefense)
{
	OutDefense = FKzHitDefense();
	if (Attacker && Target && !UKzCombatSettings::Get()->bFriendlyFire && UKzFactionLibrary::GetAttitude(Attacker, Target) == EKzAttitude::Friendly)
	{
		return EKzHitResult::Ignored;
	}

	const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	if (!ASC || !Attacker)
	{
		return EKzHitResult::Hit;
	}

	using namespace KzTags::Combat;
	if (ASC->HasMatchingGameplayTag(State_Invulnerable) && !AttackTags.HasTag(Attack_Undodgeable))
	{
		return EKzHitResult::Ignored;
	}

	const FVector From = Attacker->GetActorLocation();
	const bool bUnblockable = AttackTags.HasTag(Attack_Unblockable);
	if (!bUnblockable && ASC->HasMatchingGameplayTag(State_Parrying) && FindDefense(*Target, From, [](const UKzItemFragment_Defense& Defense) { return Defense.ParryAngle; }, OutDefense))
	{
		return EKzHitResult::Parried;
	}
	if (!bUnblockable && ASC->HasMatchingGameplayTag(State_Blocking) && FindDefense(*Target, From, [](const UKzItemFragment_Defense& Defense) { return Defense.BlockAngle; }, OutDefense))
	{
		const UKzItemFragment_Defense* Defense = OutDefense.Item ? OutDefense.Item->FindFragmentByClass<UKzItemFragment_Defense>() : nullptr;
		const UKzGameplayAbility_Block* Block = UKzGameplayAbility_Block::FindActive(Target);
		const bool bWornThrough = Defense && Block && Block->WouldBreak(*Defense, GuardDamage);
		return AttackTags.HasTag(Attack_GuardBreak) || bWornThrough ? EKzHitResult::GuardBroken : EKzHitResult::Blocked;
	}
	return EKzHitResult::Hit;
}

const UKzItemFragment_Defense* UKzCombatLibrary::FindHeldDefense(const AActor& Holder)
{
	FKzHitDefense Defense;
	const float Angle = FindWidestDefense(Holder, [](const UKzItemFragment_Defense& Each) { return Each.BlockAngle; }, Defense);
	return Angle > 0.0f && Defense.Item ? Defense.Item->FindFragmentByClass<UKzItemFragment_Defense>() : nullptr;
}

float UKzCombatLibrary::GetGuardWear(const AActor* Holder)
{
	return UKzGameplayAbility_Block::GetGuardWear(Holder);
}

FKzGuardInfo UKzCombatLibrary::GetGuard(const AActor* Holder)
{
	return UKzGameplayAbility_Block::GetGuard(Holder);
}

void UKzCombatLibrary::ApplyComboHit(AActor* Attacker, const FKzComboHit& Hit, TSubclassOf<UGameplayEffect> DamageEffect, float BaseDamage, const UObject* SourceObject)
{
	AActor* Target = Hit.Hit.GetActor();
	if (!Attacker || !Target)
	{
		return;
	}

	using namespace KzTags::Combat;
	UAbilitySystemComponent* AttackerASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Attacker);
	UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	const UKzItemFragment_Defense* Defense = Hit.Defense.Item ? Hit.Defense.Item->FindFragmentByClass<UKzItemFragment_Defense>() : nullptr;
	const float Damage = BaseDamage * Hit.DamageMultiplier;

	switch (Hit.Result)
	{
	case EKzHitResult::Hit:
	{
		const FGameplayTag HitReaction = Hit.Reaction.IsValid() ? Hit.Reaction : Reaction_Hit.GetTag();
		if (AttackerASC && TargetASC)
		{
			FGameplayEffectContextHandle Context = AttackerASC->MakeEffectContext();
			Context.AddHitResult(Hit.Hit);
			Context.AddSourceObject(SourceObject);
			const FGameplayEffectSpecHandle Spec = DamageEffect ? AttackerASC->MakeOutgoingSpec(DamageEffect, 1.0f, Context) : FGameplayEffectSpecHandle();
			if (Spec.IsValid())
			{
				Spec.Data->SetSetByCallerMagnitude(Data_Damage, Damage);
				// For what the damage sets off on the target, such as its death animation
				Spec.Data->AppendDynamicAssetTags(Hit.AttackTags);
				Spec.Data->AddDynamicAssetTag(HitReaction);
				AttackerASC->ApplyGameplayEffectSpecToTarget(*Spec.Data, TargetASC);
			}
			for (const FKzEffectApplication& Effect : Hit.Effects)
			{
				Effect.Apply(*AttackerASC, *TargetASC, Context);
			}
		}
		SendReaction(Target, Attacker, HitReaction, Hit, Hit.Direction, Damage, SourceObject, &Hit.ReactionMagnitudes);
		// Targets without an ability system still show the impact, through the attacker's.
		ExecuteImpactCue(TargetASC ? TargetASC : AttackerASC, Hit.ImpactCue, Attacker, Hit, Damage, SourceObject);
		ExecuteImpactCue(AttackerASC, Hit.AttackerCue, Attacker, Hit, Damage, SourceObject);
		break;
	}

	case EKzHitResult::Blocked:
		if (UKzGameplayAbility_Block* Block = UKzGameplayAbility_Block::FindActive(Target))
		{
			Block->WearGuard(Hit.GuardDamage);
		}
		SendReaction(Target, Attacker, Reaction_Block, Hit, Hit.Direction, Damage, SourceObject);
		if (const FGameplayTag BlockedReaction = !Hit.bOwnBlockedReaction && Defense && Defense->BlockedReaction.IsValid() ? Defense->BlockedReaction : Hit.BlockedReaction; BlockedReaction.IsValid())
		{
			SendReaction(Attacker, Target, BlockedReaction, Hit, FVector::ZeroVector, Damage, SourceObject);
		}
		ExecuteDefenseCue(TargetASC, Defense ? Defense->BlockCue : FGameplayTag(), Attacker, Hit, Damage, SourceObject);
		break;

	case EKzHitResult::GuardBroken:
		if (UKzGameplayAbility_Block* Block = Defense ? UKzGameplayAbility_Block::FindActive(Target) : nullptr)
		{
			Block->BreakGuard(*Defense);
		}
		SendReaction(Target, Attacker, Reaction_GuardBreak, Hit, Hit.Direction, Damage, SourceObject);
		ExecuteDefenseCue(TargetASC, Defense ? (Defense->GuardBreakCue.IsValid() ? Defense->GuardBreakCue : Defense->BlockCue) : FGameplayTag(), Attacker, Hit, Damage, SourceObject);
		break;

	case EKzHitResult::Parried:
	{
		const UKzGameplayAbility_Block* Block = UKzGameplayAbility_Block::FindActive(Target);
		TArray<AActor*, TInlineAllocator<4>> Parried;
		Parried.Add(Attacker);
		if (Block && Block->GetParryRadius() > 0.0f)
		{
			GatherAround(*Target, Block->GetParryRadius(), Parried);
		}

		// Those around were not making this attack
		FKzComboHit Around = Hit;
		Around.AttackTags.Reset();
		for (AActor* Each : Parried)
		{
			UAbilitySystemComponent* EachASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Each);
			if (Block && TargetASC && EachASC)
			{
				FGameplayEffectContextHandle Context = TargetASC->MakeEffectContext();
				Context.AddSourceObject(Hit.Defense.Item);
				for (const FKzEffectApplication& Effect : Block->GetParriedEffects())
				{
					Effect.Apply(*TargetASC, *EachASC, Context);
				}
			}
			SendReaction(Each, Target, Reaction_Parried, Each == Attacker ? Hit : Around, FVector::ZeroVector, Damage, SourceObject);
		}
		SendReaction(Target, Attacker, Reaction_Parry, Hit, Hit.Direction, Damage, SourceObject);
		ExecuteDefenseCue(TargetASC, Defense ? Defense->ParryCue : FGameplayTag(), Attacker, Hit, Damage, SourceObject);
		if (Defense && Defense->OnParry.TimeStop)
		{
			Defense->OnParry.TimeStop->Apply(Target, Parried, Defense->OnParry.GetDuration());
		}
		break;
	}

	default:
		break;
	}
}

FGameplayTag UKzCombatLibrary::GetDirectionTag(const AActor* Actor, const FVector& From)
{
	if (!Actor)
	{
		return FGameplayTag();
	}

	using namespace KzTags::Combat;
	const FVector Local = Actor->GetActorTransform().InverseTransformVectorNoScale(From - Actor->GetActorLocation());
	if (FMath::Abs(Local.X) >= FMath::Abs(Local.Y))
	{
		return Local.X >= 0.0 ? Direction_Front.GetTag() : Direction_Back.GetTag();
	}
	return Local.Y >= 0.0 ? Direction_Right.GetTag() : Direction_Left.GetTag();
}

bool UKzCombatLibrary::IsInFront(const AActor& Actor, const FVector& From, float Angle)
{
	const FVector ToFrom = (From - Actor.GetActorLocation()).GetSafeNormal2D();
	if (ToFrom.IsNearlyZero())
	{
		return true;
	}
	const FVector Forward = Actor.GetActorForwardVector().GetSafeNormal2D();
	return FVector::DotProduct(Forward, ToFrom) >= FMath::Cos(FMath::DegreesToRadians(Angle * 0.5f));
}

void UKzCombatLibrary::MoveBy(AActor& Actor, const FVector& Delta)
{
	const APawn* Pawn = Cast<APawn>(&Actor);
	UPawnMovementComponent* Movement = Pawn ? Pawn->GetMovementComponent() : nullptr;
	if (Movement && Movement->UpdatedComponent)
	{
		FHitResult Blocked;
		Movement->SafeMoveUpdatedComponent(Delta, Movement->UpdatedComponent->GetComponentQuat(), true, Blocked);
		if (Blocked.IsValidBlockingHit())
		{
			Movement->SlideAlongSurface(Delta, 1.0f - Blocked.Time, Blocked.Normal, Blocked);
		}
	}
	else
	{
		Actor.AddActorWorldOffset(Delta, true);
	}
}