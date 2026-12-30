// Copyright 2026 kirzo

#include "Levels/KzLevelSubsystem.h"
#include "Levels/KzLevelGate.h"
#include "Levels/KzLevelGraph.h"
#include "Levels/KzLevelSettings.h"
#include "Actors/KzStandIn.h"
#include "Cinematics/KzCinematicSubsystem.h"
#include "Equipment/KzEquipmentComponent.h"
#include "Facts/KzFactSubsystem.h"
#include "LocalPlayers/KzLocalPlayersSubsystem.h"
#include "Save/KzSaveSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Level.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY(LogKzLevels);

namespace KzLevels
{
	/** How far from the gate, in cm, whoever goes through has to be for it to close behind them. */
	constexpr double Clearance = 150.0;

	/** How far into the level, in cm, they appear from the gate they arrive at. */
	constexpr double ArrivalDistance = 100.0;

	/** From one to the next, in cm, when they are placed side by side. */
	constexpr double PlaceSpacing = 100.0;

	/** How near another, in cm, one who joins them appears: farther than that, they came back at the start of the level. */
	constexpr double BesideDistance = 500.0;

	/** How far above and below a place its ground is looked for. */
	constexpr float GroundAbove = 100.0f;
	constexpr float GroundBelow = 300.0f;

	void ListCommand(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const UKzLevelSubsystem* Levels = UKzLevelSubsystem::Get(World);
		if (!Levels || !Levels->GetGraph())
		{
			Ar.Logf(TEXT("This isn't the Persistent Map of Project Settings -> Kz Levels, or there is no graph."));
			return;
		}
		for (const FKzLevelNode& Level : Levels->GetGraph()->Levels)
		{
			Ar.Logf(TEXT("%s%s"), *Level.Label, &Level == Levels->GetCurrentLevel() ? TEXT(", current") : TEXT(""));
		}
	}

	void GoCommand(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		UKzLevelSubsystem* Levels = UKzLevelSubsystem::Get(World);
		const FString Label = FString::Join(Args, TEXT(" "));
		const FKzLevelNode* Level = Levels && Levels->GetGraph() ? Levels->GetGraph()->Levels.FindByPredicate([&Label](const FKzLevelNode& Each) { return Each.Label == Label; }) : nullptr;
		if (!Level)
		{
			Ar.Logf(TEXT("kz.Level.Go <label>: kz.Level.List shows them."));
		}
		else if (!Levels->GoTo(*Level))
		{
			Ar.Logf(TEXT("Can't go to %s now: it has no gate or no map, or something is being crossed."), *Label);
		}
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice ListConsoleCommand(TEXT("kz.Level.List"), TEXT("Lists the levels of the Level Graph."), FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&ListCommand));
	FAutoConsoleCommandWithWorldArgsAndOutputDevice GoConsoleCommand(TEXT("kz.Level.Go"), TEXT("Goes to the first gate of a level, without any Facts. kz.Level.Go <label>"), FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&GoCommand));
}

UKzLevelSubsystem* UKzLevelSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<UKzLevelSubsystem>() : nullptr;
}

bool UKzLevelSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UKzLevelSettings* Settings = UKzLevelSettings::Get();
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld() && !Settings->Graph.IsNull() && !Settings->PersistentMap.IsNull()
		&& UKzSaveSubsystem::GetMapName(World) == Settings->PersistentMap.GetLongPackageName();
}

void UKzLevelSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Graph = UKzLevelGraph::Get();
	ActorsInitializedHandle = FWorldDelegates::OnWorldInitializedActors.AddUObject(this, &ThisClass::HandleActorsInitialized);
}

void UKzLevelSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldInitializedActors.Remove(ActorsInitializedHandle);

	Super::Deinitialize();
}

TStatId UKzLevelSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UKzLevelSubsystem, STATGROUP_Tickables);
}

void UKzLevelSubsystem::HandleActorsInitialized(const FActorsInitializedParams& Params)
{
	UWorld* World = GetWorld();
	if (Params.World != World || World->GetNetMode() == NM_Client)
	{
		return;
	}

	const FKzLevelNode* Start = Graph ? Graph->FindLevel(Graph->StartLevel) : nullptr;
	ULevelStreamingDynamic* Room = Start ? FindOrLoadRoom(Start->ID) : nullptr;
	if (!Room)
	{
		UE_LOG(LogKzLevels, Error, TEXT("The Level Graph has no Start Level with a map: there is nothing to play."));
		return;
	}

	Room->bShouldBlockOnLoad = true;
	Room->SetShouldBeVisible(true);
	World->FlushLevelStreaming();
	CurrentLevel = Start->ID;
	UE_LOG(LogKzLevels, Log, TEXT("Starting at %s."), *Start->Label);
	LoadNeighbours();
}

