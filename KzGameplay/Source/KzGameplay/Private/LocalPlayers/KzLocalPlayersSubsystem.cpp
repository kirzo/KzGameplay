// Copyright 2026 kirzo

#include "LocalPlayers/KzLocalPlayersSubsystem.h"
#include "Actors/KzStandIn.h"
#include "Cinematics/KzCinematicSubsystem.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "LocalPlayers/KzLocalPlayersSettings.h"

DEFINE_LOG_CATEGORY(LogKzLocalPlayers);

namespace
{
	/** How far under its feet a joining pawn's spot may find the floor: about a step. */
	constexpr float MaxFloorGap = 50.0f;

	/** How far above and below a place in line its ground is looked for. */
	constexpr float GroundAbove = 100.0f;
	constexpr float GroundBelow = 300.0f;

	/** Sees every key before the viewport, which drops the ones of a pad without a player. */
	class FKzJoinInputProcessor : public IInputProcessor
	{
	public:
		explicit FKzJoinInputProcessor(UKzLocalPlayersSubsystem& InSubsystem) : Subsystem(&InSubsystem) {}

		virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

		virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
		{
			// Consumed when it creates a player: the new player would get it too, and its pawn jump
			UKzLocalPlayersSubsystem* Owner = Subsystem.Get();
			return Owner && !InKeyEvent.IsRepeat() && UKzLocalPlayersSettings::Get()->JoinKeys.Contains(InKeyEvent.GetKey()) && Owner->TryJoin(InKeyEvent.GetInputDeviceId());
		}

		virtual const TCHAR* GetDebugName() const override { return TEXT("KzJoin"); }

	private:
		TWeakObjectPtr<UKzLocalPlayersSubsystem> Subsystem;
	};
}

bool UKzLocalPlayersSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer() && !UKzLocalPlayersSettings::Get()->JoinGameModes.IsEmpty() && Super::ShouldCreateSubsystem(Outer);
}

void UKzLocalPlayersSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	PostLoginHandle = FGameModeEvents::GameModePostLoginEvent.AddUObject(this, &ThisClass::HandlePostLogin);
	ConnectionHandle = IPlatformInputDeviceMapper::Get().GetOnInputDeviceConnectionChange().AddUObject(this, &ThisClass::HandleDeviceConnectionChange);

	if (FSlateApplication::IsInitialized())
	{
		InputProcessor = MakeShared<FKzJoinInputProcessor>(*this);
		FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor);
	}
}

void UKzLocalPlayersSubsystem::Deinitialize()
{
	if (InputProcessor && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	}
	InputProcessor.Reset();

	FGameModeEvents::GameModePostLoginEvent.Remove(PostLoginHandle);
	IPlatformInputDeviceMapper::Get().GetOnInputDeviceConnectionChange().Remove(ConnectionHandle);

	Super::Deinitialize();
}

bool UKzLocalPlayersSubsystem::TryJoin(FInputDeviceId DeviceId)
{
	UGameInstance* GameInstance = GetGameInstance();
	UGameViewportClient* Viewport = GameInstance->GetGameViewportClient();
	const UWorld* World = GameInstance->GetWorld();
	const AGameModeBase* GameMode = World ? World->GetAuthGameMode() : nullptr;
	if (!bJoinAllowed || !Viewport || !GameMode || World->IsPaused()) return false;

	const bool bJoinGameMode = UKzLocalPlayersSettings::Get()->JoinGameModes.ContainsByPredicate([GameMode](const TSoftClassPtr<AGameModeBase>& Class) { return Class.Get() && GameMode->IsA(Class.Get()); });
	if (!bJoinGameMode) return false;

	// Every preprocessor gets every window's keys: another PIE window, or the editor, is not this game. A packaged game takes
	// them unfocused too, so a guest can join while the host is in another window.
	if (GIsEditor)
	{
		const TSharedPtr<SWindow> Window = Viewport->GetWindow();
		if (!Window || FSlateApplication::Get().GetActiveTopLevelWindow() != Window) return false;
	}

	if (GEngine->GetLocalPlayerFromInputDevice(Viewport, DeviceId)) return false;

	const IPlatformInputDeviceMapper& Mapper = IPlatformInputDeviceMapper::Get();
	const FPlatformUserId UserId = Mapper.GetUserForInputDevice(DeviceId);
	if (!UserId.IsValid() || UserId == Mapper.GetUserForUnpairedInputDevices()) return false;
	if (GameInstance->GetNumLocalPlayers() >= UKzLocalPlayersSettings::Get()->MaxLocalPlayers) return false;

	// The new player logs in, and gets its pawn, inside CreateLocalPlayer
	FString Error;
	bJoining = true;
	ULocalPlayer* LocalPlayer = GameInstance->CreateLocalPlayer(UserId, Error, true);
	bJoining = false;

	if (!LocalPlayer)
	{
		UE_LOG(LogKzLocalPlayers, Warning, TEXT("Could not create a local player for platform user %d: %s"), UserId.GetInternalId(), *Error);
		return false;
	}

	// A GameMode that didn't restart the player, such as one waiting to start its match, leaves the pawn assigned but not possessed
	APlayerController* Player = LocalPlayer->GetPlayerController(World);
	if (APawn* Pawn = Player ? Player->GetPawn() : nullptr; Pawn && Pawn->GetController() != Player)
	{
		Player->Possess(Pawn);
	}

	Joined.Add(LocalPlayer);
	UE_LOG(LogKzLocalPlayers, Log, TEXT("Platform user %d joined as local player %d"), UserId.GetInternalId(), GameInstance->GetLocalPlayers().IndexOfByKey(LocalPlayer));
	return true;
}

