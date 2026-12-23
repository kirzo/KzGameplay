// Copyright 2026 kirzo

#include "Engagement/KzEngagementComponent.h"
#include "Combat/KzCombat.h"
#include "Combat/KzCombatSubsystem.h"
#include "Combat/KzCombatTags.h"
#include "Components/KzSplineAreaComponent.h"
#include "AIController.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameplayTagAssetInterface.h"
#include "HAL/IConsoleManager.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "NavMesh/RecastNavMesh.h"

namespace
{
	TAutoConsoleVariable<bool> CVarDrawEngagement(TEXT("kz.Engagement.Draw"), false, TEXT("Draws the engagement areas of characters with attackers engaged: what each sector holds, red when crowded and crossed out when closed, the area of their combat, and where each attacker heads."));

	constexpr int32 CircleSegments = 64;

	/** How often an attacker on its way looks for a better place, or for another it should swap places with. */
	constexpr double ReconsiderInterval = 0.5;

	/** How much cheaper another sector has to be to change course for it. */
	constexpr float SwitchMargin = 0.15f;

	/** How much shorter two trips have to get to swap places. */
	constexpr double SwapMargin = 100.0;

	/** How far ahead along the arc an attacker going around the target aims. */
	constexpr double ArcStep = 250.0;

	/** How far from its place an attacker still counts as being at it: more than where a move stops short of its goal. */
	constexpr double PlaceTolerance = 150.0;

	/** From this speed on, the owner is moving and attackers can go farther around it. */
	constexpr double MovingSpeed = 50.0;

	/** How much freer another point has to be to give up a place someone stands on. */
	constexpr double ClearanceMargin = 30.0;

	/** How far short of a place, beyond its own radius, a move to it may stop: a Move To's Acceptable Radius and the tenth of the radius path following adds. */
	constexpr float ArrivalSlack = 20.0f;

	/** How far to the side and in height a spot looks for the navmesh. */
	const FVector SpotExtent(20.0, 20.0, 400.0);

	/** How old what the owner can walk to may be. */
	constexpr double ReachableInterval = 0.25;

	/** How much farther than its last area the owner can walk to a spot. */
	constexpr double ReachableDetour = 2.0;

	/** The farthest apart the bearings of the spots tried in a sector are. */
	constexpr float SpotAngle = 20.0f;

	double GetYawDegrees(const FVector& Offset)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(Offset.Y, Offset.X));
	}

	const FLinearColor ForbiddenColor(1.0f, 0.2f, 0.2f);
	const FLinearColor CrowdedColor(1.0f, 0.1f, 0.1f);
	const FLinearColor CombatAreaColor(0.2f, 0.8f, 1.0f);

	FLinearColor GetAreaColor(int32 Area)
	{
		static const FLinearColor Colors[] = { FLinearColor(0.3f, 0.85f, 0.4f), FLinearColor(1.0f, 0.65f, 0.25f), FLinearColor(0.35f, 0.6f, 1.0f), FLinearColor(0.8f, 0.45f, 1.0f) };
		return Colors[Area % UE_ARRAY_COUNT(Colors)];
	}
}

UKzEngagementComponent::UKzEngagementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UKzEngagementComponent::SetOverrideConfig(UKzEngagementConfig* NewConfig)
{
	OverrideConfig = NewConfig;
}

const FKzEngagementSettings& UKzEngagementComponent::GetSettings() const
{
	static const FKzEngagementSettings None;
	const UKzEngagementConfig* InUse = OverrideConfig ? OverrideConfig.Get() : Config.Get();
	return InUse ? InUse->Settings : None;
}

void UKzEngagementComponent::Engage(AActor* Attacker, float Weight, FGameplayTag PreferredArea)
{
	if (!Attacker)
	{
		return;
	}

	FEngager* Engager = FindEngager(Attacker);
	if (!Engager)
	{
		Engager = &Engagers.AddDefaulted_GetRef();
		Engager->Actor = Attacker;
	}
	Engager->Weight = Weight;
	Engager->PreferredArea = PreferredArea;
	UpdateTick();

	UE_CLOG(!Config && !OverrideConfig && !bWarnedNoConfig, LogTemp, Warning, TEXT("%s has no Engagement Config: nobody places themselves around it."), *GetNameSafe(GetOwner()));
	bWarnedNoConfig = true;
}

void UKzEngagementComponent::Disengage(AActor* Attacker)
{
	Engagers.RemoveAll([Attacker](const FEngager& Engager) { return !Engager.Actor.IsValid() || Engager.Actor.Get() == Attacker; });
	UpdateTick();
}

bool UKzEngagementComponent::FindPlace(AActor* Attacker)
{
	FEngager* Engager = FindEngager(Attacker);
	if (!Engager || GetSettings().Areas.IsEmpty())
	{
		return false;
	}

	// It keeps a place that is still right for it; else it picks another, such as when the target left it behind
	if (!Engager->Place.IsSet() || IsWrongPlace(*Engager, Engager->Place.GetValue()))
	{
		// From the place it leaves when it stands at it, so it picks from the same sector that made the place wrong
		FVector From = Attacker->GetActorLocation();
		if (Engager->Place.IsSet() && FVector::Dist2D(From, Engager->Place.GetValue()) <= PlaceTolerance)
		{
			From = Engager->Place.GetValue();
		}

		// Its own claim doesn't count against it
		Engager->Place.Reset();

		const FSectorChoice Choice = ChooseSector(*Engager, ChooseArea(*Engager), From);
		Engager->Place = Choice.Sector != INDEX_NONE ? PickPoint(*Engager, Choice.Area, Choice.Sector, From) : GetNearestSpot(*Engager, From);
	}
	Engager->bTravelling = true;
	Engager->PlaceCenter = GetCenter();

	const UWorld* World = GetWorld();
	Engager->NextReconsiderTime = (World ? World->GetTimeSeconds() : 0.0) + ReconsiderInterval;
	UpdateTick();
	return true;
}

