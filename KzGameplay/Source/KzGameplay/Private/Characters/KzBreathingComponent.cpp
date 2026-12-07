// Copyright 2026 kirzo

#include "Characters/KzBreathingComponent.h"
#include "Characters/KzCharacterTags.h"
#include "Combat/KzCombatTags.h"

#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameplayCueManager.h"
#include "GameplayTagAssetInterface.h"
#include "Sound/SoundBase.h"

namespace
{
	const FName EffortParameter(TEXT("Effort"));

	constexpr float MinPeriod = 0.1f;
	constexpr float MuteFadeOut = 0.2f;
}

UKzBreathingComponent::UKzBreathingComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	MuteTags.AddTag(KzTags::Combat::State_Dead);
	ExhaleCue = KzTags::Character::GameplayCue_Breath;
}

void UKzBreathingComponent::AddEffort(float Amount)
{
	Effort = FMath::Clamp(Effort + Amount, 0.0f, 1.0f);
}

void UKzBreathingComponent::BeginPlay()
{
	Super::BeginPlay();

	if (IsNetMode(NM_DedicatedServer))
	{
		SetComponentTickEnabled(false);
		return;
	}

	for (UActorComponent* Component : GetOwner()->GetComponents())
	{
		if (Cast<IGameplayTagAssetInterface>(Component))
		{
			TagComponents.Add(Component);
		}
	}

	// The first breath starts within a second, so characters that begin together don't breathe in step
	BreathTime = FMath::FRand() * BreathPeriod;

	if (bOnlyPlayerControlled)
	{
		if (APawn* Pawn = Cast<APawn>(GetOwner()))
		{
			Pawn->ReceiveControllerChangedDelegate.AddDynamic(this, &UKzBreathingComponent::HandleControllerChanged);
		}
		UpdatePlayerControl();
	}
}

void UKzBreathingComponent::HandleControllerChanged(APawn* Pawn, AController* OldController, AController* NewController)
{
	UpdatePlayerControl();
}

void UKzBreathingComponent::UpdatePlayerControl()
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const APlayerController* Player = Pawn ? Pawn->GetController<APlayerController>() : nullptr;
	const bool bControlled = Player && Player->IsLocalController();
	if (!bControlled)
	{
		FadeOutSounds();
	}
	SetComponentTickEnabled(bControlled);
}

void UKzBreathingComponent::FadeOutSounds()
{
	for (const TWeakObjectPtr<UAudioComponent>& Sound : Sounds)
	{
		if (UAudioComponent* Audio = Sound.Get())
		{
			Audio->FadeOut(MuteFadeOut, 0.0f);
		}
	}
	Sounds.Reset();
}

void UKzBreathingComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	FGameplayTagContainer Tags;
	GatherTags(Tags);
	UpdateEffort(Tags, DeltaTime);

	const bool bNowMuted = Tags.HasAny(MuteTags);
	if (bNowMuted && !bMuted)
	{
		FadeOutSounds();
	}
	bMuted = bNowMuted;

	BreathTime += DeltaTime;
	if (BreathTime >= BreathPeriod)
	{
		StartBreath(Tags);
	}
	else if (!bExhaled && BreathTime >= BreathPeriod * InhaleFraction)
	{
		Exhale(Tags);
	}
	Phase = BreathTime / BreathPeriod;
}

void UKzBreathingComponent::GatherTags(FGameplayTagContainer& OutTags) const
{
	auto Append = [&OutTags](const UObject* Object)
	{
		// Implementations may reset the container they fill
		if (const IGameplayTagAssetInterface* TagOwner = Cast<IGameplayTagAssetInterface>(Object))
		{
			FGameplayTagContainer Owned;
			TagOwner->GetOwnedGameplayTags(Owned);
			OutTags.AppendTags(Owned);
		}
	};

	Append(GetOwner());
	for (const TWeakObjectPtr<UActorComponent>& Component : TagComponents)
	{
		Append(Component.Get());
	}
}