void UKzLocalPlayersSubsystem::HandlePostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer)
{
	if (!bJoining || !NewPlayer || NewPlayer->GetGameInstance() != GetGameInstance() || NewPlayer->GetPawn() || GameMode->MustSpectate(NewPlayer)) return;

	// Possessing it here would have it possessed twice: RestartPlayer possesses even a pawn already possessed
	APawn* Pawn = TakeWaitingPawn(NewPlayer->GetPlatformUserId());
	if (!Pawn)
	{
		Pawn = SpawnBesideFirstPlayer(GameMode, NewPlayer);
	}
	if (Pawn)
	{
		NewPlayer->SetPawn(Pawn);
	}
}

TArray<APawn*> UKzLocalPlayersSubsystem::GetWaitingPawns() const
{
	TArray<APawn*> Pawns;
	for (const TPair<FPlatformUserId, TWeakObjectPtr<APawn>>& Waiting : WaitingPawns)
	{
		// One another player has possessed since is no longer waiting
		if (Waiting.Value.IsValid() && !Waiting.Value->IsPlayerControlled())
		{
			Pawns.Add(Waiting.Value.Get());
		}
	}
	return Pawns;
}

FVector UKzLocalPlayersSubsystem::FindPlaceInLine(const UWorld& World, const FVector& Point, const FVector& Direction, int32 Slot, double Spacing, float Radius, float HalfHeight, const AActor* Ignored)
{
	const FVector Up(0.0, 0.0, HalfHeight);
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Direction);
	const FVector Spot = Point + Side * Spacing * ((Slot + 1) / 2) * (Slot % 2 ? 1.0 : -1.0);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(KzPlaceInLine), false, Ignored);
	FVector Feet;
	if (!World.LineTraceTestByChannel(Point + Up, Spot + Up, ECC_Visibility, Params) && AKzStandIn::FindGround(&World, Spot, Radius, GroundAbove, GroundBelow, ECC_Pawn, Ignored, Feet))
	{
		return Feet;
	}
	return AKzStandIn::FindGround(&World, Point, Radius, GroundAbove, GroundBelow, ECC_Pawn, Ignored, Feet) ? Feet : Point;
}

APawn* UKzLocalPlayersSubsystem::TakeWaitingPawn(FPlatformUserId UserId)
{
	// A pawn another player has possessed since is no longer waiting
	for (auto It = WaitingPawns.CreateIterator(); It; ++It)
	{
		if (!It->Value.IsValid() || It->Value->IsPlayerControlled())
		{
			It.RemoveCurrent();
		}
	}

	TWeakObjectPtr<APawn> Pawn;
	if (const TWeakObjectPtr<APawn>* Own = WaitingPawns.Find(UserId))
	{
		Pawn = *Own;
		WaitingPawns.Remove(UserId);
	}
	else if (auto It = WaitingPawns.CreateIterator())
	{
		Pawn = It->Value;
		It.RemoveCurrent();
	}

	if (!Pawn.IsValid()) return nullptr;

	// Its default controller kept it simulating while it waited; destroyed, it lets go of it
	if (AController* Keeper = Pawn->GetController())
	{
		Keeper->Destroy();
	}
	return Pawn.Get();
}