bool UKzEngagementComponent::UpdatePlace(AActor* Attacker, FVector& OutLocation)
{
	FEngager* Engager = FindEngager(Attacker);
	if (!Engager || !Engager->Place.IsSet())
	{
		return false;
	}

	// It goes with the owner, but stays where it is while the attacker couldn't stand there
	const FVector Center = GetCenter();
	const FVector Moved = (Center - Engager->PlaceCenter) * FVector(1.0, 1.0, 0.0);
	FVector Followed;
	if (!Moved.IsNearlyZero() && CanStandAt(Attacker, Engager->Place.GetValue() + Moved, &Followed))
	{
		Engager->Place = Followed;
	}
	Engager->PlaceCenter = Center;

	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (Now >= Engager->NextReconsiderTime)
	{
		Engager->NextReconsiderTime = Now + ReconsiderInterval;
		Reconsider(*Engager);
	}

	// Left behind or picked again, it may be too close to an edge
	Engager->Place = KeepPlace(*Engager, Engager->Place.GetValue());
	OutLocation = GetPathPoint(*Attacker, Engager->Place.GetValue());
	return true;
}

void UKzEngagementComponent::ReleasePlace(AActor* Attacker)
{
	FEngager* Engager = FindEngager(Attacker);
	if (!Engager)
	{
		return;
	}

	// Arrived, the place stays its own: it counts there, not wherever it stopped. Stopped on the way, where it stands becomes its place
	Engager->bTravelling = false;
	if (!Engager->Place.IsSet() || FVector::Dist2D(Attacker->GetActorLocation(), Engager->Place.GetValue()) > PlaceTolerance)
	{
		Engager->Place = KeepPlace(*Engager, Attacker->GetActorLocation());
	}
}

bool UKzEngagementComponent::ClaimPlace(AActor* Attacker, const FVector& Location)
{
	FEngager* Engager = FindEngager(Attacker);
	if (!Engager)
	{
		return false;
	}

	Engager->Place = KeepPlace(*Engager, Location);
	Engager->bTravelling = true;
	Engager->PlaceCenter = GetCenter();
	UpdateTick();
	return true;
}

bool UKzEngagementComponent::HasPlace(const AActor* Attacker) const
{
	const FEngager* Engager = FindEngager(Attacker);
	return Engager && Engager->Place.IsSet();
}

bool UKzEngagementComponent::IsInWrongPlace(const AActor* Attacker) const
{
	const FEngager* Engager = FindEngager(Attacker);
	return Engager && Engager->Place.IsSet() && !GetSettings().Areas.IsEmpty() && IsWrongPlace(*Engager, Engager->Place.GetValue());
}

bool UKzEngagementComponent::IsInForbiddenArea(const AActor* Attacker) const
{
	return Attacker && GetAreaAt(Attacker->GetActorLocation()) == INDEX_NONE;
}

bool UKzEngagementComponent::IsOutsideCombatArea(const AActor* Attacker, const FVector& Location) const
{
	const UKzSplineAreaComponent* CombatArea = GetCombatArea(Attacker);
	return CombatArea && !CombatArea->IsPointInside(Location);
}

bool UKzEngagementComponent::CanStandAt(const AActor* Attacker, const FVector& Location, FVector* OutSpot) const
{
	if (!Attacker)
	{
		return false;
	}

	FNavLocation Spot(Location);
	const INavAgentInterface* Agent = Cast<INavAgentInterface>(Attacker);
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ANavigationData* NavData = Agent && Navigation ? Navigation->GetNavDataForProps(Agent->GetNavAgentPropertiesRef()) : nullptr;
	if (NavData)
	{
		if (!Navigation->ProjectPointToNavigation(Location, Spot, SpotExtent, NavData))
		{
			return false;
		}

		const TSet<NavNodeRef>& Polygons = GetReachable(*NavData);
		if (!Polygons.IsEmpty() && !Polygons.Contains(Spot.NodeRef))
		{
			return false;
		}
	}

	// Far enough in that a move to it that stops short ends inside too
	const UKzSplineAreaComponent* CombatArea = GetCombatArea(Attacker);
	if (CombatArea && !CombatArea->IsPointInside(Spot.Location, Attacker->GetSimpleCollisionRadius() + ArrivalSlack))
	{
		return false;
	}

	if (OutSpot)
	{
		*OutSpot = Spot.Location;
	}
	return true;
}

bool UKzEngagementComponent::IsOutOfPlace(const AActor* Attacker) const
{
	const FEngager* Engager = FindEngager(Attacker);
	if (!Engager || GetSettings().Areas.IsEmpty())
	{
		return false;
	}

	// Without a place, away from it, such as pushed by a hit, in the forbidden area or a Gap, or outside its combat's area
	if (!Engager->Place.IsSet() || IsInForbiddenArea(Attacker) || IsOutsideCombatArea(Attacker, Attacker->GetActorLocation()))
	{
		return true;
	}

	const FVector Place = Engager->Place.GetValue();
	return FVector::Dist2D(Attacker->GetActorLocation(), Place) > PlaceTolerance || IsWrongPlace(*Engager, Place);
}

bool UKzEngagementComponent::IsWrongPlace(const FEngager& Engager, const FVector& Place) const
{
	const int32 Area = GetAreaAt(Place);
	if (!GetSettings().Areas.IsValidIndex(Area) || !CanStandAt(Engager.Actor.Get(), Place))
	{
		return true;
	}

	// Closer in than it prefers, farther out than one it prefers with room, or one too many here
	const int32 Preferred = GetPreferredArea(Engager);
	const int32 BestArea = ChooseArea(Engager);
	if (Area < Preferred && BestArea > Area)
	{
		return true;
	}
	if (BestArea >= Preferred && BestArea < Area && HasRoom(BestArea, &Engager))
	{
		return true;
	}
	if (BestArea != INDEX_NONE && BestArea != Area && IsAreaLeaver(Engager, Area))
	{
		return true;
	}
	if (IsExempt(Engager))
	{
		return false;
	}

	// Another sector in reach is better: any better one when it has to make room, one with room otherwise
	const int32 Sector = GetSectorAt(Area, Place);
	const FSectorChoice Best = ChooseSector(Engager, Area, Place);
	if (Best.Sector == Sector || Best.Sector == INDEX_NONE)
	{
		return false;
	}

	const float Gain = GetSectorCost(Engager, Area, Sector, Place) - Best.Cost;
	if (IsSectorLeaver(Engager, Area, Sector))
	{
		return Best.bHasRoom || Gain > 0.0f;
	}

	// Half of what a step gains between two others of its weight left two sectors uneven: under that, it is as even as sectors allow
	const FKzEngagementArea& AreaSettings = GetSettings().Areas[Area];
	const float Margin = FMath::Clamp(GetSettings().Spread, 0.0f, 1.0f) * Engager.Weight / FMath::Max(AreaSettings.GetSectorWeight(Sector), UE_KINDA_SMALL_NUMBER) * 4.0f / FMath::Square(AreaSettings.GetSectorCount());
	return Best.bHasRoom && Gain > Margin;
}

