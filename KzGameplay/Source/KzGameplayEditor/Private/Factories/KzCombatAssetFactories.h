// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Factories/Factory.h"
#include "KzCombatAssetFactories.generated.h"

UCLASS()
class UKzCombatConfigFactory : public UFactory
{
	GENERATED_BODY()

public:
	UKzCombatConfigFactory();

	virtual UObject* FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
};

UCLASS()
class UKzAttackSetFactory : public UFactory
{
	GENERATED_BODY()

public:
	UKzAttackSetFactory();

	virtual UObject* FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
};

UCLASS()
class UKzEngagementConfigFactory : public UFactory
{
	GENERATED_BODY()

public:
	UKzEngagementConfigFactory();

	virtual UObject* FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
};

UCLASS()
class UKzTimeStopFactory : public UFactory
{
	GENERATED_BODY()

public:
	UKzTimeStopFactory();

	virtual UObject* FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
};

UCLASS()
class UKzReactionDirectionsFactory : public UFactory
{
	GENERATED_BODY()

public:
	UKzReactionDirectionsFactory();

	virtual UObject* FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
};