const FKzLevelNode* UKzLevelSubsystem::GetCurrentLevel() const
{
	return Graph ? Graph->FindLevel(CurrentLevel) : nullptr;
}

FText UKzLevelSubsystem::GetCurrentLevelName() const
{
	const FKzLevelNode* Level = GetCurrentLevel();
	return Level ? Level->GetPlaceName() : FText::GetEmpty();
}

TArray<APawn*> UKzLevelSubsystem::GetPlayerPawns() const
{
	TArray<APawn*> Pawns;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (APawn* Pawn = It->IsValid() ? (*It)->GetPawn() : nullptr)
		{
			Pawns.Add(Pawn);
		}
	}
	return Pawns;
}

TArray<APawn*> UKzLevelSubsystem::GetTravellers() const
{
	TArray<APawn*> Pawns = GetPlayerPawns();
	const UGameInstance* GameInstance = GetWorld()->GetGameInstance();
	if (const UKzLocalPlayersSubsystem* LocalPlayers = GameInstance ? GameInstance->GetSubsystem<UKzLocalPlayersSubsystem>() : nullptr)
	{
		Pawns.Append(LocalPlayers->GetWaitingPawns());
	}
	return Pawns;
}

ULevelStreamingDynamic* UKzLevelSubsystem::FindOrLoadRoom(const FGuid& LevelID)
{
	if (const TObjectPtr<ULevelStreamingDynamic>* Loaded = Rooms.Find(LevelID))
	{
		return *Loaded;
	}

	const FKzLevelNode* Level = Graph->FindLevel(LevelID);
	if (!Level || Level->Map.IsNull())
	{
		UE_LOG(LogKzLevels, Warning, TEXT("%s has no map."), Level ? *Level->Label : TEXT("A level"));
		return nullptr;
	}

	ULevelStreamingDynamic::FLoadLevelInstanceParams Params(GetWorld(), Level->Map.GetLongPackageName(), FTransform(Level->Position));
	Params.bInitiallyVisible = false;
	bool bSuccess = false;
	ULevelStreamingDynamic* Room = ULevelStreamingDynamic::LoadLevelInstance(Params, bSuccess);
	if (Room)
	{
		Room->OnLevelShown.AddUniqueDynamic(this, &ThisClass::HandleRoomShown);
		Rooms.Add(LevelID, Room);
	}
	return Room;
}

ULevelStreamingDynamic* UKzLevelSubsystem::UnloadRoom(const FGuid& LevelID)
{
	TObjectPtr<ULevelStreamingDynamic> Room;
	if (Rooms.RemoveAndCopyValue(LevelID, Room) && Room)
	{
		Room->SetShouldBeVisible(false);
		Room->SetShouldBeLoaded(false);
		Room->SetIsRequestingUnloadAndRemoval(true);
	}
	return Room;
}

void UKzLevelSubsystem::LoadNeighbours()
{
	TSet<FGuid> Wanted = { CurrentLevel };
	if (const FKzLevelNode* Level = GetCurrentLevel())
	{
		for (const FKzLevelGateEntry& Gate : Level->Gates)
		{
			const FKzLevelConnection* Exit = Graph->FindExit(Gate.ID);
			const FKzLevelNode* Next = Exit && Exit->Transition == EKzLevelTransition::Seamless ? Graph->FindLevelOfGate(Exit->To) : nullptr;
			if (Next)
			{
				Wanted.Add(Next->ID);
			}
		}
	}

	TArray<FGuid> Loaded;
	Rooms.GetKeys(Loaded);
	for (const FGuid& LevelID : Loaded)
	{
		if (!Wanted.Contains(LevelID))
		{
			UnloadRoom(LevelID);
		}
	}
	for (const FGuid& LevelID : Wanted)
	{
		FindOrLoadRoom(LevelID);
	}
}

