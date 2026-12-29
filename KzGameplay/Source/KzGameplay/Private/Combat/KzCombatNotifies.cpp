// Copyright 2026 kirzo

#include "Combat/KzCombatNotifies.h"
#include "Abilities/KzAbilitySystemComponent.h"
#include "Abilities/KzGameplayAbility_HitReaction.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Characters/KzCharacterMovementComponent.h"
#include "Combat/KzCombatLibrary.h"
#include "Combat/KzTimeDilationSubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Curves/CurveFloat.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Input/KzInputHandlerComponent.h"
#include "Input/KzInputTags.h"
#include "UObject/ObjectKey.h"

namespace
{
	UKzInputHandlerComponent* FindInputHandler(const USkeletalMeshComponent* MeshComp)
	{
		const AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
		return Owner ? Owner->FindComponentByClass<UKzInputHandlerComponent>() : nullptr;
	}

	/** Per mesh, how long each window that follows a curve has been open on it, in animation time: a montage's notifies do not say. */
	using FKzWindowKey = TPair<TObjectKey<USkeletalMeshComponent>, TObjectKey<UAnimNotifyState>>;
	TMap<FKzWindowKey, float> WindowTimes;

	/** Per mesh, the distance each Knockback Window open on it picked as it opened. */
	TMap<FKzWindowKey, float> KnockbackDistances;

	/** Per mesh, the height each movement window open on it that lifts picked as it opened. */
	TMap<FKzWindowKey, float> WindowHeights;

	/** Per character, the movement windows holding it in the air: the first takes it off the ground, the last lets it fall. */
	TMap<TObjectKey<ACharacter>, int32> Airborne;

	const FName AirborneSource(TEXT("KzDisplacementAirborne"));

	/** The movement of the mesh's owner, to carry its speed through a window. */
	UKzCharacterMovementComponent* FindKzMovement(const USkeletalMeshComponent* MeshComp)
	{
		const ACharacter* Character = MeshComp ? Cast<ACharacter>(MeshComp->GetOwner()) : nullptr;
		return Character ? Cast<UKzCharacterMovementComponent>(Character->GetCharacterMovement()) : nullptr;
	}

	/** Flying, neither gravity nor the floor pulls it down mid-arc; flying, the move input would also steer it through the air. */
	void LiftOff(ACharacter& Character)
	{
		if (Airborne.FindOrAdd(&Character)++ > 0)
		{
			return;
		}

		UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
		if (Movement && Movement->MovementMode != MOVE_None)
		{
			Movement->StopMovementImmediately();
			Movement->SetMovementMode(MOVE_Flying);
		}
		if (UKzInputHandlerComponent* InputHandler = Character.FindComponentByClass<UKzInputHandlerComponent>())
		{
			InputHandler->PushInputIgnore(KzTags::Input::Move, AirborneSource, true, 0);
		}
	}

	/** Falling at FallSpeed, it lands wherever the ground is. */
	void SetDown(ACharacter& Character, float FallSpeed)
	{
		int32* Count = Airborne.Find(&Character);
		if (!Count || --(*Count) > 0)
		{
			return;
		}
		Airborne.Remove(&Character);

		UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
		if (Movement && Movement->MovementMode == MOVE_Flying)
		{
			Movement->StopMovementImmediately();
			Movement->SetMovementMode(MOVE_Falling);
			Movement->Velocity.Z = FallSpeed;
		}
		if (UKzInputHandlerComponent* InputHandler = Character.FindComponentByClass<UKzInputHandlerComponent>())
		{
			InputHandler->RemoveInputIgnore(KzTags::Input::Move, AirborneSource);
		}
	}

	/** The area under the curve from From to To, sampled halfway through Steps equal steps. */
	float IntegrateCurve(const FRichCurve& Curve, float From, float To, int32 Steps)
	{
		const float Step = (To - From) / Steps;
		float Sum = 0.0f;
		for (int32 Index = 0; Index < Steps; ++Index)
		{
			Sum += Curve.Eval(From + (Index + 0.5f) * Step);
		}
		return Sum * Step;
	}

