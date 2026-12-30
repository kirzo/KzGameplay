// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "KzLevelSubsystem.generated.h"

class AKzLevelGate;
class APawn;
class UKzLevelGraph;
class ULevel;
class ULevelStreamingDynamic;
class UPawnMovementComponent;
struct FActorsInitializedParams;
struct FKzLevelConnection;
struct FKzLevelNode;

KZGAMEPLAY_API DECLARE_LOG_CATEGORY_EXTERN(LogKzLevels, Log, All);

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FKzLevelTravelSignature);

/**
 * Plays the game's Level Graph: the Persistent Map of Project Settings -> Kz Levels stays open, with one level loaded in it at its place
 * of the graph and those its seamless gates lead to loaded hidden, which don't play until they are shown. Crossing a gate takes everyone
 * to the next level, with what they carry, raises the Facts of the connection and unloads the level left, so it starts anew when they
 * come back: only what has a Kz Save Component is as it was. The game starts at the level of the current checkpoint, or at the Start Level
 * without one, by its Player Start or, if it has none, its first gate. There is none without a graph, or in any other map. kz.Level.List
 * and kz.Level.Go jump between levels.
 */
UCLASS()
class KZGAMEPLAY_API UKzLevelSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UKzLevelSubsystem* Get(const UObject* WorldContextObject);

	/** The option of the Persistent Map's url that starts the game at a level or a gate, by its ID: how the editor plays from any of them. */
	static constexpr const TCHAR* StartOption = TEXT("KzStart=");

	/** The Start Option World was opened with, to open it again the same way, or nothing. */
	static FString GetStartOption(const UWorld& World);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Whether Gate is one of the level being played and nothing else is being crossed. One left open with no one through it doesn't count. */
	bool CanCross(const AKzLevelGate& Gate) const;

	/** Takes everyone through Gate as its connection says, whatever it asks for: AKzLevelGate::Cross checks that first. */
	bool Cross(AKzLevelGate& Gate);

	/** A development jump: fades to the first gate of Level, without any Facts. */
	bool GoTo(const FKzLevelNode& Level);

	const UKzLevelGraph* GetGraph() const { return Graph; }

	/** The level being played, null before the first one. */
	const FKzLevelNode* GetCurrentLevel() const;

	UFUNCTION(BlueprintPure, Category = "Levels")
	FText GetCurrentLevelName() const;

	/** From the moment everyone is through a gate, or a fade starts, until the level left is gone. */
	UFUNCTION(BlueprintPure, Category = "Levels")
	bool IsTravelling() const { return Stage >= EStage::Closing; }

	/** Where what Actor leaves loose goes, to go away with it: the level Actor is in, or for one in the Persistent Map, as players are, the one being played. Without a Level Graph, the persistent level. */
	static ULevel* GetLevelFor(const AActor& Actor);

	/** Item, let go of by Holder, stays in the level Holder is in. */
	static void LeaveInLevel(AActor& Item, const AActor& Holder);

	/** The pawns with a player: not one a player left behind. */
	TArray<APawn*> GetPlayerPawns() const;

	/** The level is about to be left, with everyone through its gate or the screen starting to fade: for what is tied to it to let go. */
	UPROPERTY(BlueprintAssignable, Category = "Levels")
	FKzLevelTravelSignature OnTravelStarted;

	/** It is over: everyone is in the current level and the one left is going, or someone came back through the gate while it closed. */
	UPROPERTY(BlueprintAssignable, Category = "Levels")
	FKzLevelTravelSignature OnTravelFinished;

private:
	enum class EStage : uint8
	{
		None,

		// Seamless
		Opening,
		Open,
		Closing,

		// Fade
		FadingOut,
		Loading,
		Unloading,
		Showing
	};
	EStage Stage = EStage::None;

	/** Someone on their way through an open gate. */
	struct FTraveller
	{
		FVector Location = FVector::ZeroVector;
		bool bAcross = false;
	};

	UPROPERTY(Transient)
	TObjectPtr<const UKzLevelGraph> Graph;

	/** The levels loaded, shown or hidden. */
	UPROPERTY(Transient)
	TMap<FGuid, TObjectPtr<ULevelStreamingDynamic>> Rooms;

	FGuid CurrentLevel;

	/** Where the crossing going on leads: the level, the gate it arrives at and the connection, none in a jump. */
	FGuid NextLevel;
	FGuid ArrivalGate;
	FGuid Connection;

	TWeakObjectPtr<AKzLevelGate> ExitGate;
	TMap<TWeakObjectPtr<APawn>, FTraveller> Travellers;
	TArray<TWeakObjectPtr<UPawnMovementComponent>> Frozen;

	/** The last level left, until it is hidden: its actors save their state as it goes, before the same level shows again. */
	TWeakObjectPtr<ULevelStreamingDynamic> Leaving;

	float Timer = 0.0f;

	FDelegateHandle ActorsInitializedHandle;

	/** Loads the level to start at, at once and before the players spawn: the GameMode finds where they start. */
	void HandleActorsInitialized(const FActorsInitializedParams& Params);

	/** Has them start at a gate of the current level: Asked, or the first one if the level has no Player Start. */
	void AddGateStart(const FGuid& Asked);

	bool IsLeaving() const;

	UFUNCTION()
	void HandleRoomShown();

	/** The level's room, loading it hidden if it isn't. Null without a map. */
	ULevelStreamingDynamic* FindOrLoadRoom(const FGuid& LevelID);
	ULevelStreamingDynamic* UnloadRoom(const FGuid& LevelID);

	/** Leaves loaded the current level and those its seamless gates lead to, and nothing else. */
	void LoadNeighbours();

	/** The gate placed in a level that is loaded, or null. */
	AKzLevelGate* FindGate(const FGuid& LevelID, const FGuid& GateID) const;

	/** Whether the room of the next level can't be loaded, telling so. */
	bool HasNextFailed() const;

	/** Players' pawns and those players left behind, which go with them. */
	TArray<APawn*> GetTravellers() const;

	void TrackTravellers();
	bool IsAnyoneAcross() const;
	bool IsAnyoneBehind() const;

	/** Whether whoever has to go through the gate has, far enough for it to close behind them. */
	bool HaveCrossed() const;
	void SetGatesOpen(bool bOpen);
	void StartClosing();

	/** Closes the open gate no one went through, and has its level start anew. */
	void CancelOpening();

	bool StartFade(const FGuid& LevelID, const FGuid& GateID);
	void SetFaded(bool bFaded);
	void SetFrozen(bool bFrozen);

	/** The next level is the current one: raises the connection's Facts and lets go of the rest. */
	void Arrive();
	void Finish();

	/** Moves Pawn, what its equipment holds and all that is attached to them out of the level about to go. */
	void Carry(APawn& Pawn) const;

	/** Moves Actors, with all that is attached to them, to Level as they are. */
	static void MoveTo(TArray<AActor*> Actors, ULevel& Level);

	/** Stands Pawns side by side around Point, facing Direction, from the Slot-th place on. */
	void Place(TConstArrayView<APawn*> Pawns, const FVector& Point, const FVector& Direction, int32 Slot) const;
};