int32 UKzEngagementComponent::GetAreaAt(const FVector& Location) const
{
	const double Distance = FVector::Dist2D(Location, GetCenter());
	if (GetSettings().bForbidden && Distance < GetSettings().ForbiddenRadius)
	{
		return INDEX_NONE;
	}

	for (int32 Area = 0; Area < GetSettings().Areas.Num(); ++Area)
	{
		if (Distance < GetSettings().GetInnerRadius(Area))
		{
			return INDEX_NONE;
		}
		if (Distance < GetSettings().GetOuterRadius(Area))
		{
			return Area;
		}
	}
	return GetSettings().Areas.Num();
}

int32 UKzEngagementComponent::GetSectorAt(int32 Area, const FVector& Location) const
{
	if (!GetSettings().Areas.IsValidIndex(Area))
	{
		return INDEX_NONE;
	}

	const int32 Count = GetSettings().Areas[Area].GetSectorCount();
	return FMath::Min(FMath::FloorToInt32(GetBearing(Area, Location) * Count / 360.0f), Count - 1);
}

float UKzEngagementComponent::GetReferenceYaw() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return GetSettings().SectorOffset;
	}

	double Yaw = Owner->GetActorRotation().Yaw;
	if (const APawn* Pawn = Cast<APawn>(Owner))
	{
		if (const AController* Controller = Pawn->GetController())
		{
			FVector ViewLocation;
			FRotator ViewRotation;
			Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
			Yaw = ViewRotation.Yaw;
		}
	}
	return static_cast<float>(Yaw) + GetSettings().SectorOffset;
}

void UKzEngagementComponent::ForEachDebugLine(TFunctionRef<void(const FVector& Start, const FVector& End, const FLinearColor& Color)> Line) const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	// On the ground, under the middle of the owner
	const FVector Ground = Owner->GetActorLocation() - FVector(0.0, 0.0, Owner->GetSimpleCollisionHalfHeight());
	const float ReferenceYaw = GetReferenceYaw();
	auto PointAt = [&Ground, ReferenceYaw](float Bearing, float Radius)
	{
		const float Yaw = FMath::DegreesToRadians(ReferenceYaw + Bearing);
		return Ground + FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.0f) * Radius;
	};
	auto Circle = [&PointAt, &Line](float Radius, const FLinearColor& Color)
	{
		for (int32 Segment = 0; Segment < CircleSegments; ++Segment)
		{
			Line(PointAt(360.0f * Segment / CircleSegments, Radius), PointAt(360.0f * (Segment + 1) / CircleSegments, Radius), Color);
		}
	};

	if (GetSettings().bForbidden)
	{
		Circle(GetSettings().ForbiddenRadius, ForbiddenColor);
	}

	for (int32 Area = 0; Area < GetSettings().Areas.Num(); ++Area)
	{
		const FLinearColor Color = GetAreaColor(Area);
		const FKzEngagementArea& AreaSettings = GetSettings().Areas[Area];
		const float Inner = GetSettings().GetInnerRadius(Area);
		const float Outer = GetSettings().GetOuterRadius(Area);
		Circle(Outer, Color);
		if (AreaSettings.Gap > 0.0f)
		{
			Circle(Inner, Color);
		}

		const int32 Count = AreaSettings.GetSectorCount();
		for (int32 Sector = 0; Count > 1 && Sector < Count; ++Sector)
		{
			const float Bearing = AreaSettings.SectorOffset + 360.0f * Sector / Count;
			Line(PointAt(Bearing, Inner), PointAt(Bearing, Outer), Color);
		}
	}

	// Straight ahead of the view
	Line(Ground, PointAt(-GetSettings().SectorOffset, GetSettings().GetOuterRadius(GetSettings().Areas.Num() - 1)), FLinearColor::White);
}

void UKzEngagementComponent::ForEachDebugLabel(bool bLoad, TFunctionRef<void(const FVector& Location, const FString& Text, const FLinearColor& Color)> Label) const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	const FVector Ground = Owner->GetActorLocation() - FVector(0.0, 0.0, Owner->GetSimpleCollisionHalfHeight());
	const float ReferenceYaw = GetReferenceYaw();
	auto PointAt = [&Ground, ReferenceYaw](float Bearing, float Radius)
	{
		const float Yaw = FMath::DegreesToRadians(ReferenceYaw + Bearing);
		return Ground + FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.0f) * Radius;
	};

	for (int32 Area = 0; Area < GetSettings().Areas.Num(); ++Area)
	{
		const FKzEngagementArea& AreaSettings = GetSettings().Areas[Area];
		const FLinearColor Color = GetAreaColor(Area);
		const float Inner = GetSettings().GetInnerRadius(Area);
		const float Outer = GetSettings().GetOuterRadius(Area);

		const int32 Count = AreaSettings.GetSectorCount();
		for (int32 Sector = 0; Sector < Count; ++Sector)
		{
			const float Weight = AreaSettings.GetSectorWeight(Sector);
			const float Load = bLoad ? GetSectorLoad(Area, Sector, nullptr) : 0.0f;
			const FString Text = bLoad ? FString::Printf(TEXT("%g/%g"), Load, Weight) : FString::Printf(TEXT("%g"), Weight);
			Label(PointAt(AreaSettings.SectorOffset + 360.0f * (Sector + 0.5f) / Count, (Inner + Outer) * 0.5f), Text, Load > Weight ? CrowdedColor : Color);
		}

		// Its name and how many fit, at its outer edge straight ahead of the view
		FString AreaText = AreaSettings.Tag.IsValid() ? AreaSettings.Tag.ToString() : FString::Printf(TEXT("Area %d"), Area);
		if (AreaSettings.Capacity > 0)
		{
			AreaText += bLoad ? FString::Printf(TEXT(" %d/%d"), GetAreaCount(Area, nullptr), AreaSettings.Capacity) : FString::Printf(TEXT(" (%d)"), AreaSettings.Capacity);
		}
		Label(PointAt(-GetSettings().SectorOffset, Outer), AreaText, Color);
	}
}

void UKzEngagementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	Engagers.RemoveAll([](const FEngager& Engager) { return !Engager.Actor.IsValid(); });
	UpdateTick();
	if (!IsComponentTickEnabled())
	{
		return;
	}

	const UWorld* World = GetWorld();
	ForEachDebugLine([World](const FVector& Start, const FVector& End, const FLinearColor& Color)
	{
		DrawDebugLine(World, Start, End, Color.ToFColor(true), false, -1.0f, 0, 2.0f);
	});
	ForEachDebugLabel(true, [World](const FVector& Location, const FString& Text, const FLinearColor& Color)
	{
		// 0 lasts one frame: -1 would keep each label forever
		DrawDebugString(World, Location, Text, nullptr, Color.ToFColor(true), 0.0f, true);
	});

	DrawCombatArea();

	for (const FEngager& Engager : Engagers)
	{
		if (!Counts(Engager))
		{
			continue;
		}

		const FVector From = Engager.Actor->GetActorLocation();
		if (Engager.Place.IsSet())
		{
			// Its place; on its way to it, where it heads now too
			const FVector Place = Engager.Place.GetValue();
			DrawDebugSphere(World, Place, 20.0f, 8, Engager.bTravelling ? FColor::White : FColor::Silver);
			if (Engager.bTravelling)
			{
				DrawDebugLine(World, From, GetPathPoint(*Engager.Actor, Place), FColor::White, false, -1.0f, 0, 1.0f);
			}
		}

		// The sector it counts in
		const FVector Counted = GetCountedLocation(Engager);
		const int32 Area = GetAreaAt(Counted);
		if (GetSettings().Areas.IsValidIndex(Area))
		{
			const FKzEngagementArea& AreaSettings = GetSettings().Areas[Area];
			const float Bearing = (GetSectorAt(Area, Counted) + 0.5f) * 360.0f / AreaSettings.GetSectorCount();
			const FVector Middle = GetLocationAt(Area, Bearing, GetSettings().GetInnerRadius(Area) + AreaSettings.Width * 0.5f);
			DrawDebugLine(World, From, Middle, GetAreaColor(Area).ToFColor(true), false, -1.0f, 0, 2.0f);
		}

		// Where its controller is taking it: the end of the path it follows, if any
		const APawn* Pawn = Cast<APawn>(Engager.Actor.Get());
		const AAIController* Controller = Pawn ? Cast<AAIController>(Pawn->GetController()) : nullptr;
		const UPathFollowingComponent* Following = Controller ? Controller->GetPathFollowingComponent() : nullptr;
		const FNavPathSharedPtr Path = Following && Following->GetStatus() != EPathFollowingStatus::Idle ? Following->GetPath() : FNavPathSharedPtr();
		if (Path.IsValid() && Path->IsValid())
		{
			DrawDebugLine(World, From, Path->GetEndLocation(), FColor::Orange, false, -1.0f, 0, 3.0f);
		}
	}
}

void UKzEngagementComponent::DrawCombatArea() const
{
	const FEngager* Engager = Engagers.FindByPredicate([this](const FEngager& Each) { return Counts(Each); });
	const AActor* Owner = GetOwner();
	if (!Engager || !Owner)
	{
		return;
	}

	const UWorld* World = GetWorld();
	if (const UKzSplineAreaComponent* CombatArea = GetCombatArea(Engager->Actor.Get()))
	{
		const TArray<FVector>& Polygon = CombatArea->GetPolygon();
		for (int32 Index = 0, Previous = Polygon.Num() - 1; Index < Polygon.Num(); Previous = Index++)
		{
			DrawDebugLine(World, Polygon[Previous], Polygon[Index], CombatAreaColor.ToFColor(true), false, -1.0f, 0, 4.0f);
		}
	}

	// A cross over each closed sector
	const FVector ToGround(0.0, 0.0, -Owner->GetSimpleCollisionHalfHeight());
	for (int32 Area = 0; Area < GetSettings().Areas.Num(); ++Area)
	{
		const float Inner = GetSettings().GetInnerRadius(Area);
		const float Outer = GetSettings().GetOuterRadius(Area);
		const int32 Count = GetSettings().Areas[Area].GetSectorCount();
		for (int32 Sector = 0; Sector < Count; ++Sector)
		{
			FVector Spot;
			if (!FindSpot(*Engager, Area, Sector, Spot))
			{
				const float Start = 360.0f * Sector / Count;
				const float End = 360.0f * (Sector + 1) / Count;
				DrawDebugLine(World, GetLocationAt(Area, Start, Inner) + ToGround, GetLocationAt(Area, End, Outer) + ToGround, ForbiddenColor.ToFColor(true), false, -1.0f, 0, 2.0f);
				DrawDebugLine(World, GetLocationAt(Area, End, Inner) + ToGround, GetLocationAt(Area, Start, Outer) + ToGround, ForbiddenColor.ToFColor(true), false, -1.0f, 0, 2.0f);
			}
		}
	}
}

UKzEngagementComponent::FEngager* UKzEngagementComponent::FindEngager(const AActor* Attacker)
{
	return Attacker ? Engagers.FindByPredicate([Attacker](const FEngager& Engager) { return Engager.Actor.Get() == Attacker; }) : nullptr;
}

const UKzEngagementComponent::FEngager* UKzEngagementComponent::FindEngager(const AActor* Attacker) const
{
	return Attacker ? Engagers.FindByPredicate([Attacker](const FEngager& Engager) { return Engager.Actor.Get() == Attacker; }) : nullptr;
}

