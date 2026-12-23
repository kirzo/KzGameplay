// Copyright 2026 kirzo

#include "Combat/KzComboInstance.h"
#include "Abilities/KzCombatSet.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/KzAnimationSource.h"
#include "Collision/KzGJK.h"
#include "Combat/KzCombatDebug.h"
#include "Combat/KzCombatLibrary.h"
#include "Combat/KzCombatNotifies.h"
#include "Combat/KzCombatTags.h"
#include "Combat/KzComboGraph.h"
#include "Combat/KzComboNodes.h"
#include "Combat/KzDefenseNodes.h"
#include "Combat/KzTimeStop.h"
#include "Components/KzShapeComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Input/KzInputHandlerComponent.h"
#include "Input/KzInputTags.h"
#include "Items/KzItemDefinition.h"
#include "KzDrawDebugHelpers.h"
#include "Kismet/KzSystemLibrary.h"
#include "Math/Geometry/Shapes/KzBox.h"
#include "Misc/ScopeExit.h"
#include "Scoring/KzTargetScoringLibrary.h"
#include "Sensors/KzSensorComponent.h"
#include "Sensors/KzSensorTags.h"
#include "UObject/ObjectKey.h"

namespace
{
	TAutoConsoleVariable<bool> CVarDrawHitboxes(TEXT("kz.Combo.DrawHitboxes"), false, TEXT("Draws combo hitboxes as they sweep: green, red where they hit."));

#if WITH_GAMEPLAY_DEBUGGER
	/** Per user, the last search of its attacks. */
	TMap<TObjectKey<AActor>, FKzTargetingRecord> TargetingRecords;
#endif

	constexpr int32 MaxBranchSteps = 16;

	FVector Flatten(const FVector& Vector)
	{
		return FVector(Vector.X, Vector.Y, 0.0);
	}

	/** The node an output leads to past any branches on the way, or INDEX_NONE. A loop of branches, which validation reports, leads nowhere. */
	int32 FollowOutput(const FKzGraphData& Data, int32 Node, FName Output, const FKzComboBranchContext& Branch)
	{
		for (int32 Step = 0; Step < MaxBranchSteps; ++Step)
		{
			const int32 Index = Data.FindOutput(Node, Output);
			const TConstArrayView<FKzGraphLink> Links = Index != INDEX_NONE ? Data.GetLinks(Node, Index) : TConstArrayView<FKzGraphLink>();
			if (Links.IsEmpty())
			{
				return INDEX_NONE;
			}

			Node = Links[0].Node;
			const FKzComboNode_Branch* BranchNode = Data.GetNode<FKzComboNode_Branch>(Node);
			if (!BranchNode)
			{
				return Node;
			}

			// An output left unlinked gives way to the branch's fallback, such as Default.
			FName Fallback;
			Output = BranchNode->PickOutput(Branch, Fallback);
			const int32 Picked = Data.FindOutput(Node, Output);
			if (!Fallback.IsNone() && (Picked == INDEX_NONE || Data.GetLinks(Node, Picked).IsEmpty()))
			{
				Output = Fallback;
			}
		}
		return INDEX_NONE;
	}

	/** Whether Shape, swept from Start to End, meets the component the hit found: a shape component as it is, anything else by its bounds. */
	bool SweepReaches(const FKzShapeInstance& Shape, const FVector& Start, const FVector& End, const FQuat& Rotation, const FHitResult& Hit)
	{
		const UPrimitiveComponent* Component = Hit.GetComponent();
		if (!Component)
		{
			return true;
		}

		if (const UKzShapeComponent* KzShape = Cast<UKzShapeComponent>(Component))
		{
			return Kz::GJK::SweepIntersect(Shape, Start, End, Rotation, KzShape->Shape * KzShape->GetComponentScale(), Component->GetComponentLocation(), Component->GetComponentQuat());
		}
		if (Component->IsA<UShapeComponent>())
		{
			return Kz::GJK::SweepIntersect(Shape, Start, End, Rotation, FKzShapeInstance::MakeFromCollisionShape(Component->GetCollisionShape()), Component->GetComponentLocation(), Component->GetComponentQuat());
		}
		return Kz::GJK::SweepIntersect(Shape, Start, End, Rotation, FKzShapeInstance::Make<FKzBox>(Component->Bounds.BoxExtent), Component->Bounds.Origin, FQuat::Identity);
	}
}