AKzLevelGate* UKzLevelSubsystem::FindGate(const FGuid& LevelID, const FGuid& GateID) const
{
	const TObjectPtr<ULevelStreamingDynamic>* Room = Rooms.Find(LevelID);
	if (const ULevel* Level = Room ? (*Room)->GetLoadedLevel() : nullptr)
	{
		for (AActor* Actor : Level->Actors)
		{
			AKzLevelGate* Gate = Cast<AKzLevelGate>(Actor);
			if (Gate && Gate->GetGateID() == GateID)
			{
				return Gate;
			}
		}
	}
	return nullptr;
}

bool UKzLevelSubsystem::HasNextFailed() const
{
	const TObjectPtr<ULevelStreamingDynamic>* Room = Rooms.Find(NextLevel);
	if (Room && (*Room)->GetLevelStreamingState() != ELevelStreamingState::FailedToLoad)
	{
		return false;
	}

	const FKzLevelNode* Level = Graph->FindLevel(NextLevel);
	UE_LOG(LogKzLevels, Error, TEXT("The map of %s couldn't be loaded: staying here."), Level ? *Level->Label : TEXT("the next level"));
	return true;
}

bool UKzLevelSubsystem::CanCross(const AKzLevelGate& Gate) const
{
	const FKzLevelNode* Level = GetCurrentLevel();
	const bool bOfThisLevel = Level && Level->Gates.ContainsByPredicate([&Gate](const FKzLevelGateEntry& Each) { return Each.ID == Gate.GetGateID(); });
	return bOfThisLevel && (Stage == EStage::None || (Stage == EStage::Open && ExitGate.Get() != &Gate && !IsAnyoneAcross()));
}

bool UKzLevelSubsystem::Cross(AKzLevelGate& Gate)
{
	const FKzLevelConnection* Exit = CanCross(Gate) ? Graph->FindExit(Gate.GetGateID()) : nullptr;
	const FKzLevelNode* Next = Exit ? Graph->FindLevelOfGate(Exit->To) : nullptr;
	if (!Next || Next->Map.IsNull())
	{
		UE_LOG(LogKzLevels, Warning, TEXT("%s can't be crossed: %s."), *Gate.GetActorNameOrLabel(), Next ? TEXT("the level it leads to has no map") : TEXT("it leads nowhere, or another gate is being crossed"));
		return false;
	}

	if (Stage == EStage::Open)
	{
		CancelOpening();
	}

	UE_LOG(LogKzLevels, Log, TEXT("%s: on to %s."), *Gate.GetActorNameOrLabel(), *Next->Label);
	ExitGate = &Gate;
	Connection = Exit->ID;
	if (Exit->Transition == EKzLevelTransition::Fade || Next->ID == CurrentLevel)
	{
		return StartFade(Next->ID, Exit->To);
	}

	NextLevel = Next->ID;
	ArrivalGate = Exit->To;
	Stage = EStage::Opening;
	if (ULevelStreamingDynamic* Room = FindOrLoadRoom(NextLevel))
	{
		Room->SetShouldBeVisible(true);
	}
	return true;
}

bool UKzLevelSubsystem::GoTo(const FKzLevelNode& Level)
{
	if (Stage != EStage::None || Level.Gates.IsEmpty() || Level.Map.IsNull())
	{
		return false;
	}

	UE_LOG(LogKzLevels, Log, TEXT("Jumping to %s."), *Level.Label);
	ExitGate = nullptr;
	Connection.Invalidate();
	return StartFade(Level.ID, Level.Gates[0].ID);
}

void UKzLevelSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	Timer -= DeltaTime;
	switch (Stage)
	{
	case EStage::Opening:
		if (HasNextFailed())
		{
			Stage = EStage::None;
		}
		break;

	case EStage::Open:
		TrackTravellers();
		if (HaveCrossed())
		{
			StartClosing();
		}
		else if (!ExitGate.IsValid())
		{
			// Destroyed while it was open
			CancelOpening();
		}
		break;

	case EStage::Closing:
		TrackTravellers();
		if (IsAnyoneBehind())
		{
			// Back through it while it closed
			SetGatesOpen(true);
			Stage = EStage::Open;
			OnTravelFinished.Broadcast();
		}
		else if (Timer <= 0.0f)
		{
			for (APawn* Pawn : GetTravellers())
			{
				Carry(*Pawn);
			}
			UnloadRoom(CurrentLevel);
			if (AKzLevelGate* Gate = FindGate(NextLevel, ArrivalGate))
			{
				Gate->SetDoorHidden(false);
			}
			Arrive();
		}
		break;

	case EStage::FadingOut:
		if (Timer <= 0.0f)
		{
			Stage = EStage::Loading;
		}
		break;

	case EStage::Loading:
		if (HasNextFailed())
		{
			SetGatesOpen(false);
			Finish();
		}
		else if (Rooms[NextLevel]->IsLevelLoaded())
		{
			SetGatesOpen(false);
			if (!FindGate(NextLevel, ArrivalGate))
			{
				UE_LOG(LogKzLevels, Error, TEXT("The gate to arrive at isn't placed in %s: staying here."), *Graph->FindLevel(NextLevel)->Label);
				Finish();
				break;
			}

			// One at a time, so two levels that share the same place never meet
			for (APawn* Pawn : GetTravellers())
			{
				Carry(*Pawn);
			}
			SetFrozen(true);
			Leaving = NextLevel != CurrentLevel ? UnloadRoom(CurrentLevel) : nullptr;
			Stage = EStage::Unloading;
		}
		break;

	case EStage::Unloading:
		if (!Leaving.IsValid() || !Leaving->IsLevelVisible())
		{
			Rooms[NextLevel]->SetShouldBeVisible(true);
			Stage = EStage::Showing;
		}
		break;

	case EStage::Showing:
		if (Rooms[NextLevel]->IsLevelVisible())
		{
			if (const AKzLevelGate* Gate = FindGate(NextLevel, ArrivalGate))
			{
				const FVector Direction = Gate->GetWayIn();
				Place(GetTravellers(), Gate->GetActorLocation() + Direction * KzLevels::ArrivalDistance, Direction, 0);
			}
			Arrive();
		}
		break;

	default:
		break;
	}
}

void UKzLevelSubsystem::HandleRoomShown()
{
	const TObjectPtr<ULevelStreamingDynamic>* Room = Stage == EStage::Opening ? Rooms.Find(NextLevel) : nullptr;
	if (!Room || !(*Room)->IsLevelVisible())
	{
		return;
	}

	// The door of the gate left is the one seen until its level goes: both are the same one
	if (AKzLevelGate* Gate = FindGate(NextLevel, ArrivalGate))
	{
		Gate->SetDoorHidden(true);
	}
	Travellers.Reset();
	SetGatesOpen(true);
	Stage = EStage::Open;
}

void UKzLevelSubsystem::TrackTravellers()
{
	const AKzLevelGate* Gate = ExitGate.Get();
	if (!Gate)
	{
		return;
	}

	for (APawn* Pawn : GetTravellers())
	{
		const FVector Location = Pawn->GetActorLocation();
		FTraveller* Traveller = Travellers.Find(Pawn);
		if (!Traveller)
		{
			// One who joins meanwhile appears beside another, on the same side
			FTraveller New;
			New.Location = Location;
			double Nearest = FMath::Square(KzLevels::BesideDistance);
			for (const TPair<TWeakObjectPtr<APawn>, FTraveller>& Other : Travellers)
			{
				const double Distance = FVector::DistSquared(Other.Value.Location, Location);
				if (Other.Key.IsValid() && Distance < Nearest)
				{
					Nearest = Distance;
					New.bAcross = Other.Value.bAcross;
				}
			}
			Traveller = &Travellers.Add(Pawn, New);
		}

		Gate->UpdateAcross(Traveller->Location, Location, Traveller->bAcross);
		Traveller->Location = Location;
	}
}

bool UKzLevelSubsystem::IsAnyoneAcross() const
{
	return GetTravellers().ContainsByPredicate([this](APawn* Pawn)
	{
		const FTraveller* Traveller = Travellers.Find(Pawn);
		return Traveller && Traveller->bAcross;
	});
}

bool UKzLevelSubsystem::IsAnyoneBehind() const
{
	return GetPlayerPawns().ContainsByPredicate([this](APawn* Pawn)
	{
		const FTraveller* Traveller = Travellers.Find(Pawn);
		return Traveller && !Traveller->bAcross;
	});
}