	/** Per root component and channel, the Collision Windows open on it and the response the first took, to give back once the last closes. */
	struct FKzIgnoredChannel
	{
		int32 Windows = 0;
		ECollisionResponse Response = ECR_Block;
	};
	TMap<TObjectKey<UPrimitiveComponent>, TMap<ECollisionChannel, FKzIgnoredChannel>> IgnoredChannels;

	/** The mesh owner's root, such as a character's capsule, in game only: a preview has nothing to pass through. */
	UPrimitiveComponent* FindGameRoot(const USkeletalMeshComponent* MeshComp)
	{
		const AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
		const UWorld* World = Owner ? Owner->GetWorld() : nullptr;
		return World && World->IsGameWorld() ? Cast<UPrimitiveComponent>(Owner->GetRootComponent()) : nullptr;
	}

	void IgnoreChannel(UPrimitiveComponent& Root, ECollisionChannel Channel)
	{
		FKzIgnoredChannel& Entry = IgnoredChannels.FindOrAdd(&Root).FindOrAdd(Channel);
		if (Entry.Windows++ == 0)
		{
			Entry.Response = Root.GetCollisionResponseToChannel(Channel);
			Root.SetCollisionResponseToChannel(Channel, ECR_Ignore);
		}
	}

	void RestoreChannel(UPrimitiveComponent& Root, ECollisionChannel Channel)
	{
		TMap<ECollisionChannel, FKzIgnoredChannel>* Ignored = IgnoredChannels.Find(&Root);
		FKzIgnoredChannel* Entry = Ignored ? Ignored->Find(Channel) : nullptr;
		if (!Entry || --Entry->Windows > 0)
		{
			return;
		}

		Root.SetCollisionResponseToChannel(Channel, Entry->Response);
		Ignored->Remove(Channel);
		if (Ignored->IsEmpty())
		{
			IgnoredChannels.Remove(&Root);
		}
	}

	/** A window pushing pawns aside: where its owner was as it last did, and whom it has pushed. */
	struct FKzPush
	{
		FVector Location = FVector::ZeroVector;
		TSet<TWeakObjectPtr<AActor>> Pushed;
	};

	/** Shared, since the reaction of whom it pushes may open or close other windows meanwhile. */
	TMap<FKzWindowKey, TSharedPtr<FKzPush>> Pushes;

	/** By how far the owner has come since the last time, whatever moved it. */
	void PushPawnsAside(AActor& Owner, FKzPush& Push, FGameplayTag Reaction)
	{
		// Shorter than this, it builds up until it says which way it goes
		constexpr double MinTravel = 1.0;
		const FVector Travel = Owner.GetActorLocation() - Push.Location;
		if (Travel.SizeSquared2D() >= FMath::Square(MinTravel))
		{
			Push.Location = Owner.GetActorLocation();
			UKzCombatLibrary::PushAside(Owner, Travel, Reaction, Push.Pushed);
		}
	}
}

UKzAnimNotifyState_HitWindow::UKzAnimNotifyState_HitWindow()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(220, 60, 50);
#endif
}