UKzComboInstance* UKzComboInstance::StartCombo(UKzComboGraph* Combo, const FKzComboContext& Context, FGameplayTag Input, FVector Direction)
{
	if (!Combo || !Context.Mesh)
	{
		return nullptr;
	}

	const FKzGraphData& Data = Combo->GetData();
	const int32 Entry = Data.FindEntry(Input.GetTagName());
	if (Entry == INDEX_NONE)
	{
		return nullptr;
	}

	UKzComboInstance* Instance = NewObject<UKzComboInstance>(Context.User ? static_cast<UObject*>(Context.User) : GetTransientPackage());
	Instance->Combo = Combo;
	Instance->Context = Context;
	Instance->Sensor = UKzSystemLibrary::FindComponentByGameplayTag<UKzSensorComponent>(Context.User, KzTags::Sensor::Targeting);

	const int32 First = FollowOutput(Data, Entry, Input.GetTagName(), Instance->MakeBranchContext());
	if (First == INDEX_NONE)
	{
		return nullptr;
	}

	Instance->bRunning = true;
	return Instance->PlayAttack(First, Direction) ? Instance : nullptr;
}

void UKzComboInstance::Press(FGameplayTag Input, FVector Direction)
{
	if (!bRunning)
	{
		return;
	}

	if (!ComboWindows.IsEmpty())
	{
		Chain(Input, Direction);
		return;
	}

	KeptInput = Input;
	KeptDirection = Direction;
	KeptAt = Clock;
	bKeptInHitWindow = HitWindows > 0;
}

void UKzComboInstance::Stop(float BlendOut)
{
	if (Play)
	{
		Play->Stop(BlendOut);
	}
	End(true);
}

UWorld* UKzComboInstance::GetWorld() const
{
	return Context.Mesh ? Context.Mesh->GetWorld() : nullptr;
}

void UKzComboInstance::Tick(float DeltaTime)
{
	const float UserDeltaTime = DeltaTime * (Context.User ? Context.User->CustomTimeDilation : 1.0f);
	Clock += UserDeltaTime;

	UpdateFacing(UserDeltaTime);
	UpdateWarp(UserDeltaTime);
#if WITH_GAMEPLAY_DEBUGGER
	if (KzCombatDebug::IsDrawing())
	{
		KzCombatDebug::DrawAttack(*this);
	}
#endif
	if (HitWindows > 0)
	{
		SweepHitboxes();
	}
}

TStatId UKzComboInstance::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UKzComboInstance, STATGROUP_Tickables);
}

bool UKzComboInstance::PlayAttack(int32 NodeIndex, const FVector& Direction)
{
	const FKzComboNode_Attack* Attack = Combo->GetData().GetNode<FKzComboNode_Attack>(NodeIndex);
	FKzAnimationContext AnimationContext;
	AnimationContext.Mesh = Context.Mesh;
	AnimationContext.User = Context.User;
	AnimationContext.Item = Context.Item;

	// The attack playing gives way to it, so only the new one is heard from now on.
	const TSharedPtr<FKzAnimationPlay> NewPlay = Attack && Attack->Animation ? Attack->Animation->Play(AnimationContext) : nullptr;
	if (!NewPlay)
	{
		End(true);
		return false;
	}

	Play = NewPlay;
	Node = NodeIndex;
	AttackPlays++;
	bHit = false;
	CloseComboWindows();
	HitWindows = 0;
	bOpenedHitWindow = false;
	bTurnsInWindows = Play->Notifies.ContainsByPredicate([](const FKzAnimationNotifySpan& Span)
	{
		const UKzAnimNotifyState_RotationWindow* Window = Cast<UKzAnimNotifyState_RotationWindow>(Span.Notify);
		return Window && Window->Towards == EKzRotationTowards::Target;
	});
	RotationWindow.Reset();
	HitWindow.Reset();
	KeptInput = FGameplayTag();
	SetWarp(nullptr, 0.0f);
	HitActors.Reset();
	PreviousParents.Init(TOptional<FTransform>(), Attack->Hitboxes.Num());
	SetCancelWindows(0);

	FacingDirection = Flatten(Direction.IsNearlyZero() && Context.User ? Context.User->GetActorForwardVector() : Direction);
	Target = FindTarget(FacingDirection);
	if (AActor* Targeted = Target.Get(); Targeted && Context.User)
	{
		FGameplayEventData Payload;
		Payload.EventTag = KzTags::Combat::Combat_Targeted;
		Payload.Instigator = Context.User;
		Payload.Target = Targeted;
		UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(Targeted, KzTags::Combat::Combat_Targeted, Payload);
	}
	UpdateFacing(0.0f);

	Play->OnNotify.AddUObject(this, &UKzComboInstance::OnNotify);
	Play->OnEnded.AddUObject(this, &UKzComboInstance::OnAttackEnded);
	return true;
}

