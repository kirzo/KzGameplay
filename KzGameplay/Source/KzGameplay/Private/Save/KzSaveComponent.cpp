// Copyright 2026 kirzo

#include "Save/KzSaveComponent.h"
#include "Save/KzSaveSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

UKzSaveComponent::UKzSaveComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	bWantsInitializeComponent = true;
}

void UKzSaveComponent::InitializeComponent()
{
	Super::InitializeComponent();

	// Editor previews initialize components too; only play restores.
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}

	// Before any actor of the level, or this one if spawned while playing, begins play.
	UKzSaveSubsystem* Subsystem = UKzSaveSubsystem::Get(this);
	if (Subsystem && !Subsystem->RegisterComponent(this))
	{
		GetOwner()->Destroy();
	}
}

void UKzSaveComponent::BeginPlay()
{
	Super::BeginPlay();

	if (bHasBeenRestored)
	{
		OnStateRestored.Broadcast();
	}
}

void UKzSaveComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UKzSaveSubsystem* Subsystem = UKzSaveSubsystem::Get(this))
	{
		// Leaving for another map, the engine destroys the players' pawns before the rest ends play
		const bool bTravelling = EndPlayReason == EEndPlayReason::Destroyed && GetWorld()->bIsTearingDown;
		Subsystem->UnregisterComponent(this, bTravelling ? EEndPlayReason::LevelTransition : EndPlayReason);
	}

	Super::EndPlay(EndPlayReason);
}

void UKzSaveComponent::CaptureState()
{
	if (UKzSaveSubsystem* Subsystem = UKzSaveSubsystem::Get(this))
	{
		Subsystem->CaptureComponent(this);
	}
}

bool UKzSaveComponent::IsPlaced() const
{
	const UKzSaveComponent* Archetype = Cast<UKzSaveComponent>(GetArchetype());
	return UniqueSaveID.IsValid() && (!Archetype || Archetype == this || Archetype->UniqueSaveID != UniqueSaveID);
}

#if WITH_EDITOR
void UKzSaveComponent::OnComponentCreated()
{
	Super::OnComponentCreated();

	// Only actors placed in the editor get an id; one spawned while playing has no place to be known by.
	const UWorld* World = GetWorld();
	if (!IsTemplate() && World && !World->IsGameWorld() && !IsPlaced())
	{
		UniqueSaveID = FGuid::NewGuid();
	}
}

void UKzSaveComponent::PostDuplicate(bool bDuplicateForPIE)
{
	Super::PostDuplicate(bDuplicateForPIE);

	// Of another placed one; an actor's construction duplicates its class's, which has no place
	if (!bDuplicateForPIE && !IsTemplate() && IsPlaced())
	{
		UniqueSaveID = FGuid::NewGuid();
	}
}

void UKzSaveComponent::PostEditImport()
{
	Super::PostEditImport();

	// Pasting brings the copied id along.
	if (!IsTemplate())
	{
		UniqueSaveID = FGuid::NewGuid();
	}
}

void UKzSaveComponent::PostLoad()
{
	Super::PostLoad();

	// Saved as if the construction script made it, a map would get another one each time it loads
	RemoveUCSModifiedProperties({ FindFProperty<FProperty>(StaticClass(), GET_MEMBER_NAME_CHECKED(ThisClass, UniqueSaveID)) });

	// Placed before its class had this component: an id from the actor's, the same on every load and kept by the cook.
	const AActor* Owner = GetOwner();
	if (!IsTemplate() && !IsPlaced() && Owner && Owner->HasAnyFlags(RF_WasLoaded) && Owner->GetActorGuid().IsValid())
	{
		UniqueSaveID = FGuid::NewDeterministicGuid(Owner->GetActorGuid().ToString() + GetName());
	}
}
#endif