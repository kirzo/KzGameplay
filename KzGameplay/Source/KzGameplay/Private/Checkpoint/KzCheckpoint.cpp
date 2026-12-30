// Copyright 2026 kirzo

#include "Checkpoint/KzCheckpoint.h"
#include "Checkpoint/KzCheckpointSubsystem.h"
#include "Facts/KzFactSubsystem.h"
#include "LocalPlayers/KzLocalPlayersSettings.h"
#include "LocalPlayers/KzLocalPlayersSubsystem.h"
#include "Save/KzSaveComponent.h"
#include "Save/KzSaveSubsystem.h"
#include "Sensors/KzSensorComponent.h"
#include "Sensors/KzSensorTags.h"
#include "Actors/KzStandIn.h"
#include "Math/Geometry/Shapes/KzBox.h"
#include "ScriptableContext.h"
#include "ScriptableTasks/ScriptableActionRunner.h"

#include "Components/ArrowComponent.h"
#include "Components/BillboardComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

#if WITH_EDITOR
#include "Logging/MessageLog.h"
#include "Misc/UObjectToken.h"
#include "UObject/AssetRegistryTagsContext.h"
#endif

#define LOCTEXT_NAMESPACE "KzCheckpoint"

namespace
{
	/** How far above and below its feet it looks for ground. */
	constexpr float SnapRange = 200.0f;

	const FName PlayerContext(TEXT("Player"));
}

AKzCheckpoint::AKzCheckpoint()
{
	PrimaryActorTick.bCanEverTick = false;

	// A Player Start's capsule, so the player spawns at the same height.
	CapsuleComponent = CreateDefaultSubobject<UCapsuleComponent>(TEXT("CapsuleComponent"));
	CapsuleComponent->InitCapsuleSize(40.0f, 92.0f);
	CapsuleComponent->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	CapsuleComponent->SetHiddenInGame(true);
	CapsuleComponent->SetShouldUpdatePhysicsVolume(false);
	RootComponent = CapsuleComponent;

	SensorComponent = CreateDefaultSubobject<UKzSensorComponent>(TEXT("SensorComponent"));
	SensorComponent->SetupAttachment(CapsuleComponent);
	SensorComponent->GameplayTags.AddTag(KzTags::Sensor::Checkpoint);
	SensorComponent->Shape = FKzShapeInstance::Make<FKzBox>(FVector(200.0f, 200.0f, 150.0f));
	SensorComponent->ScanInterval = 0.25f;
	SensorComponent->bAutoActivate = false;
	SensorComponent->ShapeColor = FColor(232, 137, 59);

	SaveComponent = CreateDefaultSubobject<UKzSaveComponent>(TEXT("SaveComponent"));

	ActivationRequirement.AddContextProperty<AActor*>(PlayerContext);
	ActivationAction.AddContextProperty<AActor*>(PlayerContext);
	RespawnAction.AddContextProperty<AActor*>(PlayerContext);

	SetCanBeDamaged(false);
	bReplicates = false;

#if WITH_EDITORONLY_DATA
	ArrowComponent = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	if (ArrowComponent)
	{
		ArrowComponent->bTreatAsASprite = true;
		ArrowComponent->bIsScreenSizeScaled = true;
		ArrowComponent->SetupAttachment(CapsuleComponent);
	}

	SpriteComponent = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	if (SpriteComponent)
	{
		static ConstructorHelpers::FObjectFinderOptional<UTexture2D> SpriteTexture(TEXT("/KzGameplay/EditorResources/Checkpoint"));
		SpriteComponent->Sprite = SpriteTexture.Get();
		SpriteComponent->bIsScreenSizeScaled = true;
		SpriteComponent->SpriteInfo.Category = TEXT("Checkpoints");
		SpriteComponent->SpriteInfo.DisplayName = NSLOCTEXT("KzSpriteCategory", "Checkpoints", "Checkpoints");
		SpriteComponent->SetupAttachment(CapsuleComponent);
	}
#endif
}