bool UKzComboInstance::Chain(FGameplayTag Input, const FVector& Direction)
{
	const int32 Next = GetAttack() ? FollowOutput(Combo->GetData(), Node, Input.GetTagName(), MakeBranchContext()) : INDEX_NONE;
	return Next != INDEX_NONE && PlayAttack(Next, Direction);
}

FKzComboBranchContext UKzComboInstance::MakeBranchContext() const
{
	FKzComboBranchContext Branch;
	const UKzAnimNotifyState_ComboWindow* Window = ComboWindows.IsEmpty() ? nullptr : ComboWindows.Last().Get();
	Branch.Window = Window ? Window->Window : FGameplayTag();
	Branch.bHit = bHit;
	if (Node == INDEX_NONE && !Context.StartTags.IsEmpty())
	{
		Branch.AttackerTags = Context.StartTags;
	}
	else if (const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Context.User))
	{
		Branch.AttackerTags = ASC->GetOwnedGameplayTags();
	}
	return Branch;
}

void UKzComboInstance::OnNotify(const UKzAnimationNotifyState* Notify, bool bBegin, float Duration)
{
	if (const UKzAnimNotifyState_HitWindow* Window = Cast<UKzAnimNotifyState_HitWindow>(Notify))
	{
		// Each window hits each target once, sweeping from where it opens, and once more as it closes, for the stretch since the last tick.
		if (bBegin)
		{
			HitWindows++;
			bOpenedHitWindow = true;
			HitWindow = Window;
			bKeptInHitWindow = true;
			HitActors.Reset();
			PreviousParents.Init(TOptional<FTransform>(), PreviousParents.Num());
			SweepHitboxes();
		}
		else
		{
			const int32 Playing = Node;
			SweepHitboxes();
			if (bRunning && Node == Playing)
			{
				HitWindows = FMath::Max(HitWindows - 1, 0);
			}
		}
		return;
	}

	if (const UKzAnimNotifyState_ComboWindow* ComboWindow = Cast<UKzAnimNotifyState_ComboWindow>(Notify))
	{
		SetComboWindow(*ComboWindow, bBegin);

		// Whatever was kept is this window's or nobody's, so no press carries past it to a later one.
		if (bBegin && KeptInput.IsValid())
		{
			const FGameplayTag Input = KeptInput;
			KeptInput = FGameplayTag();
			if (Clock - KeptAt <= ComboWindow->GetInputBuffer() && (ComboWindow->bBufferDuringHitWindows || !bKeptInHitWindow))
			{
				Chain(Input, KeptDirection);
			}
		}
		return;
	}

	// Only those open to abilities: moving cancels by itself, from the window.
	if (const UKzAnimNotifyState_CancelWindow* CancelWindow = Cast<UKzAnimNotifyState_CancelWindow>(Notify))
	{
		if (CancelWindow->bAbilities)
		{
			SetCancelWindows(FMath::Max(CancelWindows + (bBegin ? 1 : -1), 0));

			// Last, since what it lets in may cut the combo right here
			if (bBegin)
			{
				CancelWindow->ReplayInput(Context.User);
			}
		}
		return;
	}

	if (const UKzAnimNotifyState_RotationWindow* Rotation = Cast<UKzAnimNotifyState_RotationWindow>(Notify))
	{
		if (bBegin && Rotation->Towards == EKzRotationTowards::Target)
		{
			RotationWindow = Rotation;
		}
		else if (RotationWindow == Rotation)
		{
			RotationWindow.Reset();
		}
		return;
	}

	if (Notify->IsA<UKzAnimNotifyState_WarpWindow>())
	{
		if (bBegin)
		{
			// Counted down in the user's time, so a slower attack spreads its warp over all of the window
			const float PlayRate = Play ? Play->GetPlayRate() : 1.0f;
			SetWarp(Notify, PlayRate > UE_SMALL_NUMBER ? Duration / PlayRate : Duration);
		}
		else if (Warp == Notify)
		{
			// The end arrives before the window's last step: take it, so a leap lands where it aimed.
			if (WarpTimeLeft > 0.0f)
			{
				UpdateWarp(WarpTimeLeft);
			}
			SetWarp(nullptr, 0.0f);
		}
	}
}