APawn* UKzLocalPlayersSubsystem::SpawnBesideFirstPlayer(AGameModeBase* GameMode, APlayerController* Player) const
{
	UWorld* World = Player->GetWorld();
	const APlayerController* First = GetGameInstance()->GetFirstLocalPlayerController(World);
	const APawn* Leader = First && First != Player ? First->GetPawn() : nullptr;
	UClass* PawnClass = Leader ? GameMode->GetDefaultPawnClassForController(Player) : nullptr;
	const APawn* Template = PawnClass ? PawnClass->GetDefaultObject<APawn>() : nullptr;
	const UPrimitiveComponent* Shape = Template ? Cast<UPrimitiveComponent>(Template->GetRootComponent()) : nullptr;
	if (!Shape) return nullptr;

	// Same height as the leader's pawn: the same kind of character stands at the same height
	const FRotator Rotation(0.0f, Leader->GetActorRotation().Yaw, 0.0f);
	const FVector Side = Rotation.RotateVector(FVector::RightVector) * UKzLocalPlayersSettings::Get()->JoinDistance;
	const FVector FloorReach(0.0f, 0.0f, Shape->GetCollisionShape().GetExtent().Z + MaxFloorGap);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(KzJoinSpot), false, Leader);
	for (const float Sign : { 1.0f, -1.0f })
	{
		// FindTeleportSpot only keeps it out of geometry: the spot has to be in sight of the leader and over a floor
		FVector Location = Leader->GetActorLocation() + Side * Sign;
		if (World->LineTraceTestByChannel(Leader->GetActorLocation(), Location, ECC_Pawn, Params)) continue;
		if (!World->LineTraceTestByChannel(Location, Location - FloorReach, ECC_Pawn, Params)) continue;
		if (World->FindTeleportSpot(Template, Location, Rotation))
		{
			return GameMode->SpawnDefaultPawnAtTransform(Player, FTransform(Rotation, Location));
		}
	}
	return nullptr;
}

void UKzLocalPlayersSubsystem::HandleDeviceConnectionChange(EInputDeviceConnectionState NewState, FPlatformUserId UserId, FInputDeviceId DeviceId)
{
	// UserId is no use here: a disconnected pad may already belong to the unpaired user
	const IPlatformInputDeviceMapper& Mapper = IPlatformInputDeviceMapper::Get();
	const TArray<ULocalPlayer*>& LocalPlayers = GetGameInstance()->GetLocalPlayers();
	TArray<ULocalPlayer*, TInlineAllocator<4>> Gone;
	for (const TWeakObjectPtr<ULocalPlayer>& LocalPlayer : Joined)
	{
		// Something else may have removed it, and it lingers until garbage collection
		if (!LocalPlayer.IsValid() || !LocalPlayers.Contains(LocalPlayer.Get())) continue;

		TArray<FInputDeviceId> Devices;
		if (Mapper.GetAllConnectedInputDevicesForUser(LocalPlayer->GetPlatformUserId(), Devices) == 0)
		{
			Gone.Add(LocalPlayer.Get());
		}
	}

	for (ULocalPlayer* LocalPlayer : Gone)
	{
		Leave(LocalPlayer);
	}
}

void UKzLocalPlayersSubsystem::Leave(ULocalPlayer* LocalPlayer)
{
	UGameInstance* GameInstance = GetGameInstance();
	APlayerController* Player = LocalPlayer->GetPlayerController(GameInstance->GetWorld());

	// In a cinematic or a fade the pawn would wait with its input off, and whoever takes it would have none
	UKzCinematicSubsystem::ReleasePlayer(Player);
	if (APawn* Pawn = Player ? Player->GetPawn() : nullptr)
	{
		Player->UnPossess();

		// A character without a controller doesn't simulate its movement, and one left hanging from something would stay in the air
		Pawn->SpawnDefaultController();
		WaitingPawns.Add(LocalPlayer->GetPlatformUserId(), Pawn);
	}

	UE_LOG(LogKzLocalPlayers, Log, TEXT("Platform user %d left, its last device disconnected"), LocalPlayer->GetPlatformUserId().GetInternalId());
	Joined.Remove(LocalPlayer);
	GameInstance->RemoveLocalPlayer(LocalPlayer);
}