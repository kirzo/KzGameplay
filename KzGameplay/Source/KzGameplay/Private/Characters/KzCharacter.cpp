// Copyright 2026 kirzo

#include "Characters/KzCharacter.h"
#include "Characters/KzCharacterMovementComponent.h"
#include "Characters/KzCharacterTags.h"
#include "Characters/KzMovementProfile.h"

#include "Abilities/KzAbilitySystemComponent.h"
#include "Abilities/KzCombatSet.h"
#include "Abilities/KzGameplayAbility_Interaction.h"
#include "Abilities/KzHealthSet.h"
#include "Animation/KzAnimationSource.h"
#include "Capabilities/KzCapabilityComponent.h"
#include "Cinematics/KzCinematicSubsystem.h"
#include "Combat/KzCombatTags.h"
#include "Input/KzInputHandlerComponent.h"
#include "Input/KzInputTags.h"
#include "Interaction/KzInteractionTags.h"

#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputActionValue.h"
#include "InputTriggers.h"

AKzCharacter::AKzCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UKzCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	AbilitySystemComponent = CreateDefaultSubobject<UKzAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	CapabilityComponent = CreateDefaultSubobject<UKzCapabilityComponent>(TEXT("CapabilityComponent"));
	InputHandlerComponent = CreateDefaultSubobject<UKzInputHandlerComponent>(TEXT("InputHandlerComponent"));
	HealthSet = CreateDefaultSubobject<UKzHealthSet>(TEXT("HealthSet"));
	CombatSet = CreateDefaultSubobject<UKzCombatSet>(TEXT("CombatSet"));
	DeathAttribute = UKzHealthSet::GetHealthAttribute();

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->PerchRadiusThreshold = 30.0f;
	Movement->PerchAdditionalHeight = 0.0f;

	// Strafing is facing the control rotation, whatever drives it: UKzGameplayAbility_Strafe holds this tag
	FaceControlRotationTags.AddTag(KzTags::Character::State_Strafing);

	// A transportable turns its holders to what they hold, so their movement must not turn them to where it steers them
	RotationRateByTag.Add(KzTags::Interaction::State_Transporting, 0.0f);

	for (FScriptableAction* Action : { &OnPossessedAction, &OnPossessedByAIAction, &OnPossessedByPlayerAction })
	{
		Action->AddContextProperty<AActor*>(TEXT("Character"));
		Action->AddContextProperty<AController*>(TEXT("Controller"));
	}
}

UAbilitySystemComponent* AKzCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void AKzCharacter::GetOwnedGameplayTags(FGameplayTagContainer& TagContainer) const
{
	TagContainer.Reset();
	AbilitySystemComponent->GetOwnedGameplayTags(TagContainer);
}

void AKzCharacter::DisableInput(APlayerController* PlayerController)
{
	Super::DisableInput(PlayerController);

	if (!InputEnabled())
	{
		InputHandlerComponent->ReleaseHeldInputs();
	}
}

bool AKzCharacter::CanJumpWhileFalling() const
{
	const UKzCharacterMovementComponent* KzMovement = Cast<UKzCharacterMovementComponent>(GetCharacterMovement());
	return (KzMovement && KzMovement->IsInCoyoteTime()) || Super::CanJumpWhileFalling();
}

bool AKzCharacter::IsActing() const
{
	return AbilitySystemComponent->HasMatchingGameplayTag(KzTags::Character::State_Acting);
}