void UKzComboInstance::OnAttackEnded(bool bInterrupted)
{
	End(bInterrupted);
}

void UKzComboInstance::SweepHitboxes()
{
	const FKzComboNode_Attack* Attack = GetAttack();
	UWorld* World = GetWorld();
	if (!Attack || !World)
	{
		return;
	}

	const TArray<TEnumAsByte<EObjectTypeQuery>>& ObjectTypes = Attack->bOverrideObjectTypes ? Attack->ObjectTypes : Combo->ObjectTypes;
	FCollisionObjectQueryParams ObjectQuery(FCollisionObjectQueryParams::AllDynamicObjects);
	if (!ObjectTypes.IsEmpty())
	{
		ObjectQuery = FCollisionObjectQueryParams(ObjectTypes);
	}

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(KzComboSweep), false);
	// The impact cues pick their effects by the surface hit
	QueryParams.bReturnPhysicalMaterial = true;
	QueryParams.AddIgnoredActor(Context.User);
	if (Context.Weapon)
	{
		QueryParams.AddIgnoredActor(Context.Weapon->GetOwner());
	}

	// What every hit of this sweep carries: the attack's, joined by its Hit Window's.
	const UKzAnimNotifyState_HitWindow* Window = HitWindow.Get();
	FKzComboHit Template;
	Template.DamageMultiplier = Attack->DamageMultiplier * (Window ? Window->DamageMultiplier : 1.0f);
	bool bFound = false;
	Template.Damage = UAbilitySystemBlueprintLibrary::GetFloatAttribute(Context.User, UKzCombatSet::GetBaseDamageAttribute(), bFound) * Template.DamageMultiplier;
	Template.GuardDamage = Window && Window->bOwnGuardDamage ? Window->GuardDamage : Template.Damage;
	Template.Reaction = Window ? Window->Reaction : FGameplayTag();
	Template.AttackTags = Attack->AttackTags;
	Template.Effects = Attack->Effects;
	if (Window)
	{
		Template.ReactionMagnitudes = Window->ReactionMagnitudes;
		Template.AttackerReactions = Window->AttackerReactions;
		Template.AttackTags.AppendTags(Window->AttackTags);
		Template.Effects.Append(Window->Effects);
	}
	Template.ImpactCue = Attack->ImpactCue;
	Template.AttackerCue = Attack->AttackerCue;
	Template.Knockback = Window ? Window->Knockback : 1.0f;
	const FKzHitDirection Direction = Window ? Window->Direction : FKzHitDirection();

	const int32 Playing = Node;

	// Time stops once the damage is in, to know who died, and for all this sweep hits at once: one impact.
	const int32 AttackPlay = AttackPlays;
	TArray<FKzComboHit, TInlineAllocator<4>> Impact;
	ON_SCOPE_EXIT
	{
		StopTime(*Attack, AttackPlay, Impact);
	};

	for (int32 Index = 0; Index < Attack->Hitboxes.Num() && PreviousParents.IsValidIndex(Index); ++Index)
	{
		const FKzComboHitbox& Hitbox = Attack->Hitboxes[Index];
		const USceneComponent* Parent = Hitbox.FindParent(Context.Mesh, Context.Weapon);
		if (!Parent || !Hitbox.Shape.IsValid())
		{
			continue;
		}

		const FTransform To = Hitbox.GetParentTransform(*Parent);
		const FTransform From = PreviousParents[Index].Get(To);
		PreviousParents[Index] = To;

		const FCollisionShape Shape = Hitbox.Shape.ToCollisionShape();
		const int32 Steps = FKzComboHitbox::GetSweepSteps(From, To);
		FTransform Previous = Hitbox.Offset * From;
		for (int32 Step = 1; Step <= Steps; ++Step)
		{
			const FTransform Current = Hitbox.GetTransform(From, To, static_cast<float>(Step) / Steps);
			const FQuat Rotation = FQuat::Slerp(Previous.GetRotation(), Current.GetRotation(), 0.5f);

			TArray<FHitResult> Hits;
			World->SweepMultiByObjectType(Hits, Previous.GetLocation(), Current.GetLocation(), Rotation, ObjectQuery, Shape, QueryParams);
			// The engine sweeps an enclosing shape for those it lacks, such as the wedge: only what the hitbox itself reaches counts.
			Hits.RemoveAll([&](const FHitResult& Hit) { return !SweepReaches(Hitbox.Shape, Previous.GetLocation(), Current.GetLocation(), Rotation, Hit); });

#if ENABLE_DRAW_DEBUG
			if (CVarDrawHitboxes.GetValueOnGameThread())
			{
				DrawDebugShape(World, Current.GetLocation(), Current.GetRotation(), Hitbox.Shape, Hits.IsEmpty() ? FColor::Green : FColor::Red, false, 1.0f);
			}
#endif

			for (const FHitResult& Hit : Hits)
			{
				AActor* HitActor = Hit.GetActor();
				if (!HitActor || HitActors.Contains(HitActor))
				{
					continue;
				}

				FKzComboHit ComboHit = Template;
				ComboHit.Hit = Hit;
				const FVector Motion = Current.GetLocation() - Previous.GetLocation();
				ComboHit.Direction = Direction.ToWorld(Context.User ? Context.User->GetActorLocation() : Previous.GetLocation(), Context.User ? Context.User->GetActorForwardVector() : Motion, HitActor->GetActorLocation(), Motion);
				ComboHit.Result = UKzCombatLibrary::ResolveHit(Context.User, HitActor, ComboHit.AttackTags, ComboHit.GuardDamage, ComboHit.Defense);

				// Ignored targets can still be hit if they stop being invulnerable while the window lasts.
				if (!ComboHit.Counts())
				{
					continue;
				}

				HitActors.Add(HitActor);
				bHit = true;
				Impact.Add(ComboHit);
#if WITH_GAMEPLAY_DEBUGGER
				// Before whoever hears it changes the guard or the attack
				const FKzGuardInfo GuardBefore = UKzCombatLibrary::GetGuard(HitActor);
				const FString AttackName = GetAttackDebugName();
#endif
				OnHit.Broadcast(ComboHit);
#if WITH_GAMEPLAY_DEBUGGER
				KzCombatDebug::RecordHit(Context.User, ComboHit, AttackName, GuardBefore);
#endif

				// Whoever heard it may have stopped the combo or chained another attack.
				if (!bRunning || Node != Playing)
				{
					return;
				}
			}
			Previous = Current;
		}
	}
}

