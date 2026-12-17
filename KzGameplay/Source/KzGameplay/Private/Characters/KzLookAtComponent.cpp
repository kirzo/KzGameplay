// Copyright 2026 kirzo

#include "Characters/KzLookAtComponent.h"
#include "Combat/KzCombatTags.h"
#include "Factions/KzFactionLibrary.h"
#include "Kismet/KzSystemLibrary.h"
#include "Scoring/KzTargetScoringLibrary.h"
#include "Sensors/KzSensorComponent.h"
#include "Sensors/KzSensorTags.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameplayTagAssetInterface.h"

namespace
{
	constexpr float MinDistance = 10.0f;

	// Another perceived one takes over only when it scores this much more than the current one, so the head doesn't flick between two
	constexpr float PerceivedSwitchRatio = 1.25f;

	constexpr float NotPerceived = -1.0f;

	const USceneComponent* GetMeshOf(const AActor* Actor)
	{
		if (const ACharacter* Character = Cast<ACharacter>(Actor))
		{
			return Character->GetMesh();
		}
		if (const USkeletalMeshComponent* Mesh = Actor->FindComponentByClass<USkeletalMeshComponent>())
		{
			return Mesh;
		}
		return Actor->GetRootComponent();
	}
}

UKzLookAtComponent::UKzLookAtComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	WeightByTag.Add(KzTags::Combat::State_Dead, 0.0f);
}

void UKzLookAtComponent::BeginPlay()
{
	Super::BeginPlay();

	if (bLookAtPerceived && !IsNetMode(NM_DedicatedServer))
	{
		SetComponentTickEnabled(true);
	}
}

void UKzLookAtComponent::AddLookAt(UObject* Source, AActor* Target, FName Socket, int32 Priority)
{
	if (!Target)
	{
		RemoveLookAt(Source);
		return;
	}
	if (!Source)
	{
		return;
	}

	FRequest* Request = Requests.FindByPredicate([Source](const FRequest& Existing) { return Existing.Source == Source; });
	if (!Request)
	{
		Request = &Requests.AddDefaulted_GetRef();
		Request->Source = Source;
	}
	Request->Target = Target;
	Request->Socket = Socket;
	Request->Priority = Priority;

	if (!IsNetMode(NM_DedicatedServer))
	{
		SetComponentTickEnabled(true);
	}
}

void UKzLookAtComponent::RemoveLookAt(UObject* Source)
{
	Requests.RemoveAll([Source](const FRequest& Request) { return Request.Source == Source; });
}

void UKzLookAtComponent::AddWeightLimit(const UObject* Source, float Weight)
{
	WeightLimits.Add({ Source, Weight });
}

void UKzLookAtComponent::RemoveWeightLimit(const UObject* Source)
{
	const int32 Index = WeightLimits.IndexOfByPredicate([Source](const FWeightLimit& Limit) { return Limit.Source == Source; });
	if (Index != INDEX_NONE)
	{
		WeightLimits.RemoveAt(Index);
	}
}

FVector UKzLookAtComponent::GetEyesLocation() const
{
	const USceneComponent* Mesh = GetMeshOf(GetOwner());
	return Mesh ? Mesh->GetSocketLocation(EyesSocket) : GetOwner()->GetActorLocation();
}

void UKzLookAtComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (bLookAtPerceived)
	{
		UpdatePerceived();
	}

	Requests.RemoveAll([](const FRequest& Request) { return !Request.Source.IsValid() || !Request.Target.IsValid(); });
	const FRequest* Request = GetRequest();

	const FQuat Body = GetOwner()->GetActorQuat();
	const FVector Eyes = GetEyesLocation();
	if (Request)
	{
		const FVector Direction = Body.UnrotateVector(GetTargetPoint(*Request) - Eyes);
		const FRotator Wanted = Direction.Rotation();
		const float WantedYaw = FMath::Clamp(static_cast<float>(Wanted.Yaw), -MaxYaw, MaxYaw);
		const float WantedPitch = FMath::Clamp(static_cast<float>(Wanted.Pitch), -MaxPitchDown, MaxPitchUp);

		// From nothing it starts on the target, instead of turning from wherever it last looked
		const bool bSnap = Alpha <= 0.0f;
		Yaw = bSnap ? WantedYaw : FMath::FInterpTo(Yaw, WantedYaw, DeltaTime, TurnSpeed);
		Pitch = bSnap ? WantedPitch : FMath::FInterpTo(Pitch, WantedPitch, DeltaTime, TurnSpeed);
		Distance = FMath::Max(static_cast<float>(Direction.Size()), MinDistance);
	}

	const float WantedAlpha = Request ? GetWeight() : 0.0f;
	Alpha = BlendTime > 0.0f ? FMath::FInterpConstantTo(Alpha, WantedAlpha, DeltaTime, 1.0f / BlendTime) : WantedAlpha;
	Location = Eyes + Body.RotateVector(FRotator(Pitch, Yaw, 0.0f).Vector() * Distance);

	if (!bLookAtPerceived && !Request && Alpha <= 0.0f)
	{
		SetComponentTickEnabled(false);
	}
}