bool UKzEngagementComponent::Counts(const FEngager& Engager) const
{
	// The dead stay engaged, such as with Engage Target as a global task, which never exits
	const IGameplayTagAssetInterface* Tags = Cast<IGameplayTagAssetInterface>(Engager.Actor.Get());
	return Engager.Actor.IsValid() && !(Tags && Tags->HasMatchingGameplayTag(KzTags::Combat::State_Dead));
}

FVector UKzEngagementComponent::GetCountedLocation(const FEngager& Engager) const
{
	if (Engager.Place.IsSet())
	{
		return Engager.Place.GetValue();
	}
	const AActor* Actor = Engager.Actor.Get();
	return Actor ? Actor->GetActorLocation() : FVector::ZeroVector;
}

float UKzEngagementComponent::GetSectorCost(const FEngager& Engager, int32 Area, int32 Sector, const FVector& From) const
{
	const FKzEngagementArea& AreaSettings = GetSettings().Areas[Area];
	const int32 Count = AreaSettings.GetSectorCount();
	const float SectorAngle = 360.0f / Count;
	const float Travel = FMath::Abs(FMath::FindDeltaAngleDegrees(GetBearing(Area, From), (Sector + 0.5f) * SectorAngle)) / 180.0f;

	// What the whole area holds counts, less the farther around from the sector and nothing across the ring, so attackers even out all the way around
	float Load = Engager.Weight;
	for (const FEngager& Other : Engagers)
	{
		if (&Other == &Engager || !Counts(Other))
		{
			continue;
		}

		const FVector Location = GetCountedLocation(Other);
		if (GetAreaAt(Location) == Area)
		{
			const int32 Steps = FMath::Abs(GetSectorAt(Area, Location) - Sector);
			Load += Other.Weight * FMath::Square(1.0f - FMath::Min(Steps, Count - Steps) * 2.0f / Count);
		}
	}

	const float Spread = FMath::Clamp(GetSettings().Spread, 0.0f, 1.0f);
	return Travel * (1.0f - Spread) + Load / FMath::Max(AreaSettings.GetSectorWeight(Sector), UE_KINDA_SMALL_NUMBER) * Spread;
}

UKzEngagementComponent::FSectorChoice UKzEngagementComponent::ChooseSector(const FEngager& Engager, int32 Area, const FVector& From) const
{
	FSectorChoice Best;
	Best.Area = Area;
	if (!GetSettings().Areas.IsValidIndex(Area))
	{
		return Best;
	}

	const FKzEngagementArea& AreaSettings = GetSettings().Areas[Area];
	const int32 Count = AreaSettings.GetSectorCount();
	const int32 Nearest = FMath::Min(FMath::FloorToInt32(GetBearing(Area, From) * Count / 360.0f), Count - 1);

	// Only the sector at its bearing and the ones beside it: nobody crosses the ring for a place, those in the way make room instead.
	// Two to each side while the owner moves, as those chasing it would all stay behind. Farther around only while it can't stand in any of them
	const int32 Reach = GetOwner() && GetOwner()->GetVelocity().SizeSquared2D() > FMath::Square(MovingSpeed) ? 2 : 1;
	for (int32 Step = 0; Step <= Count / 2 && (Step <= Reach || Best.Sector == INDEX_NONE); ++Step)
	{
		for (const int32 Side : { -1, 1 })
		{
			// The same sector either way
			if (Side == 1 && (Step == 0 || Step * 2 == Count))
			{
				continue;
			}

			const int32 Sector = (Nearest + Step * Side + Count) % Count;
			FVector Spot;
			if (!FindSpot(Engager, Area, Sector, Spot))
			{
				continue;
			}

			const bool bRoom = GetSectorLoad(Area, Sector, &Engager) + Engager.Weight <= AreaSettings.GetSectorWeight(Sector);
			const float Cost = GetSectorCost(Engager, Area, Sector, From);
			if (Best.Sector == INDEX_NONE || (bRoom && !Best.bHasRoom) || (bRoom == Best.bHasRoom && Cost < Best.Cost))
			{
				Best.Sector = Sector;
				Best.Cost = Cost;
				Best.bHasRoom = bRoom;
			}
		}
	}
	return Best;
}

FVector UKzEngagementComponent::PickPoint(const FEngager& Engager, int32 Area, int32 Sector, const FVector& From) const
{
	const FKzEngagementArea& AreaSettings = GetSettings().Areas[Area];
	const float SectorAngle = 360.0f / AreaSettings.GetSectorCount();
	const float Inner = GetSettings().GetInnerRadius(Area);
	const float RadiusMargin = GetRadiusMargin(Engager, Area);
	const float Middle = (Sector + 0.5f) * SectorAngle;
	const float HalfSpan = SectorAngle * 0.4f;

	// From its shortest way in to around the middle of the sector, by Spread: at the edges, those in sectors apart still end up together
	const float Nearest = FMath::Clamp(FMath::FindDeltaAngleDegrees(Middle, GetBearing(Area, From)), -HalfSpan, HalfSpan);
	const float Centring = AreaSettings.GetSectorCount() > 1 ? FMath::Clamp(GetSettings().Spread, 0.0f, 1.0f) : 0.0f;
	const float Delta = FMath::Lerp(Nearest, FMath::FRandRange(-HalfSpan, HalfSpan) / 3.0f, Centring);

	// At a random distance in the area; around it in the sector while it can't stand there or is too close to the others
	FVector Best = GetLocationAt(Area, Middle, Inner + AreaSettings.Width * 0.5f);
	double BestClearance = -1.0;
	for (int32 Try = 0; Try <= 8 && BestClearance < GetSettings().MinSeparation; ++Try)
	{
		// Alternating sides, farther each time
		const float Offset = (Try + 1) / 2 * HalfSpan * 0.5f * (Try % 2 ? 1.0f : -1.0f);
		FVector Point = GetLocationAt(Area, Middle + FMath::Clamp(Delta + Offset, -HalfSpan, HalfSpan), FMath::FRandRange(Inner + RadiusMargin, Inner + AreaSettings.Width - RadiusMargin));
		if (CanStandAt(Engager.Actor.Get(), Point, &Point))
		{
			const double Clearance = GetClearance(Engager, Point);
			if (Clearance > BestClearance)
			{
				Best = Point;
				BestClearance = Clearance;
			}
		}
	}

	// Most of the sector is closed: the spot that keeps it open
	if (BestClearance < 0.0)
	{
		FindSpot(Engager, Area, Sector, Best);
	}
	return Best;
}