AActor* UKzComboInstance::FindTarget(const FVector& Direction) const
{
	const AActor* User = Context.User;
	UKzSensorComponent* TargetSensor = Sensor.Get();
	const FKzComboNode_Attack* Attack = GetAttack();
	AActor* Given = Attack && Attack->bUseTarget ? Context.Target.Get() : nullptr;
	FKzTargetingSearch Search;
	const bool bSearched = !Given && User && TargetSensor && Attack && SearchTargets(*TargetSensor, *Attack, Combo->TargetScoring, *User, Direction, Search);

#if WITH_GAMEPLAY_DEBUGGER
	if (User)
	{
		FKzTargetingRecord& Record = TargetingRecords.FindOrAdd(User);
		Record.Search = Search;
		Record.bSearched = bSearched;
		Record.Combo = Combo.Get();
		Record.Node = Node;
		Record.GivenTarget = Given;
		Record.Time = User->GetWorld() ? User->GetWorld()->GetTimeSeconds() : 0.0;
	}
#endif

	if (Given)
	{
		return Given;
	}
	return Search.Candidates.IsValidIndex(Search.Best) ? Search.Candidates[Search.Best].Actor.Get() : nullptr;
}

bool UKzComboInstance::SearchTargets(UKzSensorComponent& Sensor, const FKzComboNode_Attack& Attack, const FKzTargetScoringProfile& Scoring, const AActor& User, const FVector& Direction, FKzTargetingSearch& OutSearch)
{
	OutSearch = FKzTargetingSearch();
	OutSearch.Origin = User.GetActorLocation();
	OutSearch.Direction = Direction;
	if (!GetTargetingShape(Attack, &Sensor, User.GetActorTransform(), Direction, OutSearch.Shape, OutSearch.Transform))
	{
		return false;
	}

	TArray<FKzOverlapResult> Overlaps;
	Sensor.Query(OutSearch.Shape, OutSearch.Transform, Overlaps);

	const FKzTransformSource OriginSource(FTransform(Direction.Rotation(), OutSearch.Origin));
	for (const FKzOverlapResult& Overlap : Overlaps)
	{
		AActor* Actor = Overlap.Actor.Get();
		if (!Actor || Actor == &User)
		{
			continue;
		}

		FKzTargetingCandidate& Candidate = OutSearch.Candidates.AddDefaulted_GetRef();
		Candidate.Actor = Actor;
		Candidate.Location = Actor->GetActorLocation();
		Candidate.Score = Scoring.Entries.IsEmpty() ? -Flatten(Candidate.Location - OutSearch.Origin).Size() : UKzTargetScoringLibrary::EvaluateTargetEntries(OriginSource, FKzTransformSource(Actor), Scoring, &Candidate.Entries);
		if (!OutSearch.Candidates.IsValidIndex(OutSearch.Best) || Candidate.Score > OutSearch.Candidates[OutSearch.Best].Score)
		{
			OutSearch.Best = OutSearch.Candidates.Num() - 1;
		}
	}
	return true;
}