FString UKzAnimNotifyState_HitWindow::GetNotifyName_Implementation() const
{
	TArray<FString> Parts;
	if (Direction.Mode != EKzHitDirectionMode::Preset)
	{
		Parts.Add(UEnum::GetDisplayValueAsText(Direction.Mode).ToString());
	}
	else
	{
		// One missing from Project Settings plays straight through the target: worth seeing on the timeline
		const FString Name = FName::NameToDisplayString(Direction.PresetTag.GetTagLeafName().ToString(), false);
		if (!FKzHitDirection::FindPreset(Direction.PresetTag))
		{
			Parts.Add(Name + TEXT(" (missing)"));
		}
		else if (Direction.PresetTag != KzTags::Combat::HitDirection_Thrust)
		{
			Parts.Add(Name);
		}
	}
	if (!FMath::IsNearlyEqual(DamageMultiplier, 1.0f))
	{
		Parts.Add(TEXT("x") + FString::SanitizeFloat(DamageMultiplier));
	}
	if (bOwnGuardDamage)
	{
		Parts.Add(TEXT("Guard ") + FString::SanitizeFloat(GuardDamage));
	}
	if (!FMath::IsNearlyEqual(Knockback, 1.0f))
	{
		Parts.Add(TEXT("Knockback x") + FString::SanitizeFloat(Knockback));
	}
	for (const FGameplayTag& Tag : AttackTags)
	{
		Parts.Add(Tag.GetTagLeafName().ToString());
	}
	return Parts.IsEmpty() ? Super::GetNotifyName_Implementation() : TEXT("Hit Window ") + FString::Join(Parts, TEXT(" "));
}

void UKzAnimNotifyState_HitWindow::PostLoad()
{
	Super::PostLoad();

	// Saved with its own Blocked Reaction
	if (bOwnBlockedReaction_DEPRECATED)
	{
		AttackerReactions.FindOrAdd(KzTags::Combat::Defense_Block, BlockedReaction_DEPRECATED);
		bOwnBlockedReaction_DEPRECATED = false;
		BlockedReaction_DEPRECATED = FGameplayTag();
	}
}

UKzAnimNotifyState_ComboWindow::UKzAnimNotifyState_ComboWindow()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(70, 180, 90);
#endif
}

float UKzAnimNotifyState_ComboWindow::GetInputBuffer() const
{
	return InputBuffer.ToSeconds(GetTypedOuter<UAnimSequenceBase>());
}

FString UKzAnimNotifyState_ComboWindow::GetNotifyName_Implementation() const
{
	return Window.IsValid() ? TEXT("Combo Window: ") + Window.GetTagLeafName().ToString() : Super::GetNotifyName_Implementation();
}

UKzAnimNotifyState_CancelWindow::UKzAnimNotifyState_CancelWindow()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(70, 130, 220);
#endif
}

float UKzAnimNotifyState_CancelWindow::GetInputBuffer() const
{
	return InputBuffer.ToSeconds(GetTypedOuter<UAnimSequenceBase>());
}

void UKzAnimNotifyState_CancelWindow::ReplayInput(const AActor* Owner) const
{
	if (UKzAbilitySystemComponent* ASC = Cast<UKzAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Owner)))
	{
		ASC->ReplayKeptInput(GetInputBuffer());
	}
}

void UKzAnimNotifyState_CancelWindow::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyTick(MeshComp, Animation, FrameDeltaTime, EventReference);

	// Only in game, where there is a stick: the editors' previews would stop their own playback.
	const UKzInputHandlerComponent* InputHandler = bMovement ? FindInputHandler(MeshComp) : nullptr;
	UAnimInstance* AnimInstance = MeshComp ? MeshComp->GetAnimInstance() : nullptr;
	if (!InputHandler || !AnimInstance || !MeshComp->GetWorld() || !MeshComp->GetWorld()->IsGameWorld())
	{
		return;
	}

	// The stick as pushed, even while Input.Move is blocked; below this, a resting stick or a light touch.
	constexpr float MinMoveInput = 0.25f;
	if (InputHandler->GetIntendedInput(KzTags::Input::Move).SizeSquared() < FMath::Square(MinMoveInput))
	{
		return;
	}

	// A notify in a sequence the montage plays reports the sequence: the montage is the one playing.
	UAnimMontage* Montage = Cast<UAnimMontage>(Animation);
	if (!Montage)
	{
		Montage = AnimInstance->GetCurrentActiveMontage();
	}
	if (Montage)
	{
		AnimInstance->Montage_Stop(Montage->BlendOut.GetBlendTime(), Montage);
	}
}

