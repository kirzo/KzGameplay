// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "AI/Navigation/NavigationTypes.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Engagement/KzEngagementConfig.h"
#include "KzEngagementComponent.generated.h"

class ANavigationData;
class UKzSplineAreaComponent;

/**
 * Where attackers place themselves around its owner: a forbidden area too close to it, then areas that fit so many attackers, each split in
 * sectors that hold so much weight. Passive: it only works when attackers ask, so every character can carry one and be surrounded, whoever drives it.
 * Attackers engage it with their weight and the area they prefer. A place one heads for counts as its own from the moment it sets off.
 * Places are only where an attacker can stand: on the navmesh its owner can walk to, and inside the area of the attacker's combat if it has
 * one. A sector with nowhere to stand is closed.
 */
UCLASS(ClassGroup = (KzAI), meta = (BlueprintSpawnableComponent))
class KZAI_API UKzEngagementComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UKzEngagementComponent();

	/** Its areas and sectors. Without one, nobody places themselves around it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Engagement")
	TObjectPtr<UKzEngagementConfig> Config;

	/** Another config in place of Config until set back to none, such as an encounter's while it lasts. */
	UFUNCTION(BlueprintCallable, Category = "Engagement")
	void SetOverrideConfig(UKzEngagementConfig* NewConfig);

	UKzEngagementConfig* GetOverrideConfig() const { return OverrideConfig; }

	/** The settings in use: the override's, else Config's, else none. */
	const FKzEngagementSettings& GetSettings() const;

	/** Starts counting an attacker, until Disengage; while it has State.Dead it counts nowhere. Engaging again updates its weight and preferred area. */
	void Engage(AActor* Attacker, float Weight, FGameplayTag PreferredArea);
	void Disengage(AActor* Attacker);

	/**
	 * Sets the attacker on its way to its place. It keeps the one it has while that is still right for it; else it picks one: in the area it
	 * prefers or, if full, the next one out with room; in the sector at its bearing or one beside it (two to each side while the target
	 * moves), the one with room that weighs least how far it is against how full it and the ones beside it are (Spread); farther around only
	 * when those are closed. With every sector closed, it goes to the nearest spot of its combat's area. The place is its own from then on: it counts there, and those there that
	 * have to make room for it start being out of place. Once there it is a spot on the ground: it doesn't follow the target, so one the target
	 * leaves in the wrong area or sector is picked again from where the attacker is then. False if it isn't engaged or there are no areas.
	 */
	bool FindPlace(AActor* Attacker);

	/**
	 * Where the attacker should head now for its place: straight to it, or a point ahead around the target when the straight way passes too
	 * close to it. Every so often it also takes a clearly better place, or swaps places with another on its way when both trips get shorter.
	 * The place goes with the owner as it moves, as far as the attacker can stand, and is kept inside its area. False without a place.
	 */
	bool UpdatePlace(AActor* Attacker, FVector& OutLocation);

	/**
	 * The attacker is no longer on its way. Close enough to its place, it keeps it and counts there, wherever exactly it stopped, so counts
	 * don't flicker at the edges of areas and sectors. Stopped short, such as by a hit, where it stands becomes its place, kept inside an
	 * area; outside its combat's area, it is a wrong one.
	 */
	void ReleasePlace(AActor* Attacker);

	/** Sets the attacker on its way to a place it chose itself, such as the end of a move around the target, kept inside an area: it counts there from now on. False if it isn't engaged. */
	bool ClaimPlace(AActor* Attacker, const FVector& Location);

	/** False until the attacker first finds or claims a place. */
	bool HasPlace(const AActor* Attacker) const;

	/** Whether the attacker's place is no longer right for it, wherever the attacker is: the area or the sector, as in Is Out Of Place. */
	bool IsInWrongPlace(const AActor* Attacker) const;

	/** In the forbidden area or an area's Gap. */
	bool IsInForbiddenArea(const AActor* Attacker) const;

	/** Whether a location is outside the area of the attacker's combat. False without one. */
	bool IsOutsideCombatArea(const AActor* Attacker, const FVector& Location) const;

	/** Whether the attacker can stand at a location: inside its combat's area, and on the navmesh the owner can walk to. OutSpot is the location on it. */
	bool CanStandAt(const AActor* Attacker, const FVector& Location, FVector* OutSpot = nullptr) const;

	/**
	 * Whether the attacker should move: it has no place, is away from it, such as pushed by a hit, in the forbidden area or outside its
	 * combat's area; or its place is no longer right for it, such as when the target moved: where it can't stand, in an area it doesn't prefer
	 * while a closer one it prefers has room, among those that have to make room in an area or sector holding too much (the settled ones that
	 * are not exempt, nearest to where there is room first), or beside a sector that is clearly better for it, by Spread.
	 */
	bool IsOutOfPlace(const AActor* Attacker) const;

	/** The area a location is in: INDEX_NONE inside the forbidden area or a Gap, the number of areas past the last one. */
	int32 GetAreaAt(const FVector& Location) const;

	/** The sector of an area a location is in. */
	int32 GetSectorAt(int32 Area, const FVector& Location) const;

	/** The yaw sectors start from: the view of whoever drives the owner, else its facing, turned by Sector Offset. */
	float GetReferenceYaw() const;

	/** Its areas and sectors as lines on the ground, for the editor's visualizer and the debug view. */
	void ForEachDebugLine(TFunctionRef<void(const FVector& Start, const FVector& End, const FLinearColor& Color)> Line) const;

	/** The weight of each sector and the capacity of each area as labels; with bLoad, how much each sector holds too. */
	void ForEachDebugLabel(bool bLoad, TFunctionRef<void(const FVector& Location, const FString& Text, const FLinearColor& Color)> Label) const;

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	struct FEngager
	{
		TWeakObjectPtr<AActor> Actor;
		float Weight = 0.0f;
		FGameplayTag PreferredArea;

		/** Its place, if it has one: it goes with the owner on the way to it, and stays on the ground once there. It counts there either way. */
		TOptional<FVector> Place;

		/** Where the owner was when its place last went with it. */
		FVector PlaceCenter = FVector::ZeroVector;

		/** On its way to its place. Settled ones are the ones asked to make room. */
		bool bTravelling = false;

		/** When it next looks for a better place on its way. */
		double NextReconsiderTime = 0.0;
	};

	struct FSectorChoice
	{
		int32 Area = INDEX_NONE;
		int32 Sector = INDEX_NONE;
		float Cost = 0.0f;
		bool bHasRoom = false;
	};

	FEngager* FindEngager(const AActor* Attacker);
	const FEngager* FindEngager(const AActor* Attacker) const;

	/** Whether it takes room around the target: still there and not dead. */
	bool Counts(const FEngager& Engager) const;

	/** Where an engager counts: its place, else where it is. */
	FVector GetCountedLocation(const FEngager& Engager) const;

	/** Whether a place is no longer right for the engager: it can't stand there, the wrong area, or a sector it has to leave or would clearly do better beside. */
	bool IsWrongPlace(const FEngager& Engager, const FVector& Place) const;

	/** How far a sector is from From's bearing against how much the area would hold around it with the engager, the nearer around the more, by Spread. */
	float GetSectorCost(const FEngager& Engager, int32 Area, int32 Sector, const FVector& From) const;

	/**
	 * Of the sector of an area at From's bearing and the ones beside it, two to each side while the owner moves, the cheapest open one with
	 * room for the engager, or the cheapest open one if none has room. While all are closed, those farther around, two by two. No sector if
	 * the whole area is.
	 */
	FSectorChoice ChooseSector(const FEngager& Engager, int32 Area, const FVector& From) const;

	/** A point in an open sector where the engager can stand: the bearing from From kept inside it, at a random distance in the area, away from the others. */
	FVector PickPoint(const FEngager& Engager, int32 Area, int32 Sector, const FVector& From) const;

	/** Where the engager can stand in a sector, the nearest to its middle of a few spots all over it. False if the sector is closed. */
	bool FindSpot(const FEngager& Engager, int32 Area, int32 Sector, FVector& OutSpot) const;

	/** Where it goes with every sector closed: inside its combat's area, the nearest to where it is. */
	FVector GetNearestSpot(const FEngager& Engager, const FVector& From) const;

	/** The area of the attacker's combat, such as its encounter's. */
	const UKzSplineAreaComponent* GetCombatArea(const AActor* Attacker) const;

	/** The polygons of the navmesh the owner can walk to around it, a little old at most. None while it isn't on the navmesh. */
	const TSet<NavNodeRef>& GetReachable(const ANavigationData& NavData) const;

	/** How far a place keeps from the edges of an area: half the separation, and more than a move to it stops short, so it ends up inside. */
	float GetRadiusMargin(const FEngager& Engager, int32 Area) const;

	/** A location moved into the nearest area, clear of its edges by Get Radius Margin. Past the last area it stays as it is. */
	FVector KeepInArea(const FEngager& Engager, const FVector& Location) const;

	/** A place moved as Keep In Area does; as it is when the engager couldn't stand there. */
	FVector KeepPlace(const FEngager& Engager, const FVector& Place) const;

	/** How far a point is from the nearest other engager: from its place and, for one that is settled, from where it stands too. */
	double GetClearance(const FEngager& Engager, const FVector& Point) const;

	/** Swaps places with another on its way when both trips get shorter, else takes a clearly better place. */
	void Reconsider(FEngager& Engager);

	/** Straight to the place, or a point ahead around the owner when the straight way passes too close to it and there is room to go around. */
	FVector GetPathPoint(const AActor& Attacker, const FVector& Place) const;

	float GetSectorLoad(int32 Area, int32 Sector, const FEngager* Ignore) const;
	int32 GetAreaCount(int32 Area, const FEngager* Ignore) const;
	bool HasRoom(int32 Area, const FEngager* Ignore) const;
	bool IsExempt(const FEngager& Engager) const;

	int32 GetPreferredArea(const FEngager& Engager) const;

	/** The area an engager should be in, of those with an open sector: its preferred one or the next one out with room, else the last. None if all are closed. */
	int32 ChooseArea(const FEngager& Engager) const;

	/** Whether the engager is one of those that have to leave an area with more attackers than it fits: the farthest out first. */
	bool IsAreaLeaver(const FEngager& Engager, int32 Area) const;

	/** Whether the engager is one of those that have to leave a sector holding too much weight: the nearest to a sector with room first. */
	bool IsSectorLeaver(const FEngager& Engager, int32 Area, int32 Sector) const;

	/** Degrees from where an area's first sector starts to a location, in [0, 360). */
	float GetBearing(int32 Area, const FVector& Location) const;

	/** A location around the owner, at a bearing in an area's sectors and a distance. */
	FVector GetLocationAt(int32 Area, float Bearing, float Radius) const;

	FVector GetCenter() const;

	/** The area of the attackers' combat and the closed sectors, for the debug view. */
	void DrawCombatArea() const;

	/** Keeps the debug view ticking only while it is on and someone is engaged. */
	void UpdateTick();

	TArray<FEngager> Engagers;

	UPROPERTY(Transient)
	TObjectPtr<UKzEngagementConfig> OverrideConfig;

	/** What Get Reachable found last. */
	mutable TSet<NavNodeRef> Reachable;
	mutable TWeakObjectPtr<const ANavigationData> ReachableNavData;
	mutable double ReachableTime = 0.0;

	bool bWarnedNoConfig = false;
};