#if WITH_GAMEPLAY_DEBUGGER
const FKzTargetingRecord* UKzComboInstance::FindTargetingRecord(const AActor* User)
{
	return TargetingRecords.Find(User);
}

FString UKzComboInstance::GetAttackDebugName() const
{
#if WITH_EDITOR
	const FKzComboNode_Attack* Attack = GetAttack();
	const FString Description = Attack && Attack->Animation ? Attack->Animation->GetDescription().ToString() : FString();
	if (!Description.IsEmpty())
	{
		return Description;
	}
#endif
	return FString::Printf(TEXT("node %d"), Node);
}

EKzAttackDebugPhase UKzComboInstance::GetAttackDebugPhase() const
{
	return HitWindows > 0 ? EKzAttackDebugPhase::Striking : bOpenedHitWindow ? EKzAttackDebugPhase::Recovering : EKzAttackDebugPhase::WindingUp;
}
#endif

bool UKzComboInstance::GetTargetingShape(const FKzComboNode_Attack& Attack, const UKzSensorComponent* Sensor, const FTransform& UserTransform, const FVector& Direction, FKzShapeInstance& OutShape, FTransform& OutTransform)
{
	if (!Attack.bUseTarget || (!Attack.bOverrideTargetShape && !Sensor))
	{
		return false;
	}

	OutShape = Attack.bOverrideTargetShape ? Attack.TargetShape : Sensor->Shape * Sensor->GetComponentScale();

	const FQuat Rotation = Flatten(Direction).ToOrientationQuat();
	const FVector Offset = Sensor ? UserTransform.InverseTransformPositionNoScale(Sensor->GetComponentLocation()) : FVector::ZeroVector;
	OutTransform = FTransform(Rotation, UserTransform.GetLocation() + Rotation.RotateVector(Offset));
	return true;
}