FString UKzAnimNotifyState_CancelWindow::GetNotifyName_Implementation() const
{
	TArray<FString> By;
	if (bAbilities)
	{
		By.Add(TEXT("Abilities"));
	}
	if (bMovement)
	{
		By.Add(TEXT("Movement"));
	}
	return By.IsEmpty() ? Super::GetNotifyName_Implementation() : TEXT("Cancel: ") + FString::Join(By, TEXT(", "));
}

float UKzAnimNotifyState_Displacement::GetShare(float From, float To) const
{
	From = FMath::Clamp(From, 0.0f, 1.0f);
	To = FMath::Clamp(To, 0.0f, 1.0f);
	const FRichCurve* Curve = SpeedCurve.GetRichCurveConst();
	if (To <= From || !Curve || Curve->IsEmpty())
	{
		return FMath::Max(To - From, 0.0f);
	}

	// Against the whole window's, so it always adds up to the whole distance
	const float Whole = IntegrateCurve(*Curve, 0.0f, 1.0f, 32);
	return Whole > UE_SMALL_NUMBER ? IntegrateCurve(*Curve, From, To, 8) / Whole : To - From;
}

float UKzAnimNotifyState_Displacement::GetHeightAt(float Time) const
{
	const float T = FMath::Clamp(Time, 0.0f, 1.0f);
	const FRichCurve* Curve = HeightCurve.GetRichCurveConst();
	return Curve && !Curve->IsEmpty() ? Curve->Eval(T) : 4.0f * T * (1.0f - T);
}

float UKzAnimNotifyState_Displacement::TickShare(const USkeletalMeshComponent* MeshComp, float FrameDeltaTime, float Duration) const
{
	const FRichCurve* Curve = SpeedCurve.GetRichCurveConst();
	if (!Curve || Curve->IsEmpty())
	{
		return FrameDeltaTime / Duration;
	}

	// This tick is already counted, by NotifyTick
	const float* Elapsed = WindowTimes.Find(FKzWindowKey(MeshComp, this));
	const float Now = Elapsed ? *Elapsed : FrameDeltaTime;
	return GetShare((Now - FrameDeltaTime) / Duration, Now / Duration);
}

void UKzAnimNotifyState_Displacement::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);

	const FKzWindowKey Key(MeshComp, this);
	WindowTimes.Add(Key, 0.0f);

	// Before it lifts off, which stops it
	if (UKzCharacterMovementComponent* Movement = SpeedIn > 0.0f || SpeedOut > 0.0f ? FindKzMovement(MeshComp) : nullptr)
	{
		Movement->OpenWindow(SpeedIn);
	}

	if (UPrimitiveComponent* Root = PawnsInTheWay != EKzPawnsInTheWay::Block ? FindGameRoot(MeshComp) : nullptr)
	{
		IgnoreChannel(*Root, ECC_Pawn);
		if (PawnsInTheWay == EKzPawnsInTheWay::PushAside)
		{
			const TSharedRef<FKzPush> Push = MakeShared<FKzPush>();
			Push->Location = MeshComp->GetOwner()->GetActorLocation();
			Pushes.Add(Key, Push);
		}
	}

	// Only in game: a preview would lift its character out of view
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	const float Picked = FMath::FRandRange(HeightRange.Min, HeightRange.Max);
	if (!Owner || !Owner->GetWorld() || !Owner->GetWorld()->IsGameWorld() || Picked <= 0.0f || TotalDuration <= 0.0f)
	{
		return;
	}

	WindowHeights.Add(Key, Picked);
	if (ACharacter* Character = Cast<ACharacter>(Owner))
	{
		LiftOff(*Character);
	}
}