bool UKzEngagementComponent::FindSpot(const FEngager& Engager, int32 Area, int32 Sector, FVector& OutSpot) const
{
	const float SectorAngle = 360.0f / GetSettings().Areas[Area].GetSectorCount();
	const float Margin = GetRadiusMargin(Engager, Area);
	const float Inner = GetSettings().GetInnerRadius(Area) + Margin;
	const float Outer = GetSettings().GetOuterRadius(Area) - Margin;

	// Its middle, then farther to each side, kept as clear of its edges as the points picked in it
	const float HalfSpan = SectorAngle * 0.4f;
	const int32 Sides = FMath::CeilToInt32(HalfSpan / SpotAngle);
	for (int32 Index = 0; Index <= Sides * 2; ++Index)
	{
		const float Offset = (Index + 1) / 2 * HalfSpan / Sides * (Index % 2 ? 1.0f : -1.0f);
		for (const float Depth : { 0.5f, 0.0f, 1.0f })
		{
			if (CanStandAt(Engager.Actor.Get(), GetLocationAt(Area, (Sector + 0.5f) * SectorAngle + Offset, FMath::Lerp(Inner, Outer, Depth)), &OutSpot))
			{
				return true;
			}
		}
	}
	return false;
}

FVector UKzEngagementComponent::GetNearestSpot(const FEngager& Engager, const FVector& From) const
{
	const AActor* Attacker = Engager.Actor.Get();
	const UKzSplineAreaComponent* CombatArea = GetCombatArea(Attacker);
	FVector Spot = CombatArea ? CombatArea->GetClosestPointOnArea(From, true, Attacker->GetSimpleCollisionRadius() + ArrivalSlack * 2.0f) : From;
	CanStandAt(Attacker, Spot, &Spot);
	return Spot;
}

const UKzSplineAreaComponent* UKzEngagementComponent::GetCombatArea(const AActor* Attacker) const
{
	APawn* Pawn = const_cast<APawn*>(Cast<APawn>(Attacker));
	UKzCombatSubsystem* Subsystem = Pawn ? UKzCombatSubsystem::Get(this) : nullptr;
	const UKzCombat* Combat = Subsystem ? Subsystem->GetCombatFor(Pawn) : nullptr;
	return Combat ? Combat->GetCombatArea() : nullptr;
}

const TSet<NavNodeRef>& UKzEngagementComponent::GetReachable(const ANavigationData& NavData) const
{
	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (ReachableNavData.Get() != &NavData || Now - ReachableTime > ReachableInterval)
	{
		ReachableNavData = &NavData;
		ReachableTime = Now;
		Reachable.Reset();

		const ARecastNavMesh* NavMesh = Cast<ARecastNavMesh>(&NavData);
		const double Radius = GetSettings().Areas.IsEmpty() ? 0.0 : GetSettings().GetOuterRadius(GetSettings().Areas.Num() - 1);
		TArray<NavNodeRef> Polygons;
		if (NavMesh && Radius > 0.0 && NavMesh->GetPolysWithinPathingDistance(GetCenter(), Radius * ReachableDetour, Polygons))
		{
			Reachable.Append(Polygons);
		}
	}
	return Reachable;
}

float UKzEngagementComponent::GetRadiusMargin(const FEngager& Engager, int32 Area) const
{
	const float Width = GetSettings().Areas[Area].Width;
	const AActor* Actor = Engager.Actor.Get();
	const float AgentRadius = Actor ? Actor->GetSimpleCollisionRadius() : 0.0f;
	return FMath::Min(Width * 0.5f, FMath::Max3(Width * 0.1f, GetSettings().MinSeparation * 0.5f, AgentRadius + ArrivalSlack));
}

FVector UKzEngagementComponent::KeepInArea(const FEngager& Engager, const FVector& Location) const
{
	const FKzEngagementSettings& Settings = GetSettings();
	const double Distance = FVector::Dist2D(Location, GetCenter());
	if (Settings.Areas.IsEmpty() || Distance >= Settings.GetOuterRadius(Settings.Areas.Num() - 1))
	{
		return Location;
	}

	// Into the nearest area, clear of its edges
	double Kept = Distance;
	double Shift = TNumericLimits<double>::Max();
	for (int32 Area = 0; Area < Settings.Areas.Num(); ++Area)
	{
		const float Margin = GetRadiusMargin(Engager, Area);
		const double Clamped = FMath::Clamp<double>(Distance, Settings.GetInnerRadius(Area) + Margin, Settings.GetOuterRadius(Area) - Margin);
		if (FMath::Abs(Clamped - Distance) < Shift)
		{
			Kept = Clamped;
			Shift = FMath::Abs(Clamped - Distance);
		}
	}
	return Location + (Location - GetCenter()).GetSafeNormal2D() * (Kept - Distance);
}

FVector UKzEngagementComponent::KeepPlace(const FEngager& Engager, const FVector& Place) const
{
	FVector Kept;
	return CanStandAt(Engager.Actor.Get(), KeepInArea(Engager, Place), &Kept) ? Kept : Place;
}

double UKzEngagementComponent::GetClearance(const FEngager& Engager, const FVector& Point) const
{
	double Clearance = TNumericLimits<double>::Max();
	for (const FEngager& Other : Engagers)
	{
		if (&Other == &Engager || !Counts(Other))
		{
			continue;
		}

		Clearance = FMath::Min(Clearance, FVector::Dist2D(Point, GetCountedLocation(Other)));

		// A settled one stands where it stopped, which can be short of its place
		if (!Other.bTravelling)
		{
			Clearance = FMath::Min(Clearance, FVector::Dist2D(Point, Other.Actor->GetActorLocation()));
		}
	}
	return Clearance;
}

