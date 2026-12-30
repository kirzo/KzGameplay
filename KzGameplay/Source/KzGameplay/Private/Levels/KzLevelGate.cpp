// Copyright 2026 kirzo

#include "Levels/KzLevelGate.h"
#include "Levels/KzLevelSubsystem.h"
#include "Facts/KzFactSubsystem.h"
#include "Interaction/KzInteractableComponent.h"
#include "Math/Geometry/Shapes/KzBox.h"

#include "Components/ArrowComponent.h"
#include "Components/BillboardComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/Package.h"

#if WITH_EDITOR
#include "Logging/MessageLog.h"
#include "Misc/UObjectToken.h"
#endif

#define LOCTEXT_NAMESPACE "KzLevelGate"

AKzLevelGate::AKzLevelGate()
{
	PrimaryActorTick.bCanEverTick = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("RootComponent"));

	// A doorway, inside its level
	InteractableComponent = CreateDefaultSubobject<UKzInteractableComponent>(TEXT("InteractableComponent"));
	InteractableComponent->SetupAttachment(RootComponent);
	InteractableComponent->SetRelativeLocation(FVector(-100.0, 0.0, 100.0));
	InteractableComponent->Shape = FKzShapeInstance::Make<FKzBox>(FVector(100.0, 100.0, 100.0));
	InteractableComponent->ShapeColor = FColor(136, 120, 218);
	InteractableComponent->PromptText = LOCTEXT("Prompt", "Enter");
	InteractableComponent->MaxInteractors = 0;
	InteractableComponent->KeepAliveRange = 300.0f;
	InteractableComponent->bAutoActivate = false;

	SetCanBeDamaged(false);
	bReplicates = false;

#if WITH_EDITORONLY_DATA
	ArrowComponent = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	if (ArrowComponent)
	{
		ArrowComponent->bTreatAsASprite = true;
		ArrowComponent->bIsScreenSizeScaled = true;
		ArrowComponent->SetupAttachment(RootComponent);
	}

	SpriteComponent = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	if (SpriteComponent)
	{
		static ConstructorHelpers::FObjectFinderOptional<UTexture2D> SpriteTexture(TEXT("/KzGameplay/EditorResources/LevelGate"));
		SpriteComponent->Sprite = SpriteTexture.Get();
		SpriteComponent->bIsScreenSizeScaled = true;
		SpriteComponent->SpriteInfo.Category = TEXT("LevelGates");
		SpriteComponent->SpriteInfo.DisplayName = NSLOCTEXT("KzSpriteCategory", "LevelGates", "Level Gates");
		SpriteComponent->SetupAttachment(RootComponent);
	}
#endif
}

void AKzLevelGate::BeginPlay()
{
	Super::BeginPlay();

	if (!UKzLevelSubsystem::Get(this))
	{
		UE_LOG(LogKzLevels, Warning, TEXT("%s leads nowhere: gates work in the Persistent Map of Project Settings -> Kz Levels, which loads their levels. Play does it from the map of any level; Simulate, network play and other processes play that map alone."), *GetActorNameOrLabel());
		SetActorTickEnabled(false);
	}
	else if (CrossBy == EKzLevelGateCrossing::Interact)
	{
		InteractableComponent->SetActive(true);
	}
}

void AKzLevelGate::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	OpenAction.Reset();

	Super::EndPlay(EndPlayReason);
}

void AKzLevelGate::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const UKzLevelSubsystem* Levels = UKzLevelSubsystem::Get(this);
	if (!Levels || !Levels->CanCross(*this))
	{
		SetReady(0, 0);
		HeldTime = 0.0f;
		Armed.Reset();
		return;
	}

	int32 Ready = 0;
	int32 Total = 0;
	for (const APawn* Pawn : Levels->GetPlayerPawns())
	{
		++Total;
		if (!IsReady(*Pawn))
		{
			Armed.AddUnique(Pawn);
		}
		else if (Armed.Contains(Pawn))
		{
			++Ready;
		}
	}
	SetReady(Ready, Total);

	if (Ready == 0 || (Who == EKzLevelGateWho::Everyone && Ready < Total))
	{
		HeldTime = 0.0f;
		bToldLocked = false;
		return;
	}
	if (CrossBy == EKzLevelGateCrossing::Script)
	{
		return;
	}

	const EKzLevelGateLock Lock = GetLock();
	if (Lock != EKzLevelGateLock::None)
	{
		HeldTime = 0.0f;
		if (!bToldLocked)
		{
			bToldLocked = true;
			OnLocked.Broadcast(Lock);
		}
		return;
	}

	HeldTime += DeltaSeconds;
	if (HeldTime >= HoldTime)
	{
		Armed.Reset();
		InteractableComponent->StopAllInteractions(EKzInteractionEndReason::Completed);
		Cross();
	}
}

bool AKzLevelGate::Cross()
{
	UKzLevelSubsystem* Levels = UKzLevelSubsystem::Get(this);
	return Levels && GetLock() == EKzLevelGateLock::None && Levels->Cross(*this);
}

EKzLevelGateLock AKzLevelGate::GetLock() const
{
	const UKzLevelGraph* Graph = UKzLevelGraph::Get();
	const FKzLevelConnection* Exit = Graph ? Graph->FindExit(Gate.ID) : nullptr;
	if (!Exit)
	{
		return EKzLevelGateLock::NoExit;
	}

	const UKzFactSubsystem* Facts = UKzFactSubsystem::Get(this);
	for (const TPair<FGameplayTag, int32>& Fact : Exit->RequiredFacts)
	{
		if (!Facts || Facts->GetFactCount(Fact.Key) < Fact.Value)
		{
			return EKzLevelGateLock::Facts;
		}
	}
	return FScriptableRequirement::EvaluateRequirement(const_cast<AKzLevelGate*>(this), Requirement) ? EKzLevelGateLock::None : EKzLevelGateLock::Requirement;
}