void UKzAnimNotifyState_Displacement::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyTick(MeshComp, Animation, FrameDeltaTime, EventReference);

	const FKzWindowKey Key(MeshComp, this);
	if (const TSharedPtr<FKzPush> Push = Pushes.FindRef(Key))
	{
		PushPawnsAside(*MeshComp->GetOwner(), *Push, PushReaction);
	}

	float& Elapsed = WindowTimes.FindOrAdd(Key);
	Elapsed += FrameDeltaTime;

	const float* Picked = WindowHeights.Find(Key);
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	const FAnimNotifyEvent* Event = EventReference.GetNotify();
	const float Duration = Event ? Event->GetDuration() : 0.0f;
	if (!Picked || !Owner || Duration <= 0.0f)
	{
		return;
	}

	const float Rise = (GetHeightAt(Elapsed / Duration) - GetHeightAt((Elapsed - FrameDeltaTime) / Duration)) * *Picked * GetHeightScale(*Owner);
	if (!FMath::IsNearlyZero(Rise))
	{
		UKzCombatLibrary::MoveBy(*Owner, FVector(0.0, 0.0, Rise));
	}
}

void UKzAnimNotifyState_Displacement::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	// First what hears the window, such as a Warp Window's last step, then the fall
	Super::NotifyEnd(MeshComp, Animation, EventReference);

	if (UKzCharacterMovementComponent* Movement = SpeedIn > 0.0f || SpeedOut > 0.0f ? FindKzMovement(MeshComp) : nullptr)
	{
		Movement->CloseWindow(SpeedOut);
	}

	const FKzWindowKey Key(MeshComp, this);
	TSharedPtr<FKzPush> Push;
	if (Pushes.RemoveAndCopyValue(Key, Push) && MeshComp->GetOwner())
	{
		PushPawnsAside(*MeshComp->GetOwner(), *Push, PushReaction);
	}
	if (UPrimitiveComponent* Root = PawnsInTheWay != EKzPawnsInTheWay::Block ? FindGameRoot(MeshComp) : nullptr)
	{
		RestoreChannel(*Root, ECC_Pawn);
	}

	float Elapsed = 0.0f;
	WindowTimes.RemoveAndCopyValue(Key, Elapsed);
	float Picked = 0.0f;
	ACharacter* Character = MeshComp ? Cast<ACharacter>(MeshComp->GetOwner()) : nullptr;
	if (!WindowHeights.RemoveAndCopyValue(Key, Picked) || !Character)
	{
		return;
	}

	// The curve's slope where it is left, so it keeps falling instead of stopping in the air
	const FAnimNotifyEvent* Event = EventReference.GetNotify();
	const float Duration = Event ? Event->GetDuration() : 0.0f;
	float FallSpeed = 0.0f;
	if (Duration > 0.0f)
	{
		constexpr float Step = 0.01f;
		const float T = FMath::Clamp(Elapsed / Duration, Step, 1.0f);
		FallSpeed = (GetHeightAt(T) - GetHeightAt(T - Step)) / Step * Picked * GetHeightScale(*Character) / Duration;
	}
	SetDown(*Character, FallSpeed);
}

FString UKzAnimNotifyState_Displacement::GetNotifyName_Implementation() const
{
	return AddPawnsInTheWay(Super::GetNotifyName_Implementation());
}

FString UKzAnimNotifyState_Displacement::AddPawnsInTheWay(const FString& Name) const
{
	return PawnsInTheWay == EKzPawnsInTheWay::Block ? Name : Name + TEXT(", ") + UEnum::GetDisplayValueAsText(PawnsInTheWay).ToString();
}

UKzAnimNotifyState_WarpWindow::UKzAnimNotifyState_WarpWindow()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(170, 90, 210);
#endif
}

void UKzAnimNotifyState_WarpWindow::PostLoad()
{
	Super::PostLoad();

	if (Height_DEPRECATED >= 0.0f)
	{
		HeightRange = FFloatInterval(Height_DEPRECATED, Height_DEPRECATED);
		Height_DEPRECATED = -1.0f;
	}
}

UKzAnimNotifyState_TagWindow::UKzAnimNotifyState_TagWindow()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(200, 170, 60);
#endif
}

void UKzAnimNotifyState_TagWindow::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	if (UAbilitySystemComponent* ASC = MeshComp ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(MeshComp->GetOwner()) : nullptr)
	{
		ASC->AddLooseGameplayTags(Tags);
	}
}

