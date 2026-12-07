// Copyright 2026 kirzo

#include "Animation/KzAnimInstance.h"

#include "AbilitySystemGlobals.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogKzAnim, Log, All);

namespace
{
	bool IsFloatingPoint(const FProperty* Property)
	{
		const FNumericProperty* Numeric = CastField<FNumericProperty>(Property);
		return Numeric && Numeric->IsFloatingPoint();
	}
}

bool FKzAnimPropertyMap::CanCopy(const FProperty* Source, const FProperty* Target)
{
	return Source && Target && (Source->SameType(Target) || (IsFloatingPoint(Source) && IsFloatingPoint(Target)));
}

void FKzAnimPropertyMap::Initialize(UAnimInstance* AnimInstance)
{
	Bindings.Reset();

	AActor* Owner = AnimInstance->GetOwningActor();
	if (!Owner)
	{
		return;
	}

	for (const FKzAnimPropertyMapping& Mapping : Mappings)
	{
		UObject* Source = nullptr;
		if (!Mapping.SourceClass)
		{
			continue;
		}
		if (Mapping.SourceClass->IsChildOf<AActor>())
		{
			Source = Owner->IsA(Mapping.SourceClass) ? Owner : nullptr;
		}
		else if (Mapping.SourceClass->IsChildOf<UActorComponent>())
		{
			Source = Owner->FindComponentByClass(Mapping.SourceClass.Get());
		}
		if (!Source)
		{
			continue;
		}

		const FProperty* SourceProperty = Mapping.SourceClass->FindPropertyByName(Mapping.SourceProperty);
		const FProperty* TargetProperty = AnimInstance->GetClass()->FindPropertyByName(Mapping.TargetProperty);
		if (!CanCopy(SourceProperty, TargetProperty))
		{
			UE_LOG(LogKzAnim, Warning, TEXT("%s: can't copy %s.%s into %s."), *AnimInstance->GetClass()->GetName(), *Mapping.SourceClass->GetName(), *Mapping.SourceProperty.ToString(), *Mapping.TargetProperty.ToString());
			continue;
		}

		Bindings.Add({ Source, SourceProperty, TargetProperty });
	}
}

void FKzAnimPropertyMap::Update(UAnimInstance* AnimInstance) const
{
	for (const FBinding& Binding : Bindings)
	{
		const UObject* Source = Binding.Source.Get();
		if (!Source)
		{
			continue;
		}

		const void* SourceValue = Binding.SourceProperty->ContainerPtrToValuePtr<void>(Source);
		void* TargetValue = Binding.TargetProperty->ContainerPtrToValuePtr<void>(AnimInstance);
		// A bool can be a bitfield, which a plain copy would overwrite whole
		if (const FBoolProperty* SourceBool = CastField<FBoolProperty>(Binding.SourceProperty))
		{
			CastFieldChecked<FBoolProperty>(Binding.TargetProperty)->SetPropertyValue(TargetValue, SourceBool->GetPropertyValue(SourceValue));
		}
		else if (Binding.SourceProperty->SameType(Binding.TargetProperty))
		{
			Binding.TargetProperty->CopyCompleteValue(TargetValue, SourceValue);
		}
		else
		{
			const double Value = CastFieldChecked<FNumericProperty>(Binding.SourceProperty)->GetFloatingPointPropertyValue(SourceValue);
			CastFieldChecked<FNumericProperty>(Binding.TargetProperty)->SetFloatingPointPropertyValue(TargetValue, Value);
		}
	}
}

void UKzAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	if (const ACharacter* Character = Cast<ACharacter>(GetOwningActor()))
	{
		MovementComponent = Character->GetCharacterMovement();
	}

	if (UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwningActor()))
	{
		GameplayTagPropertyMap.Initialize(this, AbilitySystem);
	}

	ComponentPropertyMap.Initialize(this);
}

void UKzAnimInstance::NativeBeginPlay()
{
	Super::NativeBeginPlay();

	// A native mesh can initialize its animation before the Blueprint components exist
	ComponentPropertyMap.Initialize(this);
}

void UKzAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	ComponentPropertyMap.Update(this);

	if (!MovementComponent)
	{
		return;
	}

	GroundSpeed = MovementComponent->Velocity.Size2D();
	bHasAcceleration = !MovementComponent->GetCurrentAcceleration().IsNearlyZero();
	bIsFalling = MovementComponent->IsFalling();
}