#if WITH_EDITOR
const FName AKzCheckpoint::CheckpointTag(TEXT("KzCheckpoint"));
const FName AKzCheckpoint::MapTag(TEXT("KzCheckpointMap"));
const FName AKzCheckpoint::ActorTag(TEXT("KzCheckpointActor"));
#endif

const FKzCheckpointNode* AKzCheckpoint::GetNode() const
{
	const UKzCheckpointGraph* Graph = UKzCheckpointGraph::Get();
	return Graph ? Graph->FindCheckpoint(Checkpoint.ID) : nullptr;
}

FText AKzCheckpoint::GetPlaceName() const
{
	const FKzCheckpointNode* Node = GetNode();
	return Node ? Node->GetPlaceName() : FText::FromString(GetActorNameOrLabel());
}

FString AKzCheckpoint::Describe() const
{
	const FKzCheckpointNode* Node = GetNode();
	return Node && !Node->Label.IsEmpty() ? Node->Label : GetActorNameOrLabel();
}

bool AKzCheckpoint::Activate(APawn* Player)
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It && !Player; ++It)
	{
		Player = It->IsValid() ? (*It)->GetPawn() : nullptr;
	}
	return TryActivate(Player);
}

bool AKzCheckpoint::TryActivate(APawn* Player)
{
	if (bOnce && bActivated)
	{
		return false;
	}

	FScriptableContext Context;
	Context.SetProperty(PlayerContext, static_cast<AActor*>(Player));
	if (!FScriptableRequirement::EvaluateRequirement(this, ActivationRequirement, Context))
	{
		return false;
	}

	// Before the autosave, which keeps them.
	const UKzCheckpointGraph* Graph = UKzCheckpointGraph::Get();
	if (UKzFactSubsystem* Facts = Graph ? UKzFactSubsystem::Get(this) : nullptr)
	{
		FKzFactSet Set;
		Set.Mode = EKzFactSetMode::Raise;
		Graph->GatherFacts(Checkpoint.ID, false, Set.Facts);
		Facts->ApplyFactSet(Set, this);
	}
	bActivated = true;
	GetWorldTimerManager().ClearTimer(RetryTimer);
	if (bOnce)
	{
		StopSensor();
	}

	if (UKzCheckpointSubsystem* Checkpoints = UKzCheckpointSubsystem::Get(this))
	{
		Checkpoints->SetCurrentCheckpoint(this);
	}
	if (UKzSaveSubsystem* Save = bSave ? UKzSaveSubsystem::Get(this) : nullptr)
	{
		Save->Autosave(GetPlaceName());
	}
	ActivationAction.Run(this, Context);
	return true;
}

void AKzCheckpoint::RunRespawnAction(APawn* Player)
{
	FScriptableContext Context;
	Context.SetProperty(PlayerContext, static_cast<AActor*>(Player));
	RespawnActions.Add(FScriptableAction::RunCopy(this, RespawnAction, Context));
}

FTransform AKzCheckpoint::GetPlayerSpot(int32 Slot) const
{
	const float HalfHeight = CapsuleComponent->GetScaledCapsuleHalfHeight();
	const FVector Center(0.0, 0.0, HalfHeight);
	const FVector Feet = UKzLocalPlayersSubsystem::FindPlaceInLine(*GetWorld(), GetActorLocation() - Center, GetActorForwardVector(), Slot, UKzLocalPlayersSettings::Get()->JoinDistance, CapsuleComponent->GetScaledCapsuleRadius(), HalfHeight, this);
	return FTransform(GetActorQuat(), Feet + Center);
}

void AKzCheckpoint::SnapToGround()
{
	const FVector Center(0.0, 0.0, CapsuleComponent->GetScaledCapsuleHalfHeight());
	FVector Ground;
	if (AKzStandIn::FindGround(GetWorld(), GetActorLocation() - Center, CapsuleComponent->GetScaledCapsuleRadius(), SnapRange, SnapRange, ECC_Pawn, this, Ground))
	{
		SetActorLocation(Ground + Center);
	}
}

void AKzCheckpoint::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	SensorComponent->SetVisibility(bActivateOnSensor);
}