void UKzAnimNotifyState_TagWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	if (UAbilitySystemComponent* ASC = MeshComp ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(MeshComp->GetOwner()) : nullptr)
	{
		ASC->RemoveLooseGameplayTags(Tags);
	}
}

FString UKzAnimNotifyState_TagWindow::GetNotifyName_Implementation() const
{
	if (Tags.IsEmpty())
	{
		return Super::GetNotifyName_Implementation();
	}
	return Tags.ToStringSimple();
}

void UKzAnimNotifyState_LoopWindow::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyTick(MeshComp, Animation, FrameDeltaTime, EventReference);

	// Its times are the montage's only on the montage's own tracks, not in a sequence it plays
	const UAnimMontage* Montage = Cast<UAnimMontage>(Animation);
	const FAnimNotifyEvent* Event = EventReference.GetNotify();
	UAnimInstance* AnimInstance = MeshComp ? MeshComp->GetAnimInstance() : nullptr;
	const UAbilitySystemComponent* ASC = MeshComp ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(MeshComp->GetOwner()) : nullptr;
	if (!Montage || !Event || !AnimInstance || !ASC || AnimInstance->Montage_GetIsStopped(Montage) || !ASC->HasAnyMatchingGameplayTags(Tags))
	{
		return;
	}

	// Back to the start before the next tick carries it past the end, which would show a frame of what follows
	const float Start = Event->GetTriggerTime();
	const float Next = AnimInstance->Montage_GetPosition(Montage) + FrameDeltaTime * AnimInstance->Montage_GetPlayRate(Montage) * Montage->RateScale;
	if (Next >= Event->GetEndTriggerTime())
	{
		AnimInstance->Montage_SetPosition(Montage, Start);
	}
}

FString UKzAnimNotifyState_LoopWindow::GetNotifyName_Implementation() const
{
	return Tags.IsEmpty() ? Super::GetNotifyName_Implementation() : TEXT("Loop while ") + Tags.ToStringSimple();
}

UKzAnimNotifyState_KnockbackWindow::UKzAnimNotifyState_KnockbackWindow()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(90, 140, 230);
#endif
}

void UKzAnimNotifyState_KnockbackWindow::PostLoad()
{
	Super::PostLoad();

	if (Distance_DEPRECATED >= 0.0f)
	{
		DistanceRange = FFloatInterval(Distance_DEPRECATED, Distance_DEPRECATED);
		Distance_DEPRECATED = -1.0f;
	}
}

void UKzAnimNotifyState_KnockbackWindow::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	KnockbackDistances.Add(FKzWindowKey(MeshComp, this), FMath::FRandRange(DistanceRange.Min, DistanceRange.Max));
}

void UKzAnimNotifyState_KnockbackWindow::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyTick(MeshComp, Animation, FrameDeltaTime, EventReference);

	// Only in game, in animation time, as the Move Window.
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	const FAnimNotifyEvent* Event = EventReference.GetNotify();
	const float Duration = Event ? Event->GetDuration() : 0.0f;
	if (!Owner || !Owner->GetWorld() || !Owner->GetWorld()->IsGameWorld() || Duration <= 0.0f)
	{
		return;
	}

	FVector Direction;
	float Scale = 1.0f;
	if (!UKzGameplayAbility_HitReaction::FindKnockback(Owner, Direction, Scale))
	{
		Direction = -Owner->GetActorForwardVector();
	}
	const float* Picked = KnockbackDistances.Find(FKzWindowKey(MeshComp, this));
	const float Pushed = Picked ? *Picked : DistanceRange.Min;
	UKzCombatLibrary::MoveBy(*Owner, Direction * (Pushed * Scale * TickShare(MeshComp, FrameDeltaTime, Duration)));
}

void UKzAnimNotifyState_KnockbackWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	KnockbackDistances.Remove(FKzWindowKey(MeshComp, this));
}