void AKzCharacter::BeginActing(bool bTakesHits)
{
	if (!IsActing())
	{
		AbilitySystemComponent->AddLooseGameplayTag(KzTags::Character::State_Acting);

		// What it was doing ends, but for what it always has on, and an interaction, which may be what plays the sequence
		TArray<FGameplayAbilitySpecHandle> Cut;
		for (const FGameplayAbilitySpec& Spec : AbilitySystemComponent->GetActivatableAbilities())
		{
			const UKzGameplayAbility* Ability = Cast<UKzGameplayAbility>(Spec.Ability);
			if (Spec.IsActive() && !(Ability && (Ability->bActivateAbilityOnGranted || Ability->IsA<UKzGameplayAbility_Interaction>())))
			{
				Cut.Add(Spec.Handle);
			}
		}
		for (const FGameplayAbilitySpecHandle& Handle : Cut)
		{
			AbilitySystemComponent->CancelAbilityHandle(Handle);
		}
		InputHandlerComponent->ReleaseHeldInputs();
		ConsumeMovementInputVector();
		GetCharacterMovement()->StopMovementImmediately();

		// Cinematic mode takes the player's input, and gives it back once no one else has it either
		ActingPlayer = Cast<APlayerController>(GetController());
		UKzCinematicSubsystem::PushCinematicMode(ActingPlayer.Get(), this, FKzCinematicSettings());
	}
	SetSparedByActing(!bTakesHits);
}

void AKzCharacter::SetSparedByActing(bool bSpared)
{
	if (bSpared != bSparedByActing)
	{
		bSparedByActing = bSpared;
		bSpared ? AbilitySystemComponent->AddLooseGameplayTag(KzTags::Combat::State_Invulnerable) : AbilitySystemComponent->RemoveLooseGameplayTag(KzTags::Combat::State_Invulnerable);
	}
}

void AKzCharacter::SetPlacedBySequence(bool bPlaced)
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (bPlaced)
	{
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
	}
	else if (IsDead())
	{
		SettleBody();
	}
	else
	{
		Movement->SetDefaultMovementMode();
	}
}

void AKzCharacter::EndActing()
{
	if (!IsActing())
	{
		return;
	}

	InputHandlerComponent->ReleaseHeldInputs();
	SetSparedByActing(false);
	AbilitySystemComponent->RemoveLooseGameplayTag(KzTags::Character::State_Acting);
	UKzCinematicSubsystem::RemoveCinematicMode(ActingPlayer.Get(), this);
	ActingPlayer.Reset();
}

void AKzCharacter::BeginPlay()
{
	// Before Super: what BeginPlay pushes is not taken as the base, and its tags are heard
	BaseWalkSpeed = GetCharacterMovement()->MaxWalkSpeed;
	BaseRotationRate = GetCharacterMovement()->RotationRate.Yaw;
	bBaseOrientRotationToMovement = GetCharacterMovement()->bOrientRotationToMovement;
	bBaseUseControllerDesiredRotation = GetCharacterMovement()->bUseControllerDesiredRotation;

	for (const TPair<FGameplayTag, FKzWalkSpeed>& Entry : WalkSpeedByTag)
	{
		AbilitySystemComponent->RegisterGameplayTagEvent(Entry.Key, EGameplayTagEventType::NewOrRemoved).AddUObject(this, &ThisClass::HandleWalkSpeedTagChanged);
	}

	for (const FGameplayTag& Tag : FaceControlRotationTags)
	{
		AbilitySystemComponent->RegisterGameplayTagEvent(Tag, EGameplayTagEventType::NewOrRemoved).AddUObject(this, &ThisClass::HandleFaceControlRotationTagChanged);
	}

	InputHandlerComponent->OnInputAxis.AddDynamic(this, &ThisClass::HandleInputAxis);

	if (DeathAttribute.IsValid())
	{
		AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(DeathAttribute).AddUObject(this, &ThisClass::HandleDeathAttributeChanged);
	}

	Super::BeginPlay();

	RunPossessionActions();
}

void AKzCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetPossessionActions();

	Super::EndPlay(EndPlayReason);
}

void AKzCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UpdateSlopeMultiplier(DeltaSeconds);
	UpdateRotationRate();
}

void AKzCharacter::PossessedBy(AController* NewController)
{
	AbilitySystemComponent->InitAbilityActorInfo(this, this);

	Super::PossessedBy(NewController);

	// A character placed or spawned is possessed before BeginPlay, which runs them once it is ready for their tasks
	if (HasActorBegunPlay())
	{
		RunPossessionActions();
	}
}