bool AKzLevelGate::IsReady(const APawn& Pawn) const
{
	if (CrossBy == EKzLevelGateCrossing::Interact)
	{
		return InteractableComponent->IsActorInteracting(&Pawn);
	}

	const FVector Location = Pawn.GetActorLocation();
	const FKzShapeInstance Shape = InteractableComponent->Shape * InteractableComponent->GetComponentScale();
	if (!Shape.IntersectsPoint(InteractableComponent->GetComponentLocation(), InteractableComponent->GetComponentQuat(), Location))
	{
		return false;
	}
	if (CrossBy != EKzLevelGateCrossing::WalkToward)
	{
		return true;
	}

	// One in the floor or the ceiling has no way out to walk along: towards its middle
	FVector Out = GetActorForwardVector().GetSafeNormal2D(0.1);
	if (Out.IsZero())
	{
		Out = (GetActorLocation() - Location).GetSafeNormal2D();
	}
	return (Pawn.GetLastMovementInputVector().GetSafeNormal2D() | Out) > 0.5;
}

void AKzLevelGate::SetReady(int32 Ready, int32 Total)
{
	if (Ready != ReadyCount || Total != PlayerCount)
	{
		ReadyCount = Ready;
		PlayerCount = Total;
		OnReadyChanged.Broadcast(Ready, Total);
	}
}

FVector AKzLevelGate::GetWayIn() const
{
	const FVector In = -GetActorForwardVector().GetSafeNormal2D(0.1);
	return In.IsZero() ? GetActorUpVector().GetSafeNormal2D() : In;
}

void AKzLevelGate::SetOpen(bool bInOpen)
{
	if (bOpen == bInOpen)
	{
		return;
	}

	bOpen = bInOpen;
	if (bOpen)
	{
		OpenAction.Run(this);
		OnOpened.Broadcast();
	}
	else
	{
		OpenAction.Reset();
		OnClosed.Broadcast();
	}
}

void AKzLevelGate::SetDoorHidden(bool bInHidden)
{
	if (bInHidden)
	{
		TArray<AActor*> Door = { this };
		GetAttachedActors(Door, false, true);
		for (AActor* Actor : Door)
		{
			if (!Actor->IsHidden())
			{
				HiddenDoor.Add(Actor, Actor->GetActorEnableCollision());
				Actor->SetActorHiddenInGame(true);
				Actor->SetActorEnableCollision(false);
			}
		}
		return;
	}

	for (const TPair<TWeakObjectPtr<AActor>, bool>& Hidden : HiddenDoor)
	{
		if (AActor* Actor = Hidden.Key.Get())
		{
			Actor->SetActorHiddenInGame(false);
			Actor->SetActorEnableCollision(Hidden.Value);
		}
	}
	HiddenDoor.Reset();
}

void AKzLevelGate::UpdateAcross(const FVector& From, const FVector& To, bool& bAcross) const
{
	const FVector Out = GetActorForwardVector();
	const double Before = (From - GetActorLocation()) | Out;
	const double After = (To - GetActorLocation()) | Out;
	if ((Before < 0.0) == (After < 0.0))
	{
		return;
	}

	// Its plane goes on past the wall: only through the doorway, or past its frame by a character's width, counts
	const FVector Through = FMath::Lerp(From, To, Before / (Before - After));
	if (InteractableComponent->Bounds.GetBox().ExpandBy(100.0).IsInsideOrOn(Through))
	{
		bAcross = After >= 0.0;
	}
}

bool AKzLevelGate::CanInteract_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* Interactable)
{
	const UKzLevelSubsystem* Levels = UKzLevelSubsystem::Get(this);
	return Levels && Levels->CanCross(*this);
}

EKzInteractionResult AKzLevelGate::GetInteractionResult_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* Interactable)
{
	return EKzInteractionResult::Continuous;
}

void AKzLevelGate::OnInteractionBegun_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* Interactable, const FKzInteraction& Interaction)
{
	Interaction.SetCancelable();
}

bool AKzLevelGate::GetInteractionAvailability_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* Interactable, FGameplayTag& OutReason)
{
	return GetLock() == EKzLevelGateLock::None;
}

#if WITH_EDITOR
void AKzLevelGate::CheckForErrors()
{
	Super::CheckForErrors();

	const UKzLevelGraph* Graph = UKzLevelGraph::Get();
	const FKzLevelNode* Level = Graph ? Graph->FindLevelOfGate(Gate.ID) : nullptr;
	const UWorld* Map = GetTypedOuter<UWorld>();

	FText Problem;
	if (!Graph)
	{
		Problem = LOCTEXT("NoGraph", "needs a Level Graph: pick the game's in Project Settings -> Kz Levels.");
	}
	else if (!Gate.ID.IsValid())
	{
		Problem = LOCTEXT("NoGate", "has no gate: pick one of its level in Gate.");
	}
	else if (!Level)
	{
		Problem = LOCTEXT("MissingGate", "has a gate the Level Graph doesn't have.");
	}
	else if (Map && Level->Map.GetLongPackageName() != Map->GetPackage()->GetName())
	{
		Problem = FText::Format(LOCTEXT("OtherLevel", "has a gate of {0}, which is another level."), Level->GetPlaceName());
	}
	else
	{
		for (TActorIterator<AKzLevelGate> It(GetWorld()); It; ++It)
		{
			if (*It != this && It->Gate.ID == Gate.ID)
			{
				Problem = FText::Format(LOCTEXT("SameGate", "is the same gate as {0}: one actor each."), FText::FromString(It->GetActorNameOrLabel()));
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