float UKzAnimNotifyState_KnockbackWindow::GetHeightScale(const AActor& Owner) const
{
	FVector Direction;
	float Scale = 1.0f;
	return UKzGameplayAbility_HitReaction::FindKnockback(&Owner, Direction, Scale) ? Scale : 1.0f;
}

FString UKzAnimNotifyState_KnockbackWindow::GetNotifyName_Implementation() const
{
	return AddPawnsInTheWay(FMath::IsNearlyEqual(DistanceRange.Min, DistanceRange.Max)
		? FString::Printf(TEXT("Knockback %.0f"), DistanceRange.Min)
		: FString::Printf(TEXT("Knockback %.0f-%.0f"), DistanceRange.Min, DistanceRange.Max));
}

UKzAnimNotifyState_MoveWindow::UKzAnimNotifyState_MoveWindow()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(60, 180, 180);
#endif
}

void UKzAnimNotifyState_MoveWindow::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyTick(MeshComp, Animation, FrameDeltaTime, EventReference);

	// Only in game: a preview posing the animation would walk its character away
	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	const FAnimNotifyEvent* Event = EventReference.GetNotify();
	const float Duration = Event ? Event->GetDuration() : 0.0f;
	if (!Owner || !Owner->GetWorld() || !Owner->GetWorld()->IsGameWorld() || Duration <= 0.0f)
	{
		return;
	}

	// In animation time, so a hit stop holds the step and the play rate does not change its length
	UKzCombatLibrary::MoveBy(*Owner, Owner->GetActorForwardVector() * (Distance * TickShare(MeshComp, FrameDeltaTime, Duration)));
}

FString UKzAnimNotifyState_MoveWindow::GetNotifyName_Implementation() const
{
	return AddPawnsInTheWay(FString::Printf(TEXT("Move %.0f"), Distance));
}

UKzAnimNotifyState_CollisionWindow::UKzAnimNotifyState_CollisionWindow()
{
	Channels.Add(ECC_Pawn);
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(200, 160, 60);
#endif
}

void UKzAnimNotifyState_CollisionWindow::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);

	UPrimitiveComponent* Root = FindGameRoot(MeshComp);
	if (!Root)
	{
		return;
	}

	for (const TEnumAsByte<ECollisionChannel> Channel : Channels)
	{
		IgnoreChannel(*Root, Channel);
	}
}

void UKzAnimNotifyState_CollisionWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);

	UPrimitiveComponent* Root = FindGameRoot(MeshComp);
	if (!Root)
	{
		return;
	}

	for (const TEnumAsByte<ECollisionChannel> Channel : Channels)
	{
		RestoreChannel(*Root, Channel);
	}
}

FString UKzAnimNotifyState_CollisionWindow::GetNotifyName_Implementation() const
{
	TArray<FString> Names;
	for (const TEnumAsByte<ECollisionChannel> Channel : Channels)
	{
		Names.Add(UCollisionProfile::Get()->ReturnChannelNameFromContainerIndex(Channel).ToString());
	}
	return Names.IsEmpty() ? Super::GetNotifyName_Implementation() : TEXT("Ignore ") + FString::Join(Names, TEXT(", "));
}

UKzAnimNotifyState_RotationWindow::UKzAnimNotifyState_RotationWindow()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(220, 110, 170);
#endif
}

void UKzAnimNotifyState_RotationWindow::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyTick(MeshComp, Animation, FrameDeltaTime, EventReference);

	// Towards the target, the combo playing the attack turns it
	if (Towards != EKzRotationTowards::MoveInput)
	{
		return;
	}

	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	const UKzInputHandlerComponent* InputHandler = FindInputHandler(MeshComp);
	if (!Owner || !InputHandler || !Owner->GetWorld() || !Owner->GetWorld()->IsGameWorld())
	{
		return;
	}

	const FVector Direction = InputHandler->GetIntendedInput(KzTags::Input::Move).GetSafeNormal2D();
	if (Direction.IsNearlyZero())
	{
		return;
	}

	// In animation time, like the Move Window
	const FRotator Current = Owner->GetActorRotation();
	const float Desired = Direction.Rotation().Yaw;
	const float Yaw = TurnRate > 0.0f ? FMath::FixedTurn(Current.Yaw, Desired, TurnRate * FrameDeltaTime) : Desired;
	Owner->SetActorRotation(FRotator(Current.Pitch, Yaw, Current.Roll));
}