void AKzCharacter::UnPossessed()
{
	ResetPossessionActions();

	Super::UnPossessed();
}

void AKzCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);

	if (IsDead())
	{
		SettleBody();
	}
}

void AKzCharacter::OnReleasedToPool_Implementation()
{
	EndActing();
	if (DeathPlay)
	{
		DeathPlay->Stop(0.0f);
		DeathPlay.Reset();
	}

	AbilitySystemComponent->CancelAllAbilities();
	AbilitySystemComponent->RemoveActiveEffects(FGameplayEffectQuery());

	if (UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance())
	{
		AnimInstance->StopAllMontages(0.0f);
	}

	GetCharacterMovement()->SetDefaultMovementMode();

	AbilitySystemComponent->SetLooseGameplayTagCount(KzTags::Combat::State_Dead, 0);
	SetActorEnableCollision(true);
	EnableInput(nullptr);
}

bool AKzCharacter::IsDead() const
{
	return AbilitySystemComponent->HasMatchingGameplayTag(KzTags::Combat::State_Dead);
}

void AKzCharacter::Die()
{
	DieFrom(FGameplayTagContainer());
}

void AKzCharacter::DieFrom(const FGameplayTagContainer& CauseTags)
{
	if (IsDead())
	{
		return;
	}

	AbilitySystemComponent->AddLooseGameplayTag(KzTags::Combat::State_Dead);
	AbilitySystemComponent->CancelAllAbilities();
	DisableInput(nullptr);

	// Killed in the air, as in a leap, it falls first and settles on landing
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (Movement->IsMovingOnGround())
	{
		SettleBody();
	}
	else
	{
		Movement->Velocity.X = 0.0f;
		Movement->Velocity.Y = 0.0f;
		Movement->SetMovementMode(MOVE_Falling);
	}

	if (DeathAnimation)
	{
		FKzAnimationContext Context;
		Context.Mesh = GetMesh();
		Context.User = this;
		Context.Tags.AddTag(KzTags::Combat::State_Dead);
		Context.Tags.AppendTags(CauseTags);
		DeathPlay = DeathAnimation->Play(Context);
	}

	ReceiveDied();
	OnDied.Broadcast(this);
}

void AKzCharacter::SettleBody()
{
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	SetActorEnableCollision(false);
}

void AKzCharacter::HandleDeathAttributeChanged(const FOnAttributeChangeData& Data)
{
	if (Data.NewValue <= 0.0f && Data.OldValue > 0.0f)
	{
		// Not from the change data: with a Damage meta attribute, Health drops after the effect's own change, which is the only one that has it
		DieFrom(AbilitySystemComponent->GetApplyingEffectTags());
	}
}

void AKzCharacter::RunPossessionActions()
{
	AController* CurrentController = GetController();
	if (!CurrentController || RunningPossessionAction)
	{
		return;
	}

	RunningPossessionAction = CurrentController->IsPlayerController() ? &OnPossessedByPlayerAction : &OnPossessedByAIAction;
	for (FScriptableAction* Action : { &OnPossessedAction, RunningPossessionAction })
	{
		Action->SetContextProperty(TEXT("Character"), static_cast<AActor*>(this));
		Action->SetContextProperty(TEXT("Controller"), CurrentController);
		Action->Run(this);
	}
}

void AKzCharacter::ResetPossessionActions()
{
	if (!RunningPossessionAction)
	{
		return;
	}

	RunningPossessionAction->Reset();
	OnPossessedAction.Reset();
	RunningPossessionAction = nullptr;
}

void AKzCharacter::PushMaxWalkSpeed(FName SourceID, const FKzWalkSpeed& WalkSpeed)
{
	WalkSpeedStack.Push(WalkSpeed, SourceID, WalkSpeed.Priority);
	UpdateMaxWalkSpeed();
}

