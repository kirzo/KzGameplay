// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "GameplayTagContainer.h"
#include "Serialization/KzSerializationLibrary.h"
#include "KzSaveGame.generated.h"

class UGameInstance;
class UTexture2D;

/** What is saved of an actor with a Kz Save Component. */
USTRUCT()
struct KZGAMEPLAY_API FKzActorSaveRecord
{
	GENERATED_BODY()

	UPROPERTY()
	FKzSerializedData ActorData;

	/** By component name. */
	UPROPERTY()
	TMap<FString, FKzSerializedData> ComponentData;

	UPROPERTY()
	bool bHasTransform = false;

	UPROPERTY()
	FTransform Transform;

	/** Destroyed while playing: it doesn't come back. */
	UPROPERTY()
	bool bDestroyed = false;

	UPROPERTY()
	FGameplayTag Group;

	/** Spawned identity: what to spawn again, and in which map: the one of its streamed level, if it is in one. */
	UPROPERTY()
	TSoftClassPtr<AActor> SpawnClass;

	UPROPERTY()
	FString Map;
};

/** A saved game, or the profile: the state of its participants and of the actors with a Kz Save Component. */
UCLASS()
class KZGAMEPLAY_API UKzSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY()
	int32 SaveVersion = 0;

	/** Seconds played until it was saved. */
	UPROPERTY()
	double PlayTime = 0.0;

	/** The map it was saved in, as a package name. */
	UPROPERTY()
	FString MapName;

	/** By participant key. */
	UPROPERTY()
	TMap<FName, FKzSerializedData> Participants;

	/** By save id. */
	UPROPERTY()
	TMap<FGuid, FKzActorSaveRecord> Actors;
};

/**
 * What a menu shows of a slot without loading it, in a file of its own. A game shows more with a child class, chosen in
 * Project Settings -> Kz Save -> Header Class, that fills its own fields in Fill Header.
 */
UCLASS(BlueprintType, Blueprintable)
class KZGAMEPLAY_API UKzSaveHeader : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadOnly, Category = "Save")
	FString SlotName;

	/** The map it was saved in, as a package name. */
	UPROPERTY(BlueprintReadOnly, Category = "Save")
	FString MapName;

	/** Where it was saved, such as a checkpoint's name. */
	UPROPERTY(BlueprintReadOnly, Category = "Save")
	FText Label;

	UPROPERTY(BlueprintReadOnly, Category = "Save")
	FDateTime SaveTime;

	UPROPERTY(BlueprintReadOnly, Category = "Save", meta = (Units = "Seconds"))
	double PlayTime = 0.0;

	/** The game's Project Version when it was saved. */
	UPROPERTY(BlueprintReadOnly, Category = "Save")
	FString GameVersion;

	UPROPERTY(BlueprintReadOnly, Category = "Save")
	int32 SaveVersion = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Save")
	bool bAutosave = false;

	/** Its Save Version is below the Min Compatible Version: it can't be loaded. */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Save")
	bool bIncompatible = false;

	/** JPG. */
	UPROPERTY()
	TArray<uint8> Thumbnail;

	/** As it is saved: fill the fields the game adds. */
	UFUNCTION(BlueprintNativeEvent, Category = "Save")
	void FillHeader(UGameInstance* GameInstance);

	/** The thumbnail as a texture for a widget, or null without one. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	UTexture2D* GetThumbnail();

private:
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> ThumbnailTexture;
};