FString UKzAnimNotifyState_RotationWindow::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("%s %.0f"), Towards == EKzRotationTowards::Target ? TEXT("Rotate to Target") : TEXT("Rotate"), TurnRate);
}

UKzAnimNotifyState_SlowMotionWindow::UKzAnimNotifyState_SlowMotionWindow()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(110, 170, 210);
#endif
}

void UKzAnimNotifyState_SlowMotionWindow::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyTick(MeshComp, Animation, FrameDeltaTime, EventReference);

	// Only in game: a preview would slow its own editor world
	UWorld* World = MeshComp ? MeshComp->GetWorld() : nullptr;
	UKzTimeDilationSubsystem* Subsystem = World && World->IsGameWorld() ? World->GetSubsystem<UKzTimeDilationSubsystem>() : nullptr;
	const FAnimNotifyEvent* Event = EventReference.GetNotify();
	const float Duration = Event ? Event->GetDuration() : 0.0f;
	if (!Subsystem || Duration <= 0.0f)
	{
		return;
	}

	float& Elapsed = WindowTimes.FindOrAdd(FKzWindowKey(MeshComp, this));
	Elapsed += FrameDeltaTime;

	// Never quite frozen: the window would never reach its end
	constexpr float MinWindowDilation = 0.1f;
	const FRichCurve* Curve = SlowMotionCurve.GetRichCurveConst();
	const float Dilation = Curve ? UKzTimeDilationSubsystem::Evaluate(*Curve, Elapsed / Duration, TimeDilation) : TimeDilation.Min;
	Subsystem->SetWorldDilation(this, MeshComp, FMath::Max(Dilation, MinWindowDilation));
}

void UKzAnimNotifyState_SlowMotionWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);

	WindowTimes.Remove(FKzWindowKey(MeshComp, this));
	UWorld* World = MeshComp ? MeshComp->GetWorld() : nullptr;
	if (UKzTimeDilationSubsystem* Subsystem = World ? World->GetSubsystem<UKzTimeDilationSubsystem>() : nullptr)
	{
		Subsystem->ClearWorldDilation(this, MeshComp);
	}
}

FString UKzAnimNotifyState_SlowMotionWindow::GetNotifyName_Implementation() const
{
	return FString::Printf(TEXT("Slow Motion %.1f-%.1f"), TimeDilation.Min, TimeDilation.Max);
}

UKzAnimNotifyState_InputBlockWindow::UKzAnimNotifyState_InputBlockWindow()
{
	Inputs.AddTag(KzTags::Input::Move);
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(130, 130, 130);
#endif
}

void UKzAnimNotifyState_InputBlockWindow::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	if (UKzInputHandlerComponent* InputHandler = FindInputHandler(MeshComp))
	{
		for (const FGameplayTag& Input : Inputs)
		{
			InputHandler->PushInputIgnore(Input, GetSourceID(), true, 0);
		}
	}
}

void UKzAnimNotifyState_InputBlockWindow::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	if (UKzInputHandlerComponent* InputHandler = FindInputHandler(MeshComp))
	{
		for (const FGameplayTag& Input : Inputs)
		{
			InputHandler->RemoveInputIgnore(Input, GetSourceID());
		}
	}
}

FString UKzAnimNotifyState_InputBlockWindow::GetNotifyName_Implementation() const
{
	return Inputs.IsEmpty() ? Super::GetNotifyName_Implementation() : FString::Printf(TEXT("Block %s"), *Inputs.ToStringSimple());
}

FName UKzAnimNotifyState_InputBlockWindow::GetSourceID() const
{
	return FName(*FString::Printf(TEXT("InputBlockWindow_%u"), GetUniqueID()));
}