void AKzCharacter::RemoveMaxWalkSpeed(FName SourceID)
{
	if (WalkSpeedStack.Remove(SourceID) > 0)
	{
		UpdateMaxWalkSpeed();
	}
}

void AKzCharacter::UpdateMaxWalkSpeed()
{
	const float Speed = WalkSpeedStack.IsEmpty() ? BaseWalkSpeed : WalkSpeedStack.Top().Resolve(BaseWalkSpeed);
	GetCharacterMovement()->MaxWalkSpeed = Speed * SlopeMultiplier;
}

void AKzCharacter::UpdateSlopeMultiplier(float DeltaSeconds)
{
	const FRichCurve* Curve = SlopeSpeedCurve.GetRichCurveConst();
	if (!Curve || Curve->GetNumKeys() == 0)
	{
		return;
	}

	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	const FVector Direction = Movement->Velocity.GetSafeNormal2D();
	float Target = 1.0f;
	if (Movement->IsMovingOnGround() && Movement->CurrentFloor.bBlockingHit && !Direction.IsNearlyZero())
	{
		// The ground rises along the movement where its normal leans against it
		const double Slope = FMath::RadiansToDegrees(FMath::Asin(-FVector::DotProduct(Movement->CurrentFloor.HitResult.ImpactNormal, Direction)));
		Target = Curve->Eval(static_cast<float>(Slope));
	}

	const float Multiplier = FMath::FInterpTo(SlopeMultiplier, Target, DeltaSeconds, SlopeInterpSpeed);
	if (Multiplier != SlopeMultiplier)
	{
		SlopeMultiplier = Multiplier;
		UpdateMaxWalkSpeed();
	}
}

void AKzCharacter::UpdateRotationRate()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	const float Speed = static_cast<float>(Movement->Velocity.Size2D());
	float Rate = UKzMovementProfile::Evaluate(RotationRateBySpeed, Speed, BaseRotationRate);
	const UKzCharacterMovementComponent* KzMovement = Cast<UKzCharacterMovementComponent>(Movement);
	if (const UKzMovementProfile* Profile = KzMovement ? KzMovement->GetProfile() : nullptr)
	{
		Rate = UKzMovementProfile::Evaluate(Profile->RotationRate, Speed, Rate);
	}

	for (const TPair<FGameplayTag, float>& Entry : RotationRateByTag)
	{
		if (AbilitySystemComponent->HasMatchingGameplayTag(Entry.Key))
		{
			Rate = FMath::Min(Rate, Entry.Value);
		}
	}
	Movement->RotationRate.Yaw = Rate;
}

void AKzCharacter::HandleWalkSpeedTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	if (NewCount > 0)
	{
		PushMaxWalkSpeed(Tag.GetTagName(), WalkSpeedByTag.FindChecked(Tag));
	}
	else
	{
		RemoveMaxWalkSpeed(Tag.GetTagName());
	}
}

void AKzCharacter::HandleFaceControlRotationTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	const bool bFaceControlRotation = AbilitySystemComponent->HasAnyMatchingGameplayTags(FaceControlRotationTags);
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = !bFaceControlRotation && bBaseOrientRotationToMovement;
	Movement->bUseControllerDesiredRotation = bFaceControlRotation || bBaseUseControllerDesiredRotation;
}

void AKzCharacter::HandleInputAxis(FGameplayTag InputTag, const FInputActionValue& Value, ETriggerEvent TriggerEvent)
{
	if (TriggerEvent != ETriggerEvent::Triggered)
	{
		return;
	}

	const FVector Input = Value.Get<FVector>();

	// Move arrives in world space: the handler's Camera Relative Movement modifier converts it
	if (InputTag.MatchesTagExact(KzTags::Input::Move))
	{
		AddMovementInput(Input);
	}
	else if (InputTag.MatchesTagExact(KzTags::Input::Look))
	{
		AddControllerYawInput(Input.X);
		AddControllerPitchInput(Input.Y);
	}
}