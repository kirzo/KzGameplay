// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameplayTagContainer.h"
#include "KzCharacterMovementComponent.generated.h"

class UAbilitySystemComponent;
class UKzMovementProfile;

/**
 * Character movement with weight: on the ground it speeds up, stops, turns and pivots as a Movement Profile says. The owner's Database component
 * picks the profile by its tags, asked again whenever they change, so the same character can move one way armed and another wounded. Without a
 * profile it moves as the engine does.
 */
UCLASS()
class KZGAMEPLAY_API UKzCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	/** For when the owner's database has none for its tags. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Character Movement: Profile")
	TObjectPtr<UKzMovementProfile> DefaultProfile;

	/**
	 * Turns and leans the mesh this many times a second, in steps, to go with animation that changes its pose at a low frame rate. The capsule always
	 * turns smoothly. 0 turns the mesh smoothly too.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character Movement: Profile", meta = (ClampMin = "0", Units = "Hertz"))
	float MeshStepRate = 0.0f;

	/** For this long after walking off a ledge it can still jump, as from the ground. 0 turns it off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character Movement: Jumping / Falling", meta = (ClampMin = "0", Units = "Seconds"))
	float CoyoteTime = 0.0f;

	/** Input.Jump pressed in the air up to this long before landing jumps on landing. 0 turns it off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character Movement: Jumping / Falling", meta = (ClampMin = "0", ClampMax = "1", Units = "Seconds"))
	float JumpBufferTime = 0.0f;

	/** The profile it moves with now, if any. */
	UFUNCTION(BlueprintPure, Category = "Pawn|Components|CharacterMovement")
	const UKzMovementProfile* GetProfile() const { return Profile; }

	UFUNCTION(BlueprintPure, Category = "Pawn|Components|CharacterMovement")
	bool IsPivoting() const { return bPivoting; }

	/** Whether it walked off a ledge less than Coyote Time ago. */
	UFUNCTION(BlueprintPure, Category = "Pawn|Components|CharacterMovement")
	bool IsInCoyoteTime() const { return CoyoteLeft > 0.0f; }

	/** How fast it is turning, in degrees per second, positive to its right. */
	UFUNCTION(BlueprintPure, Category = "Pawn|Components|CharacterMovement")
	float GetTurnRate() const { return TurnRate; }

	/** How far its mesh leans sideways, in degrees, positive to its right. */
	UFUNCTION(BlueprintPure, Category = "Pawn|Components|CharacterMovement")
	float GetLean() const;

	/** An animation window starts moving the owner: SpeedIn is the share of the speed it came with that adds to the window's. */
	void OpenWindow(float SpeedIn);

	/** The window is over: SpeedOut is the share of the speed it came with that it has again if it moves right after. */
	void CloseWindow(float SpeedOut);

	virtual void TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;
	virtual void PhysicsRotation(float DeltaTime) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;
	virtual void HandleImpact(const FHitResult& Hit, float TimeSlice = 0.0f, const FVector& MoveDelta = FVector::ZeroVector) override;
	virtual void HandleWalkingOffLedge(const FVector& PreviousFloorImpactNormal, const FVector& PreviousFloorContactNormal, const FVector& PreviousLocation, float TimeDelta) override;
	virtual void UpdateCharacterStateAfterMovement(float DeltaSeconds) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<const UKzMovementProfile> Profile;

	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystem;
	FDelegateHandle TagsChangedHandle;
	bool bProfileDirty = true;

	/** Asks the database again if the owner's tags changed. */
	void UpdateProfile();

	/** Whether the body turns to where it moves, and is free to. */
	bool TurnsToMovement() const;

	/** Where to head for a direction pressed, by how much it follows its facing, and the share of the acceleration it gets meanwhile. */
	FVector GetHeading(const FVector& Input, float& OutDrive) const;

	void CalcGroundVelocity(float DeltaTime, float BrakingDeceleration);

	bool bPivoting = false;
	float PivotElapsed = 0.0f;
	/** The velocity it came into the pivot with. */
	FVector PivotVelocity = FVector::ZeroVector;

	/** Starts, goes on with or drops a pivot; true while it says the velocity. */
	bool UpdatePivot(float DeltaTime);
	void EndPivot();

	/** The last velocity its input gave it, and how long ago: an attack ignores the input before its window opens. */
	FVector DrivenVelocity = FVector::ZeroVector;
	float SinceDriven = UE_BIG_NUMBER;

	int32 OpenWindows = 0;
	/** The speed it came into the windows with. */
	float EntrySpeed = 0.0f;
	/** What it keeps of it while they last. */
	float HeldSpeed = 0.0f;
	/** What it gets back if it moves before CarryLeft runs out. */
	float CarriedSpeed = 0.0f;
	float CarryLeft = 0.0f;

	void TakeCarriedSpeed();

	float CoyoteLeft = 0.0f;

	/** The pawns it is going through as it pushes them aside, and those that already reacted to it. */
	TSet<TWeakObjectPtr<AActor>> PushIgnored;
	TSet<TWeakObjectPtr<AActor>> Pushed;
	FVector PushDirection = FVector::ZeroVector;
	FGameplayTag PushReaction;
	/** The velocity left after running into one, which the impact itself would stop. */
	TOptional<FVector> PushVelocity;

	bool StartPush(const FHitResult& Hit);
	void UpdatePushed();
	void SetPushIgnored(AActor* Pawn, bool bIgnored) const;

	float PreviousYaw = 0.0f;
	FVector PreviousVelocity = FVector::ZeroVector;
	float TurnRate = 0.0f;
	/** Where it leans to in the world, as long as the degrees it does. */
	FVector Lean = FVector::ZeroVector;

	/** The mesh's yaw and lean, which with Mesh Step Rate only catch up at each step. */
	float MeshYaw = 0.0f;
	FVector MeshLean = FVector::ZeroVector;
	float StepElapsed = 0.0f;
	bool bMeshTurned = false;

	void UpdateMesh(float DeltaTime);
};