void AKzCheckpoint::BeginPlay()
{
	Super::BeginPlay();

	// The save component has already restored it.
	if (bActivateOnSensor && !(bOnce && bActivated))
	{
		SensorComponent->OnObjectBeginOverlap.AddUniqueDynamic(this, &ThisClass::HandleSensed);
		SensorComponent->Activate();
	}
}

void AKzCheckpoint::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(RetryTimer);
	ActivationAction.Reset();
	for (UScriptableActionRunner* Runner : RespawnActions)
	{
		if (Runner)
		{
			Runner->Reset();
		}
	}
	RespawnActions.Reset();

	Super::EndPlay(EndPlayReason);
}

void AKzCheckpoint::HandleSensed(const FKzOverlapResult& OverlapInfo)
{
	APawn* Pawn = Cast<APawn>(OverlapInfo.Actor.Get());
	if (Pawn && Pawn->IsPlayerControlled() && !TryActivate(Pawn) && !(bOnce && bActivated))
	{
		// Not yet, such as during an encounter: again while a player stays inside.
		GetWorldTimerManager().SetTimer(RetryTimer, this, &ThisClass::Retry, FMath::Max(SensorComponent->ScanInterval, 0.1f), true);
	}
}

void AKzCheckpoint::Retry()
{
	bool bAnyInside = false;
	for (APawn* Pawn : SensorComponent->GetSensedActors<APawn>())
	{
		if (Pawn->IsPlayerControlled())
		{
			bAnyInside = true;
			if (TryActivate(Pawn))
			{
				return;
			}
		}
	}
	if (!bAnyInside)
	{
		GetWorldTimerManager().ClearTimer(RetryTimer);
	}
}

void AKzCheckpoint::StopSensor()
{
	SensorComponent->OnObjectBeginOverlap.RemoveDynamic(this, &ThisClass::HandleSensed);

	// Not in the middle of its scan
	GetWorldTimerManager().SetTimerForNextTick(SensorComponent.Get(), &UKzSensorComponent::Deactivate);
}

#if WITH_EDITOR
void AKzCheckpoint::PostEditMove(bool bFinished)
{
	if (bSnapToGround)
	{
		SnapToGround();
	}

	Super::PostEditMove(bFinished);
}

void AKzCheckpoint::GetAssetRegistryTags(FAssetRegistryTagsContext Context) const
{
	Super::GetAssetRegistryTags(Context);

	if (Checkpoint.ID.IsValid())
	{
		const UWorld* World = GetTypedOuter<UWorld>();
		Context.AddTag(FAssetRegistryTag(CheckpointTag, Checkpoint.ID.ToString(), FAssetRegistryTag::TT_Hidden));
		Context.AddTag(FAssetRegistryTag(MapTag, World ? World->GetPackage()->GetName() : FString(), FAssetRegistryTag::TT_Hidden));
		Context.AddTag(FAssetRegistryTag(ActorTag, GetActorGuid().ToString(), FAssetRegistryTag::TT_Hidden));
	}
}

void AKzCheckpoint::CheckForErrors()
{
	Super::CheckForErrors();

	FText Problem;
	if (!Checkpoint.ID.IsValid())
	{
		Problem = LOCTEXT("NoCheckpoint", "has no checkpoint: pick its node in Checkpoint.");
	}
	else if (!GetNode())
	{
		Problem = LOCTEXT("MissingCheckpoint", "has a checkpoint the Checkpoint Graph doesn't have, or no graph is set in Project Settings -> Kz Checkpoints.");
	}
	else
	{
		for (TActorIterator<AKzCheckpoint> It(GetWorld()); It; ++It)
		{
			if (*It != this && It->Checkpoint.ID == Checkpoint.ID)
			{
				Problem = FText::Format(LOCTEXT("SameCheckpoint", "is the same checkpoint as {0}: one actor each."), FText::FromString(It->GetActorNameOrLabel()));
				break;
			}
		}
	}

	if (!Problem.IsEmpty())
	{
		FMessageLog(TEXT("MapCheck")).Error()->AddToken(FUObjectToken::Create(this))->AddToken(FTextToken::Create(Problem));
	}
}
#endif

#undef LOCTEXT_NAMESPACE