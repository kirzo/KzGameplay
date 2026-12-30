// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "KzLocalPlayersSubsystem.generated.h"

class AGameModeBase;
class APawn;
class APlayerController;
class IInputProcessor;
class ULocalPlayer;

KZGAMEPLAY_API DECLARE_LOG_CATEGORY_EXTERN(LogKzLocalPlayers, Log, All);

/**
 * Local co-op with drop-in, for the projects that list their GameModes in Join Game Modes. A pad without a player pressing one of the
 * Join Keys creates its local player, whose pawn is the one a player who left behind, or a new one beside the first player. Never with
 * the world paused, which keeps the menus out. A player whose last device disconnects leaves: its pawn stays where it is, kept
 * simulating by its default controller, until a player joins again. The first player never leaves.
 */
UCLASS()
class KZGAMEPLAY_API UKzLocalPlayersSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Lets pads join, or not, at moments such as a cutscene. Allowed until told otherwise, across maps too. */
	UFUNCTION(BlueprintCallable, Category = "Local Players")
	void SetJoinAllowed(bool bAllowed) { bJoinAllowed = bAllowed; }

	/** The pawns players left behind, still waiting for one. */
	TArray<APawn*> GetWaitingPawns() const;

	/**
	 * Where the feet of the Slot-th of several players side by side around Point go: the first at it, then one to each side of Direction in
	 * turn, Spacing apart. One with a wall in between or without ground goes at Point too.
	 */
	static FVector FindPlaceInLine(const UWorld& World, const FVector& Point, const FVector& Direction, int32 Slot, double Spacing, float Radius, float HalfHeight, const AActor* Ignored);

	/** Creates a local player for the pad of DeviceId, if joining is allowed now, the pad has no player and there is room. */
	bool TryJoin(FInputDeviceId DeviceId);

private:
	/** Before the GameMode restarts the joining player, assigns it a pawn without possessing it: RestartPlayer finds it and possesses it once. */
	void HandlePostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer);

	/** Any device change: the joined players left without a connected device leave. */
	void HandleDeviceConnectionChange(EInputDeviceConnectionState NewState, FPlatformUserId UserId, FInputDeviceId DeviceId);

	/** A pawn a player left behind, freed from the controller that kept it: the one of UserId, or else any. */
	APawn* TakeWaitingPawn(FPlatformUserId UserId);

	/** Spawns the GameMode's pawn at a free spot beside the first player's pawn. Null if there is none, and the GameMode places it as usual. */
	APawn* SpawnBesideFirstPlayer(AGameModeBase* GameMode, APlayerController* Player) const;

	void Leave(ULocalPlayer* LocalPlayer);

	TSharedPtr<IInputProcessor> InputProcessor;
	FDelegateHandle PostLoginHandle;
	FDelegateHandle ConnectionHandle;

	/** The players TryJoin created: the only ones that leave. */
	TArray<TWeakObjectPtr<ULocalPlayer>> Joined;

	/** Pawns whose player left, by the platform user that played them. */
	TMap<FPlatformUserId, TWeakObjectPtr<APawn>> WaitingPawns;

	bool bJoinAllowed = true;

	/** While TryJoin creates a player, whose login it handles. */
	bool bJoining = false;
};