void UKzComboInstance::UpdateFacing(float DeltaTime)
{
	const FKzComboNode_Attack* Attack = GetAttack();
	AActor* User = Context.User;
	const UKzAnimNotifyState_RotationWindow* Window = RotationWindow.Get();
	const bool bTurns = bTurnsInWindows ? Window != nullptr : Attack && Attack->bFaceTarget && !bOpenedHitWindow;
	if (!Attack || !User || !bTurns)
	{
		return;
	}

	const AActor* TargetActor = Target.Get();
	const FVector Direction = TargetActor ? Flatten(TargetActor->GetActorLocation() - User->GetActorLocation()) : FacingDirection;
	if (Direction.IsNearlyZero())
	{
		return;
	}

	const FRotator Current = User->GetActorRotation();
	const float Desired = Direction.Rotation().Yaw;
	const float TurnRate = Window ? Window->TurnRate : Combo->TurnRate;
	const float Yaw = TurnRate > 0.0f ? FMath::FixedTurn(Current.Yaw, Desired, TurnRate * DeltaTime) : Desired;
	User->SetActorRotation(FRotator(Current.Pitch, Yaw, Current.Roll));
}

void UKzComboInstance::UpdateWarp(float DeltaTime)
{
	const UKzAnimNotifyState_WarpWindow* Window = Cast<UKzAnimNotifyState_WarpWindow>(Warp.Get());
	AActor* User = Context.User;
	if (!Window || !User || DeltaTime <= 0.0f)
	{
		return;
	}

	// Without a target, a step forward; with one, as far as the gap allows, so one already close is not approached.
	FVector Direction = Flatten(User->GetActorForwardVector()).GetSafeNormal();
	float Allowed = Window->FallbackDistance - WarpMoved;
	if (const AActor* TargetActor = Target.Get())
	{
		const FVector ToTarget = Flatten(TargetActor->GetActorLocation() - User->GetActorLocation());
		const float Gap = ToTarget.Size() - User->GetSimpleCollisionRadius() - TargetActor->GetSimpleCollisionRadius() - Window->StopDistance;
		Direction = ToTarget.GetSafeNormal();
		Allowed = FMath::Min(Gap, Window->MaxDistance - WarpMoved);
	}

	const float TimeLeft = WarpTimeLeft;
	WarpTimeLeft -= DeltaTime;

	// Along the ground only: the window lifts it by its Height itself
	FVector Delta = FVector::ZeroVector;
	if (Allowed > 0.0f)
	{
		// What is left spreads over what is left of the window, at its Speed Curve's pace, so a moving target is followed.
		const float From = WarpDuration > 0.0f ? 1.0f - TimeLeft / WarpDuration : 1.0f;
		const float To = WarpDuration > 0.0f ? 1.0f - WarpTimeLeft / WarpDuration : 1.0f;
		const float Left = Window->GetShare(From, 1.0f);
		const float Step = Allowed * (Left > UE_SMALL_NUMBER ? FMath::Min(1.0f, Window->GetShare(From, To) / Left) : 1.0f);
		WarpMoved += Step;
		Delta = Direction * Step;
	}

	if (!Delta.IsNearlyZero())
	{
		UKzCombatLibrary::MoveBy(*User, Delta);
	}
}

void UKzComboInstance::SetWarp(const UKzAnimationNotifyState* Notify, float Duration)
{
	Warp = Notify;
	WarpDuration = Duration;
	WarpTimeLeft = Duration;
	WarpMoved = 0.0f;
}