void UKzEngagementComponent::Reconsider(FEngager& Engager)
{
	const FVector From = Engager.Actor->GetActorLocation();

	// Another of the same weight on its way, nearer to this one's place while this one is nearer to its: they swap
	for (FEngager& Other : Engagers)
	{
		if (&Other == &Engager || !Counts(Other) || !Other.bTravelling || !Other.Place.IsSet() || Other.Weight != Engager.Weight)
		{
			continue;
		}

		const FVector OtherFrom = Other.Actor->GetActorLocation();
		const FVector Mine = Engager.Place.GetValue();
		const FVector Theirs = Other.Place.GetValue();
		const double Current = FVector::Dist2D(From, Mine) + FVector::Dist2D(OtherFrom, Theirs);
		const double Swapped = FVector::Dist2D(From, Theirs) + FVector::Dist2D(OtherFrom, Mine);
		if (Swapped < Current - SwapMargin)
		{
			Swap(Engager.Place, Other.Place);
			Swap(Engager.PlaceCenter, Other.PlaceCenter);
			return;
		}
	}

	// A place the target left behind or where it can no longer stand, a sector clearly cheaper than the one it heads for, or room in an area it prefers more
	const FVector Place = Engager.Place.GetValue();
	const int32 PlaceArea = GetAreaAt(Place);
	const int32 PlaceSector = GetSectorAt(PlaceArea, Place);
	const bool bValidPlace = GetSettings().Areas.IsValidIndex(PlaceArea) && CanStandAt(Engager.Actor.Get(), Place);
	Engager.Place.Reset();

	const FSectorChoice Best = ChooseSector(Engager, ChooseArea(Engager), From);
	if (Best.Sector == INDEX_NONE)
	{
		Engager.Place = bValidPlace ? Place : GetNearestSpot(Engager, From);
		return;
	}

	const float CurrentCost = bValidPlace ? GetSectorCost(Engager, PlaceArea, PlaceSector, From) : TNumericLimits<float>::Max();
	const bool bSame = Best.Area == PlaceArea && Best.Sector == PlaceSector;
	const bool bBetterArea = Best.Area < PlaceArea && HasRoom(Best.Area, &Engager);
	if (!bValidPlace || (!bSame && (bBetterArea || Best.Cost < CurrentCost - SwitchMargin)))
	{
		Engager.Place = PickPoint(Engager, Best.Area, Best.Sector, From);
	}
	else
	{
		Engager.Place = Place;

		// Someone stands on its place, such as one that settled there after it chose: another point of the same sector, if clearly freer
		const double Clearance = GetClearance(Engager, Place);
		if (Clearance < GetSettings().MinSeparation * 0.75)
		{
			const FVector Point = PickPoint(Engager, PlaceArea, PlaceSector, From);
			if (GetClearance(Engager, Point) > Clearance + ClearanceMargin)
			{
				Engager.Place = Point;
			}
		}
	}
}

FVector UKzEngagementComponent::GetPathPoint(const AActor& Attacker, const FVector& Place) const
{
	const FVector From = Attacker.GetActorLocation();
	const FVector Center = GetCenter();
	const FVector ToFrom = (From - Center) * FVector(1.0, 1.0, 0.0);
	const FVector ToPlace = (Place - Center) * FVector(1.0, 1.0, 0.0);
	const double MinRadius = (GetSettings().bForbidden ? GetSettings().ForbiddenRadius : 0.0f) + GetSettings().MinSeparation;

	// Straight while that keeps clear of the target
	if (FMath::PointDistToSegment(FVector::ZeroVector, ToFrom, ToPlace) >= MinRadius)
	{
		return Place;
	}

	const double FromRadius = ToFrom.Size();
	const double Delta = FMath::FindDeltaAngleDegrees(GetYawDegrees(ToFrom), GetYawDegrees(ToPlace));
	const double StepAngle = FMath::RadiansToDegrees(FMath::Atan2(ArcStep, FMath::Max(FromRadius, MinRadius)));
	if (FMath::Abs(Delta) <= StepAngle)
	{
		return Place;
	}

	// Around it, easing toward the place's distance: a step along the tangent, as chasing a point on the arc itself spirals inside it
	const double Radius = FMath::Max(MinRadius, FMath::Lerp(FromRadius, ToPlace.Size(), StepAngle / FMath::Abs(Delta)));
	const FVector Outward = ToFrom.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	const FVector Tangent = FVector(-Outward.Y, Outward.X, 0.0) * FMath::Sign(Delta);
	for (const double Distance : { Radius, MinRadius })
	{
		FVector Point;
		if (CanStandAt(&Attacker, Center + Outward * Distance + Tangent * ArcStep, &Point))
		{
			return Point;
		}
	}

	// No room to go around it: whatever way the path finds
	return Place;
}

float UKzEngagementComponent::GetSectorLoad(int32 Area, int32 Sector, const FEngager* Ignore) const
{
	float Load = 0.0f;
	for (const FEngager& Engager : Engagers)
	{
		if (&Engager == Ignore || !Counts(Engager))
		{
			continue;
		}

		const FVector Location = GetCountedLocation(Engager);
		if (GetAreaAt(Location) == Area && GetSectorAt(Area, Location) == Sector)
		{
			Load += Engager.Weight;
		}
	}
	return Load;
}

int32 UKzEngagementComponent::GetAreaCount(int32 Area, const FEngager* Ignore) const
{
	int32 Count = 0;
	for (const FEngager& Engager : Engagers)
	{
		if (&Engager != Ignore && Counts(Engager) && GetAreaAt(GetCountedLocation(Engager)) == Area)
		{
			++Count;
		}
	}
	return Count;
}

bool UKzEngagementComponent::HasRoom(int32 Area, const FEngager* Ignore) const
{
	const int32 Capacity = GetSettings().Areas[Area].Capacity;
	return Capacity <= 0 || GetAreaCount(Area, Ignore) < Capacity;
}

bool UKzEngagementComponent::IsExempt(const FEngager& Engager) const
{
	const IGameplayTagAssetInterface* Tags = Cast<IGameplayTagAssetInterface>(Engager.Actor.Get());
	return Tags && Tags->HasAnyMatchingGameplayTags(GetSettings().ExemptTags);
}

