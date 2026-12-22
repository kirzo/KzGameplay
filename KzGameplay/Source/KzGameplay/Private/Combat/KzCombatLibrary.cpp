// Copyright 2026 kirzo

#include "Combat/KzCombatLibrary.h"
#include "Abilities/KzCombatSet.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Combat/KzCombatSettings.h"
#include "Combat/KzCombatTags.h"
#include "Combat/KzDefenseGraph.h"
#include "Combat/KzDefenseNodes.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Factions/KzFactionLibrary.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameplayEffect.h"
#include "Items/KzItemDefinition.h"
#include "Items/Fragments/KzItemFragment_Defense.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "TimerManager.h"

namespace
{
	/** Adds who a hit from Center could reach within Radius and that has an ability system: not friendly, invulnerable or dead. */
	void GatherAround(const AActor& Center, float Radius, TArray<AActor*, TInlineAllocator<4>>& InOutActors)
	{
		UWorld* World = Center.GetWorld();
		if (!World)
		{
			return;
		}

		FCollisionQueryParams Params(SCENE_QUERY_STAT(KzDefenseAround), false, &Center);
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

		// The surface is what stopped the blow: the item's material, or without an item the one the hit found
		const UKzItemDefinition* Item = Hit.Defense.Item;
		const UKzItemFragment_Defense* ItemDefense = Item ? Item->FindFragmentByClass<UKzItemFragment_Defense>() : nullptr;

		FGameplayCueParameters Parameters;
		Parameters.PhysicalMaterial = Item ? (ItemDefense ? ItemDefense->PhysicalMaterial.Get() : nullptr) : Hit.Hit.PhysMaterial.Get();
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

	/** What a Defend node says follows a hit it stopped. */
	void ApplyDefense(const FKzDefenseNode_Defend& Defend, AActor* Attacker, const FKzComboHit& Hit, float Damage, const UObject* SourceObject)
	{
		using namespace KzTags::Combat;
		AActor* Target = Hit.Hit.GetActor();
		UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);

		TArray<AActor*, TInlineAllocator<4>> Attackers;
		Attackers.Add(Attacker);
		if (Defend.AroundRadius > 0.0f)
		{
			GatherAround(*Target, Defend.AroundRadius, Attackers);
		}

		if (TargetASC)
		{
			const TMap<FGameplayTag, float> Values = { { Data_Damage.GetTag(), Damage }, { Data_GuardDamage.GetTag(), Hit.GuardDamage } };
			FGameplayEffectContextHandle Context = TargetASC->MakeEffectContext();
			Context.AddSourceObject(Hit.Defense.Item ? static_cast<const UObject*>(Hit.Defense.Item.Get()) : static_cast<const UObject*>(Hit.Defense.Graph.Get()));
			for (const FKzEffectApplication& Effect : Defend.DefenderEffects)
			{
				Effect.Apply(*TargetASC, *TargetASC, Context, Values);
			}
			for (AActor* Each : Attackers)
			{
				UAbilitySystemComponent* EachASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Each);
				if (!EachASC)
				{
					continue;
				}
				for (const FKzEffectApplication& Effect : Defend.AttackerEffects)
				{
					Effect.Apply(*TargetASC, *EachASC, Context, Values);
				}
			}
		}

		const FGameplayTag* Own = Hit.AttackerReactions.Find(Hit.Defense.Tag);
		if (const FGameplayTag AttackerReaction = Own ? *Own : Defend.AttackerReaction; AttackerReaction.IsValid())
		{
			// Those around were not making this attack
			FKzComboHit Around = Hit;
			Around.AttackTags.Reset();
			for (AActor* Each : Attackers)
			{
				SendReaction(Each, Target, AttackerReaction, Each == Attacker ? Hit : Around, FVector::ZeroVector, Damage, SourceObject);
			}
		}

		if (Defend.DefenderReaction.IsValid())
		{
			SendReaction(Target, Attacker, Defend.DefenderReaction, Hit, Hit.Direction, Damage, SourceObject);
		}

		ExecuteDefenseCue(TargetASC, Defend.Cue, Attacker, Hit, Damage, SourceObject);

		// The defender's, the combo stops with its own, against those it already did in the attack
		if (Defend.TimeStop.TimeStop && Defend.Stops == EKzDefenseTimeStop::Attackers)
		{
			Defend.TimeStop.TimeStop->Apply(Target, Attackers, Defend.TimeStop.GetDuration());
		}
	}

	/** How far to the side something at Offset from what comes along Path has to move to be Reach away from it. */
	double GetSidestep(const FVector& Path, const FVector& Offset, double Reach)
	{
		const double Along = FVector::DotProduct(Offset, Path.GetSafeNormal2D());
		const double Side = FVector::DotProduct(Offset, FKzHitDirection::GetAside(Path, Offset));
		return FMath::Max(FMath::Sqrt(FMath::Max(FMath::Square(Reach) - FMath::Square(Along), 0.0)) - Side, 0.0);
	}

	/** How far along the period of the effect that brings Guard back is, where its timer runs; 0 while none counts. */
	float GetRecoveryProgress(const UAbilitySystemComponent& ASC)
	{
		const UWorld* World = ASC.GetWorld();
		if (!World)
		{
			return 0.0f;
		}

		FGameplayEffectQuery Query;
		Query.ModifyingAttribute = UKzCombatSet::GetGuardAttribute();
		const FTimerManager& Timers = World->GetTimerManager();
		for (const FActiveGameplayEffectHandle& Handle : ASC.GetActiveEffects(Query))
		{
			const FActiveGameplayEffect* Effect = ASC.GetActiveGameplayEffect(Handle);
			const float Period = Effect ? Effect->GetPeriod() : 0.0f;
			if (Period > 0.0f && !Effect->bIsInhibited && Timers.TimerExists(Effect->PeriodHandle))
			{
				return FMath::Clamp(1.0f - Timers.GetTimerRemaining(Effect->PeriodHandle) / Period, 0.0f, 1.0f);
			}
		}
		return 0.0f;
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

	FKzDefenseContext Context;
	Context.Attacker = Attacker;
	Context.Defender = Target;
	Context.AttackerASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Attacker);
	Context.DefenderASC = ASC;
	Context.AttackTags = AttackTags;
	Context.GuardDamage = GuardDamage;
	if (!UKzDefenseGraph::ResolveHit(Context, OutDefense))
	{
		return EKzHitResult::Hit;
	}

	const FKzDefenseNode_Defend* Defend = OutDefense.GetDefend();
	return Defend && Defend->bCounts ? EKzHitResult::Defended : EKzHitResult::Ignored;
}