void UKzComboInstance::StopTime(const FKzComboNode_Attack& Attack, int32 AttackPlay, TConstArrayView<FKzComboHit> Impact)
{
	if (Impact.IsEmpty())
	{
		return;
	}

	if (TimeStopsPlay != AttackPlay)
	{
		TimeStopsPlay = AttackPlay;
		FiredTimeStops.Reset();
	}

	// Against what earlier impacts set off, so one off Repeat In Attack still reaches all this one hits
	TArray<const UKzTimeStop*, TInlineAllocator<4>> Fired;
	auto Fire = [this, &Fired](const UKzTimeStop* TimeStop, float StopDuration, TConstArrayView<AActor*> Targets)
	{
		if (TimeStop && (TimeStop->bRepeatInAttack || !FiredTimeStops.Contains(TimeStop)))
		{
			Fired.Add(TimeStop);
			TimeStop->Apply(Context.User, Targets, StopDuration);
		}
	};

	TArray<AActor*, TInlineAllocator<4>> Receivers;
	bool bKilled = false;
	for (const FKzComboHit& Hit : Impact)
	{
		AActor* HitActor = Hit.Hit.GetActor();
		switch (Hit.Result)
		{
		case EKzHitResult::Hit:
		{
			Receivers.Add(HitActor);
			const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(HitActor);
			bKilled |= ASC && ASC->HasMatchingGameplayTag(KzTags::Combat::State_Dead);
			break;
		}
		case EKzHitResult::Defended:
			if (const FKzDefenseNode_Defend* Defend = Hit.Defense.GetDefend(); Defend && Defend->Stops == EKzDefenseTimeStop::Defender)
			{
				Fire(Defend->TimeStop.TimeStop, Defend->TimeStop.GetDuration(), MakeArrayView(&HitActor, 1));
			}
			break;
		default:
			break;
		}
	}

	if (!Receivers.IsEmpty())
	{
		const FKzTimeStops& TimeStops = bKilled && Attack.OnKill.TimeStop ? Attack.OnKill : Attack.OnHit;
		Fire(TimeStops.TimeStop, TimeStops.GetDuration(), Receivers);
	}

	for (const UKzTimeStop* TimeStop : Fired)
	{
		FiredTimeStops.Add(TimeStop);
	}
}

void UKzComboInstance::SetCancelWindows(int32 Count)
{
	const bool bWasCancelable = IsCancelable();
	CancelWindows = Count;
	if (bWasCancelable != IsCancelable())
	{
		OnCancelable.Broadcast(IsCancelable());
	}
}

void UKzComboInstance::End(bool bInterrupted)
{
	if (!bRunning)
	{
		return;
	}

	bRunning = false;
	Play.Reset();
	Node = INDEX_NONE;
	HitWindows = 0;
	CancelWindows = 0;
	CloseComboWindows();
	SetWarp(nullptr, 0.0f);
	OnEnded.Broadcast(bInterrupted);
}

void UKzComboInstance::SetComboWindow(const UKzAnimNotifyState_ComboWindow& Window, bool bOpen)
{
	const bool bWasOpen = !ComboWindows.IsEmpty();
	if (bOpen)
	{
		ComboWindows.Add(&Window);
	}
	else if (ComboWindows.Remove(&Window) == 0)
	{
		// Already closed by a new attack, as the previous one blends out.
		return;
	}

	UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Context.User);
	if (!ASC)
	{
		return;
	}

	if (bWasOpen != !ComboWindows.IsEmpty())
	{
		if (bOpen)
		{
			ASC->AddLooseGameplayTag(KzTags::Combat::State_ComboWindow);
		}
		else
		{
			ASC->RemoveLooseGameplayTag(KzTags::Combat::State_ComboWindow);
		}
	}

	if (Window.Window.IsValid())
	{
		if (bOpen)
		{
			ASC->AddLooseGameplayTag(Window.Window);
		}
		else
		{
			ASC->RemoveLooseGameplayTag(Window.Window);
		}
	}
}

void UKzComboInstance::CloseComboWindows()
{
	if (ComboWindows.IsEmpty())
	{
		return;
	}

	if (UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Context.User))
	{
		for (const TWeakObjectPtr<const UKzAnimNotifyState_ComboWindow>& Window : ComboWindows)
		{
			if (Window.IsValid() && Window->Window.IsValid())
			{
				ASC->RemoveLooseGameplayTag(Window->Window);
			}
		}
		ASC->RemoveLooseGameplayTag(KzTags::Combat::State_ComboWindow);
	}
	ComboWindows.Reset();
}

const FKzComboNode_Attack* UKzComboInstance::GetAttack() const
{
	return Combo && Node != INDEX_NONE ? Combo->GetData().GetNode<FKzComboNode_Attack>(Node) : nullptr;
}