bool UKzLevelSubsystem::HaveCrossed() const
{
	const AKzLevelGate* Gate = ExitGate.Get();
	int32 Total = 0;
	int32 Across = 0;
	for (APawn* Pawn : GetPlayerPawns())
	{
		++Total;
		const FTraveller* Traveller = Travellers.Find(Pawn);
		if (Traveller && Traveller->bAcross && (!Gate || FVector::DistSquared(Traveller->Location, Gate->GetActorLocation()) > FMath::Square(KzLevels::Clearance)))
		{
			++Across;
		}
	}
	return Across > 0 && (Across == Total || !Gate || Gate->Who == EKzLevelGateWho::Anyone);
}

void UKzLevelSubsystem::SetGatesOpen(bool bOpen)
{
	if (AKzLevelGate* Gate = ExitGate.Get())
	{
		Gate->SetOpen(bOpen);
	}
	if (AKzLevelGate* Gate = Stage < EStage::FadingOut ? FindGate(NextLevel, ArrivalGate) : nullptr)
	{
		Gate->SetOpen(bOpen);
	}
}

void UKzLevelSubsystem::StartClosing()
{
	const AKzLevelGate* Gate = ExitGate.Get();
	const FVector Direction = Gate ? -Gate->GetWayIn() : FVector::ForwardVector;
	Timer = Gate ? Gate->CloseTime : 0.0f;
	Stage = EStage::Closing;
	OnTravelStarted.Broadcast();

	const APawn* Leader = nullptr;
	TArray<APawn*> Left;
	for (APawn* Pawn : GetTravellers())
	{
		if (Travellers.FindOrAdd(Pawn).bAcross)
		{
			Leader = Leader ? Leader : Pawn;
		}
		else
		{
			Left.Add(Pawn);
		}
	}

	if (Leader)
	{
		Place(Left, Leader->GetNavAgentLocation(), Direction, 1);
		for (APawn* Pawn : Left)
		{
			Travellers[Pawn] = { Pawn->GetActorLocation(), true };
		}
	}
	SetGatesOpen(false);
}

void UKzLevelSubsystem::CancelOpening()
{
	SetGatesOpen(false);
	UnloadRoom(NextLevel);
	Stage = EStage::None;
	ExitGate = nullptr;
	Travellers.Reset();
	LoadNeighbours();
}

bool UKzLevelSubsystem::StartFade(const FGuid& LevelID, const FGuid& GateID)
{
	NextLevel = LevelID;
	ArrivalGate = GateID;
	Stage = EStage::FadingOut;
	Timer = UKzLevelSettings::Get()->FadeOutTime;
	FindOrLoadRoom(NextLevel);
	SetGatesOpen(true);
	SetFaded(true);
	OnTravelStarted.Broadcast();
	return true;
}

void UKzLevelSubsystem::SetFaded(bool bFaded)
{
	const UKzLevelSettings* Settings = UKzLevelSettings::Get();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Player = It->Get();
		if (!Player || !Player->IsLocalController())
		{
			continue;
		}

		if (bFaded)
		{
			UKzCinematicSubsystem::PushCinematicMode(Player, this, FKzCinematicSettings());
		}
		else
		{
			UKzCinematicSubsystem::RemoveCinematicMode(Player, this);
		}
		if (Player->PlayerCameraManager)
		{
			const float Time = FMath::Max(bFaded ? Settings->FadeOutTime : Settings->FadeInTime, 0.01f);
			Player->PlayerCameraManager->StartCameraFade(bFaded ? 0.0f : 1.0f, bFaded ? 1.0f : 0.0f, Time, Settings->FadeColor, true, bFaded);
		}
	}
}

void UKzLevelSubsystem::SetFrozen(bool bFrozen)
{
	for (const TWeakObjectPtr<UPawnMovementComponent>& Movement : Frozen)
	{
		if (Movement.IsValid())
		{
			Movement->Activate();
		}
	}
	Frozen.Reset();

	if (bFrozen)
	{
		// Still, so no one falls while there is no ground
		for (const APawn* Pawn : GetTravellers())
		{
			UPawnMovementComponent* Movement = Pawn->GetMovementComponent();
			if (Movement && Movement->IsActive())
			{
				Movement->StopMovementImmediately();
				Movement->Deactivate();
				Frozen.Add(Movement);
			}
		}
	}
}

