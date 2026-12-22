// Copyright 2026 kirzo

#include "Combat/KzCombatTypes.h"
#include "Combat/KzCombatSettings.h"

const FVector* FKzHitDirection::FindPreset(const FGameplayTag& Tag)
{
	return UKzCombatSettings::Get()->HitDirections.Find(Tag);
}

void FKzHitDirection::PostSerialize(const FArchive& Ar)
{
	// Saved before the presets moved to Project Settings: the same preset, now by tag. None was the default then, and is never saved now.
	if (!Ar.IsLoading() || Preset_DEPRECATED == EKzHitDirectionPreset::None)
	{
		return;
	}

	using namespace KzTags::Combat;
	switch (Preset_DEPRECATED)
	{
	case EKzHitDirectionPreset::HitboxMotion:
		Mode = EKzHitDirectionMode::HitboxMotion;
		break;
	case EKzHitDirectionPreset::Custom:
		Mode = EKzHitDirectionMode::Custom;
		break;
	default:
		Mode = EKzHitDirectionMode::Preset;
		PresetTag = Preset_DEPRECATED == EKzHitDirectionPreset::RightToLeft ? HitDirection_RightToLeft.GetTag()
			: Preset_DEPRECATED == EKzHitDirectionPreset::LeftToRight ? HitDirection_LeftToRight.GetTag()
			: Preset_DEPRECATED == EKzHitDirectionPreset::Overhead ? HitDirection_Overhead.GetTag()
			: Preset_DEPRECATED == EKzHitDirectionPreset::Uppercut ? HitDirection_Uppercut.GetTag()
			: HitDirection_Thrust.GetTag();
		break;
	}
	Preset_DEPRECATED = EKzHitDirectionPreset::None;
}

FVector FKzHitDirection::GetAside(const FVector& Path, const FVector& Offset)
{
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Path.GetSafeNormal2D());
	return FVector::DotProduct(Offset, Right) < 0.0 ? -Right : Right;
}

FVector FKzHitDirection::ToWorld(const FVector& Attacker, const FVector& Facing, const FVector& Target, const FVector& Motion) const
{
	FVector Forward = (Target - Attacker).GetSafeNormal2D();
	if (Forward.IsNearlyZero())
	{
		Forward = FVector::ForwardVector;
	}

	if (Mode == EKzHitDirectionMode::HitboxMotion)
	{
		return Motion.IsNearlyZero(1.0) ? Forward : Motion.GetSafeNormal();
	}
	if (Mode == EKzHitDirectionMode::Aside)
	{
		const FVector Aside = GetAside(Facing, Target - Attacker);
		return Aside.IsNearlyZero() ? Forward : Aside;
	}

	const FVector* Preset = Mode == EKzHitDirectionMode::Preset ? FindPreset(PresetTag) : nullptr;
	const FVector Local = Mode == EKzHitDirectionMode::Custom ? Vector : Preset ? *Preset : FVector::ForwardVector;
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	const FVector World = Forward * Local.X + Right * Local.Y + FVector::UpVector * Local.Z;
	return World.IsNearlyZero() ? Forward : World.GetSafeNormal();
}

bool FKzHitReactionTargetData::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	FGameplayAbilityTargetData_SingleTargetHit::NetSerialize(Ar, Map, bOutSuccess);
	Ar << Direction;
	Ar << Knockback;

	uint8 Num = static_cast<uint8>(Magnitudes.Num());
	Ar << Num;
	if (Ar.IsLoading())
	{
		Magnitudes.Reset();
		for (uint8 Index = 0; Index < Num; ++Index)
		{
			FGameplayTag Tag;
			float Value = 0.0f;
			Tag.NetSerialize(Ar, Map, bOutSuccess);
			Ar << Value;
			Magnitudes.Add(Tag, Value);
		}
	}
	else
	{
		for (TPair<FGameplayTag, float>& Magnitude : Magnitudes)
		{
			Magnitude.Key.NetSerialize(Ar, Map, bOutSuccess);
			Ar << Magnitude.Value;
		}
	}
	return true;
}