int32 UKzEngagementComponent::GetPreferredArea(const FEngager& Engager) const
{
	if (Engager.PreferredArea.IsValid())
	{
		const int32 Index = GetSettings().Areas.IndexOfByPredicate([&Engager](const FKzEngagementArea& Area) { return Area.Tag == Engager.PreferredArea; });
		if (Index != INDEX_NONE)
		{
			return Index;
		}
	}
	return 0;
}

int32 UKzEngagementComponent::ChooseArea(const FEngager& Engager) const
{
	auto IsOpen = [this, &Engager](int32 Area)
	{
		FVector Spot;
		for (int32 Sector = 0; Sector < GetSettings().Areas[Area].GetSectorCount(); ++Sector)
		{
			if (FindSpot(Engager, Area, Sector, Spot))
			{
				return true;
			}
		}
		return false;
	};

	const int32 Preferred = GetPreferredArea(Engager);
	int32 Last = INDEX_NONE;
	for (int32 Area = Preferred; Area < GetSettings().Areas.Num(); ++Area)
	{
		if (IsOpen(Area))
		{
			if (HasRoom(Area, &Engager))
			{
				return Area;
			}
			Last = Area;
		}
	}

	// Closer in than it prefers only when it can't stand any farther
	for (int32 Area = Preferred - 1; Area >= 0 && Last == INDEX_NONE; --Area)
	{
		if (IsOpen(Area))
		{
			Last = Area;
		}
	}
	return Last;
}

bool UKzEngagementComponent::IsAreaLeaver(const FEngager& Engager, int32 Area) const
{
	const int32 Capacity = GetSettings().Areas[Area].Capacity;
	const int32 Excess = Capacity > 0 ? GetAreaCount(Area, nullptr) - Capacity : 0;
	if (Excess <= 0)
	{
		return false;
	}

	const FVector Center = GetCenter();
	TArray<TPair<double, const FEngager*>> Candidates;
	for (const FEngager& Other : Engagers)
	{
		if (Counts(Other) && !Other.bTravelling && !IsExempt(Other) && GetAreaAt(GetCountedLocation(Other)) == Area)
		{
			Candidates.Emplace(FVector::DistSquared2D(GetCountedLocation(Other), Center), &Other);
		}
	}
	Candidates.Sort([](const TPair<double, const FEngager*>& A, const TPair<double, const FEngager*>& B) { return A.Key > B.Key; });

	for (int32 Index = 0; Index < Excess && Index < Candidates.Num(); ++Index)
	{
		if (Candidates[Index].Value == &Engager)
		{
			return true;
		}
	}
	return false;
}

bool UKzEngagementComponent::IsSectorLeaver(const FEngager& Engager, int32 Area, int32 Sector) const
{
	const FKzEngagementArea& AreaSettings = GetSettings().Areas[Area];
	const int32 Count = AreaSettings.GetSectorCount();
	const float Weight = AreaSettings.GetSectorWeight(Sector);
	float Load = GetSectorLoad(Area, Sector, nullptr);
	if (Count <= 1 || Load <= Weight)
	{
		return false;
	}

	const float SectorAngle = 360.0f / Count;
	const float Start = Sector * SectorAngle;
	const int32 Previous = (Sector + Count - 1) % Count;
	const int32 Next = (Sector + 1) % Count;
	const float PreviousLoad = GetSectorLoad(Area, Previous, nullptr);
	const float NextLoad = GetSectorLoad(Area, Next, nullptr);

	// How far each settled one that isn't exempt is from a side with room for it, else from the lighter side
	TArray<TPair<float, const FEngager*>> Candidates;
	for (const FEngager& Other : Engagers)
	{
		if (!Counts(Other) || Other.bTravelling || IsExempt(Other))
		{
			continue;
		}

		const FVector Location = GetCountedLocation(Other);
		if (GetAreaAt(Location) != Area || GetSectorAt(Area, Location) != Sector)
		{
			continue;
		}

		const float Bearing = GetBearing(Area, Location);
		const float ToPrevious = Bearing - Start;
		const float ToNext = Start + SectorAngle - Bearing;
		const bool bPreviousRoom = PreviousLoad + Other.Weight <= AreaSettings.GetSectorWeight(Previous);
		const bool bNextRoom = NextLoad + Other.Weight <= AreaSettings.GetSectorWeight(Next);

		float Distance;
		if (bPreviousRoom && bNextRoom)
		{
			Distance = FMath::Min(ToPrevious, ToNext);
		}
		else if (bPreviousRoom || bNextRoom)
		{
			Distance = bPreviousRoom ? ToPrevious : ToNext;
		}
		else
		{
			Distance = PreviousLoad - AreaSettings.GetSectorWeight(Previous) <= NextLoad - AreaSettings.GetSectorWeight(Next) ? ToPrevious : ToNext;
		}
		Candidates.Emplace(Distance, &Other);
	}
	Candidates.Sort([](const TPair<float, const FEngager*>& A, const TPair<float, const FEngager*>& B) { return A.Key < B.Key; });

	for (const TPair<float, const FEngager*>& Candidate : Candidates)
	{
		if (Load <= Weight)
		{
			break;
		}
		if (Candidate.Value == &Engager)
		{
			return true;
		}
		Load -= Candidate.Value->Weight;
	}
	return false;
}

float UKzEngagementComponent::GetBearing(int32 Area, const FVector& Location) const
{
	const FVector Offset = Location - GetCenter();
	return static_cast<float>(FRotator::ClampAxis(FMath::RadiansToDegrees(FMath::Atan2(Offset.Y, Offset.X)) - GetReferenceYaw() - GetSettings().Areas[Area].SectorOffset));
}

FVector UKzEngagementComponent::GetLocationAt(int32 Area, float Bearing, float Radius) const
{
	const float Yaw = FMath::DegreesToRadians(GetReferenceYaw() + GetSettings().Areas[Area].SectorOffset + Bearing);
	return GetCenter() + FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.0f) * Radius;
}

FVector UKzEngagementComponent::GetCenter() const
{
	const AActor* Owner = GetOwner();
	return Owner ? Owner->GetActorLocation() : FVector::ZeroVector;
}

void UKzEngagementComponent::UpdateTick()
{
	SetComponentTickEnabled(CVarDrawEngagement.GetValueOnGameThread() && !Engagers.IsEmpty());
}