void UKzLevelSubsystem::Arrive()
{
	CurrentLevel = NextLevel;
	const FKzLevelConnection* Crossed = Graph->FindConnection(Connection);
	if (UKzFactSubsystem* Facts = Crossed ? UKzFactSubsystem::Get(this) : nullptr)
	{
		FKzFactSet Set;
		Set.Mode = EKzFactSetMode::Raise;
		Set.Facts = Crossed->Facts;
		Facts->ApplyFactSet(Set, this);
	}

	UE_LOG(LogKzLevels, Log, TEXT("In %s."), *Graph->FindLevel(CurrentLevel)->Label);
	Finish();
}

void UKzLevelSubsystem::Finish()
{
	if (Stage >= EStage::FadingOut)
	{
		SetFrozen(false);
		SetFaded(false);
	}

	Stage = EStage::None;
	ExitGate = nullptr;
	Travellers.Reset();
	LoadNeighbours();
	OnTravelFinished.Broadcast();
}

void UKzLevelSubsystem::Carry(APawn& Pawn) const
{
	TArray<AActor*> Carried = { &Pawn };
	if (const UKzEquipmentComponent* Equipment = Pawn.FindComponentByClass<UKzEquipmentComponent>())
	{
		for (const FEquippedSlot& Slot : Equipment->GetSlots())
		{
			if (Slot.Instance.SpawnedActor)
			{
				Carried.AddUnique(Slot.Instance.SpawnedActor);
			}
		}
	}
	for (int32 Index = 0; Index < Carried.Num(); ++Index)
	{
		TArray<AActor*> Attached;
		Carried[Index]->GetAttachedActors(Attached);
		for (AActor* Actor : Attached)
		{
			Carried.AddUnique(Actor);
		}
	}

	ULevel* Persistent = GetWorld()->PersistentLevel;
	for (AActor* Actor : Carried)
	{
		if (Actor->GetLevel() == Persistent)
		{
			continue;
		}

		// Moved, it registers its ticks again, which turns on those that start on
		const bool bTicks = Actor->IsActorTickEnabled();
		TArray<UActorComponent*> Still;
		for (UActorComponent* Component : Actor->GetComponents())
		{
			if (Component && !Component->IsComponentTickEnabled())
			{
				Still.Add(Component);
			}
		}

		// Its components stay registered: registered again, a flame would start over and a character would lose its abilities
		Actor->Rename(nullptr, Persistent, REN_SkipComponentRegWork);
		Actor->SetActorTickEnabled(bTicks);
		for (UActorComponent* Component : Still)
		{
			Component->SetComponentTickEnabled(false);
		}
	}
}

void UKzLevelSubsystem::Place(TConstArrayView<APawn*> Pawns, const FVector& Point, const FVector& Direction, int32 Slot) const
{
	const UWorld* World = GetWorld();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Direction);
	for (APawn* Pawn : Pawns)
	{
		float Radius = 0.0f;
		float HalfHeight = 0.0f;
		Pawn->GetSimpleCollisionCylinder(Radius, HalfHeight);

		// The first at the point, then one to each side in turn, unless there is a wall between or no ground
		const FVector Up(0.0, 0.0, HalfHeight);
		const FVector Spot = Point + Side * KzLevels::PlaceSpacing * ((Slot + 1) / 2) * (Slot % 2 ? 1.0 : -1.0);
		++Slot;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(KzLevelPlace), false, Pawn);
		FVector Feet;
		if (World->LineTraceTestByChannel(Point + Up, Spot + Up, ECC_Visibility, Params) || !AKzStandIn::FindGround(World, Spot, Radius, KzLevels::GroundAbove, KzLevels::GroundBelow, ECC_Pawn, Pawn, Feet))
		{
			if (!AKzStandIn::FindGround(World, Point, Radius, KzLevels::GroundAbove, KzLevels::GroundBelow, ECC_Pawn, Pawn, Feet))
			{
				Feet = Point;
			}
		}

		if (UPawnMovementComponent* Movement = Pawn->GetMovementComponent())
		{
			Movement->StopMovementImmediately();
		}
		const FRotator Rotation(0.0, Direction.Rotation().Yaw, 0.0);
		if (!Pawn->TeleportTo(Feet + Up, Rotation))
		{
			Pawn->TeleportTo(Feet + Up, Rotation, false, true);
		}
		if (AController* Controller = Pawn->GetController())
		{
			Controller->SetControlRotation(Rotation);
		}
	}
}