void UKzBreathingComponent::UpdateEffort(const FGameplayTagContainer& Tags, float DeltaTime)
{
	FGameplayTagContainer Held;
	bool bTiring = false;
	for (const TPair<FGameplayTag, FKzEffortSource>& Source : EffortByTag)
	{
		if (!Tags.HasTag(Source.Key))
		{
			continue;
		}

		Held.AddTag(Source.Key);
		if (!HeldEffortTags.HasTagExact(Source.Key))
		{
			Effort += Source.Value.OnAdded;
		}
		Effort += Source.Value.PerSecond * DeltaTime;
		bTiring |= Source.Value.PerSecond > 0.0f;
	}
	HeldEffortTags = MoveTemp(Held);

	if (!bTiring)
	{
		Effort -= Recovery * DeltaTime;
	}
	Effort = FMath::Clamp(Effort, 0.0f, 1.0f);
}

void UKzBreathingComponent::StartBreath(const FGameplayTagContainer& Tags)
{
	const FKzBreathingState* State = nullptr;
	StateTag = FGameplayTag();
	for (const TPair<FGameplayTag, FKzBreathingState>& Pair : StatesByTag)
	{
		if (Tags.HasTag(Pair.Key) && (!State || Pair.Value.Priority > State->Priority))
		{
			State = &Pair.Value;
			StateTag = Pair.Key;
		}
	}

	const TArray<FKzBreathLevel>& StateLevels = State && !State->Levels.IsEmpty() ? State->Levels : Levels;
	const FKzBreathLevel* Level = nullptr;
	for (const FKzBreathLevel& Candidate : StateLevels)
	{
		if (Effort >= Candidate.MinEffort)
		{
			Level = &Candidate;
		}
	}

	BreathTime = 0.0f;
	BreathPeriod = Level ? FMath::Max(FMath::FRandRange(Level->Period.Min, Level->Period.Max), MinPeriod) : 1.0f;
	Depth = Level ? Level->Depth : 0.0f;
	ExhaleSound = Level ? Level->ExhaleSound.Get() : nullptr;
	bExhaled = !Level;

	if (Level && !bMuted)
	{
		PlaySound(Level->InhaleSound);
	}
}

void UKzBreathingComponent::Exhale(const FGameplayTagContainer& Tags)
{
	bExhaled = true;
	if (bMuted)
	{
		return;
	}

	PlaySound(ExhaleSound);

	AActor* Owner = GetOwner();
	USceneComponent* Mouth = GetMouthComponent();
	if (Mouth && ExhaleCue.IsValid() && ExhaleCueTags.RequirementsMet(Tags))
	{
		FGameplayCueParameters Parameters;
		Parameters.Instigator = Owner;
		Parameters.TargetAttachComponent = Mouth;
		Parameters.Location = Mouth->GetSocketLocation(MouthSocket);
		Parameters.Normal = Owner->GetActorForwardVector();
		Parameters.RawMagnitude = Effort;
		Parameters.NormalizedMagnitude = Effort;
		UGameplayCueManager::ExecuteGameplayCue_NonReplicated(Owner, ExhaleCue, Parameters);
	}
}

void UKzBreathingComponent::PlaySound(USoundBase* Sound)
{
	USceneComponent* Mouth = GetMouthComponent();
	if (!Sound || !Mouth)
	{
		return;
	}

	// Created stopped: SpawnSoundAttached would play before the parameters are set
	FAudioDevice::FCreateComponentParams Params(GetWorld(), GetOwner());
	Params.SetLocation(Mouth->GetSocketLocation(MouthSocket));
	UAudioComponent* Audio = FAudioDevice::CreateComponent(Sound, Params);
	if (!Audio)
	{
		return;
	}

	Audio->AttachToComponent(Mouth, FAttachmentTransformRules::SnapToTargetNotIncludingScale, MouthSocket);
	Audio->SetFloatParameter(EffortParameter, Effort);
	if (const FKzBreathingState* State = StatesByTag.Find(StateTag))
	{
		for (const TPair<FName, float>& Parameter : State->SoundParameters)
		{
			Audio->SetFloatParameter(Parameter.Key, Parameter.Value);
		}
	}
	Audio->Play();

	Sounds.RemoveAll([](const TWeakObjectPtr<UAudioComponent>& Playing) { return !Playing.IsValid(); });
	Sounds.Add(Audio);
}

USceneComponent* UKzBreathingComponent::GetMouthComponent() const
{
	const AActor* Owner = GetOwner();
	if (const ACharacter* Character = Cast<ACharacter>(Owner))
	{
		return Character->GetMesh();
	}
	if (USkeletalMeshComponent* Mesh = Owner->FindComponentByClass<USkeletalMeshComponent>())
	{
		return Mesh;
	}
	return Owner->GetRootComponent();
}