float UKzCombatLibrary::GetGuardWear(const AActor* Holder)
{
	const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Holder);
	bool bFound = false;
	const float Max = ASC ? ASC->GetGameplayAttributeValue(UKzCombatSet::GetMaxGuardAttribute(), bFound) : 0.0f;
	return bFound && Max > 0.0f ? FMath::Clamp(1.0f - ASC->GetNumericAttribute(UKzCombatSet::GetGuardAttribute()) / Max, 0.0f, 1.0f) : 0.0f;
}

FKzGuardInfo UKzCombatLibrary::GetGuard(const AActor* Holder)
{
	FKzGuardInfo Info;
	const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Holder);
	bool bFound = false;
	const float Max = ASC ? ASC->GetGameplayAttributeValue(UKzCombatSet::GetMaxGuardAttribute(), bFound) : 0.0f;
	if (!bFound || Max <= 0.0f)
	{
		return Info;
	}

	using namespace KzTags::Combat;
	Info.Points = FMath::CeilToInt(Max);
	Info.Remaining = FMath::Clamp(ASC->GetNumericAttribute(UKzCombatSet::GetGuardAttribute()), 0.0f, Max);
	Info.bRaised = ASC->HasMatchingGameplayTag(State_Blocking);
	Info.bBroken = ASC->HasMatchingGameplayTag(State_GuardBroken);
	if (Info.bBroken)
	{
		float Left = 0.0f;
		float Duration = 0.0f;
		for (const TPair<float, float>& Each : ASC->GetActiveEffectsTimeRemainingAndDuration(FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(State_GuardBroken))))
		{
			if (Each.Key > Left)
			{
				Left = Each.Key;
				Duration = Each.Value;
			}
		}
		Info.BrokenProgress = Duration > 0.0f ? FMath::Clamp(1.0f - Left / Duration, 0.0f, 1.0f) : 1.0f;
	}
	else if (Info.Remaining < Max)
	{
		Info.Next = GetRecoveryProgress(*ASC);
	}
	return Info;
}

void UKzCombatLibrary::ApplyComboHit(AActor* Attacker, const FKzComboHit& Hit, const UObject* SourceObject)
{
	AActor* Target = Hit.Hit.GetActor();
	if (!Attacker || !Target)
	{
		return;
	}

	using namespace KzTags::Combat;
	UAbilitySystemComponent* AttackerASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Attacker);
	UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	const float Damage = Hit.Damage;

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
			const TSubclassOf<UGameplayEffect> DamageEffect = UKzCombatSettings::Get()->DamageEffect.LoadSynchronous();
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

	case EKzHitResult::Defended:
		if (const FKzDefenseNode_Defend* Defend = Hit.Defense.GetDefend())
		{
			ApplyDefense(*Defend, Attacker, Hit, Damage, SourceObject);
		}
		break;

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

void UKzCombatLibrary::PushAside(AActor& Mover, const FVector& Direction, FGameplayTag Reaction, TSet<TWeakObjectPtr<AActor>>& InOutPushed)
{
	const UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Mover.GetRootComponent());
	const UWorld* World = Mover.GetWorld();
	if (!Root || !World || Direction.GetSafeNormal2D().IsNearlyZero())
	{
		return;
	}

	const FCollisionQueryParams Params(SCENE_QUERY_STAT(KzPushAside), false, &Mover);
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Root->GetComponentLocation(), Root->GetComponentQuat(), FCollisionObjectQueryParams(ECC_Pawn), Root->GetCollisionShape(), Params);
	for (const FOverlapResult& Overlap : Overlaps)
	{
		APawn* Pawn = Cast<APawn>(Overlap.GetActor());
		UPrimitiveComponent* Body = Overlap.GetComponent();
		if (!Pawn || !Body || Body != Pawn->GetRootComponent() || Body->GetCollisionResponseToChannel(Root->GetCollisionObjectType()) != ECR_Block)
		{
			continue;
		}

		const FVector Offset = Pawn->GetActorLocation() - Mover.GetActorLocation();
		const FVector Aside = FKzHitDirection::GetAside(Direction, Offset);
		MoveBy(*Pawn, Aside * GetSidestep(Direction, Offset, Mover.GetSimpleCollisionRadius() + Pawn->GetSimpleCollisionRadius()));

		bool bPushedBefore = false;
		InOutPushed.Add(Pawn, &bPushedBefore);
		FKzHitDefense Defense;
		if (Reaction.IsValid() && !bPushedBefore && ResolveHit(&Mover, Pawn, FGameplayTagContainer(), 0.0f, Defense) == EKzHitResult::Hit)
		{
			FKzComboHit Push;
			Push.Hit = FHitResult(Pawn, Body, Pawn->GetActorLocation(), -Aside);
			SendReaction(Pawn, &Mover, Reaction, Push, Aside, 0.0f, nullptr);
		}
	}
}