const UKzLookAtComponent::FRequest* UKzLookAtComponent::GetRequest() const
{
	const FRequest* Request = nullptr;
	for (const FRequest& Candidate : Requests)
	{
		if (Candidate.Source.IsValid() && Candidate.Target.IsValid() && (!Request || Candidate.Priority >= Request->Priority))
		{
			Request = &Candidate;
		}
	}
	return Request;
}

void UKzLookAtComponent::UpdatePerceived()
{
	if (!PerceptionSensor.IsValid())
	{
		PerceptionSensor = UKzSystemLibrary::FindComponentByGameplayTag<UKzSensorComponent>(GetOwner(), KzTags::Sensor::Perception);
	}

	AActor* Best = nullptr;
	float BestScore = NotPerceived;
	float CurrentScore = NotPerceived;
	if (const UKzSensorComponent* Sensor = PerceptionSensor.Get())
	{
		for (const FKzOverlapResult& Overlap : Sensor->GetOverlapInfos())
		{
			AActor* Actor = Overlap.Actor.Get();
			const float Score = ScorePerceived(Actor);
			if (Actor && Actor == PerceivedTarget.Get())
			{
				CurrentScore = Score;
			}
			if (Score > BestScore)
			{
				Best = Actor;
				BestScore = Score;
			}
		}
	}

	if (CurrentScore <= NotPerceived || BestScore > CurrentScore * PerceivedSwitchRatio)
	{
		PerceivedTarget = Best;
	}

	if (AActor* Target = PerceivedTarget.Get())
	{
		AddLookAt(this, Target, NAME_None, PerceivedPriority);
	}
	else
	{
		RemoveLookAt(this);
	}
}

float UKzLookAtComponent::ScorePerceived(const AActor* Actor) const
{
	const AActor* Owner = GetOwner();
	if (!Actor || Actor == Owner || UKzFactionLibrary::GetAttitude(Owner, Actor) != PerceivedAttitude)
	{
		return NotPerceived;
	}
	const FVector Offset = Owner->GetActorQuat().UnrotateVector(Actor->GetActorLocation() - Owner->GetActorLocation());
	if (Offset.SizeSquared() > FMath::Square(PerceivedMaxDistance) || FMath::Abs(Offset.Rotation().Yaw) > MaxYaw)
	{
		return NotPerceived;
	}
	return UKzTargetScoringLibrary::EvaluateTarget(FKzTransformSource(Owner), FKzTransformSource(Actor), PerceivedScoring);
}

float UKzLookAtComponent::GetWeight() const
{
	float Weight = 1.0f;

	const IGameplayTagAssetInterface* TagOwner = Cast<IGameplayTagAssetInterface>(GetOwner());
	if (TagOwner && !WeightByTag.IsEmpty())
	{
		FGameplayTagContainer Tags;
		TagOwner->GetOwnedGameplayTags(Tags);
		for (const TPair<FGameplayTag, float>& Pair : WeightByTag)
		{
			if (Tags.HasTag(Pair.Key))
			{
				Weight = FMath::Min(Weight, Pair.Value);
			}
		}
	}

	for (const FWeightLimit& Limit : WeightLimits)
	{
		Weight = FMath::Min(Weight, Limit.Weight);
	}

	return FMath::Clamp(Weight, 0.0f, 1.0f);
}

FVector UKzLookAtComponent::GetTargetPoint(const FRequest& Request)
{
	const AActor* Target = Request.Target.Get();
	if (!Request.Socket.IsNone())
	{
		if (const USceneComponent* Mesh = GetMeshOf(Target))
		{
			return Mesh->GetSocketLocation(Request.Socket);
		}
	}

	if (const UKzLookAtComponent* Other = Target->FindComponentByClass<UKzLookAtComponent>())
	{
		return Other->GetEyesLocation();
	}

	FVector Eyes;
	FRotator Rotation;
	Target->GetActorEyesViewPoint(Eyes, Rotation);
	return Eyes;
}

void UKzLookAtComponent::OnAcquiredFromPool_Implementation()
{
	if (bLookAtPerceived && !IsNetMode(NM_DedicatedServer))
	{
		SetComponentTickEnabled(true);
	}
}

void UKzLookAtComponent::OnReleasedToPool_Implementation()
{
	Requests.Reset();
	WeightLimits.Reset();
	PerceivedTarget.Reset();
	Alpha = 0.0f;
	SetComponentTickEnabled(false);
}