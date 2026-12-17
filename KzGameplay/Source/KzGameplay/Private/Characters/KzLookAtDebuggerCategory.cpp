// Copyright 2026 kirzo

#include "Characters/KzLookAtDebuggerCategory.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "Animation/AnimClassInterface.h"
#include "Animation/AnimInstance.h"
#include "Animation/KzAnimNode_LookAt.h"
#include "Characters/KzLookAtComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"

namespace
{
	constexpr float AxisLength = 20.0f;
	constexpr float SphereRadius = 4.0f;
	constexpr float YawRadius = 100.0f;
	const FColor Grey(128, 128, 128);

	const USkeletalMeshComponent* GetMesh(const AActor& Actor)
	{
		const ACharacter* Character = Cast<ACharacter>(&Actor);
		return Character ? Character->GetMesh() : Actor.FindComponentByClass<USkeletalMeshComponent>();
	}

	/** The Kz Look At node of the mesh's Anim Blueprint, or of one it derives from. */
	const FKzAnimNode_LookAt* FindNode(const UAnimInstance* AnimInstance)
	{
		for (const UClass* Class = AnimInstance ? AnimInstance->GetClass() : nullptr; Class; Class = Class->GetSuperClass())
		{
			const IAnimClassInterface* AnimClass = IAnimClassInterface::GetFromClass(Class);
			if (!AnimClass)
			{
				break;
			}
			for (const FStructProperty* Property : AnimClass->GetAnimNodeProperties())
			{
				if (Property->Struct->IsChildOf(FKzAnimNode_LookAt::StaticStruct()))
				{
					return Property->ContainerPtrToValuePtr<FKzAnimNode_LookAt>(AnimInstance);
				}
			}
		}
		return nullptr;
	}

	FString Describe(const UObject* Object)
	{
		const UActorComponent* Component = Cast<UActorComponent>(Object);
		return Component ? FString::Printf(TEXT("%s of %s"), *Component->GetName(), *GetNameSafe(Component->GetOwner())) : GetNameSafe(Object);
	}
}

FKzLookAtDebuggerCategory::FKzLookAtDebuggerCategory()
{
	bShowOnlyWithDebugActor = false;
	BindKeyPress(EKeys::C.GetFName(), FGameplayDebuggerInputModifier::Shift, this, &FKzLookAtDebuggerCategory::ToggleChain, EGameplayDebuggerInputMode::Local);
}

TSharedRef<FGameplayDebuggerCategory> FKzLookAtDebuggerCategory::MakeInstance()
{
	return MakeShareable(new FKzLookAtDebuggerCategory());
}

void FKzLookAtDebuggerCategory::ToggleChain()
{
	bWholeChain = !bWholeChain;
}

void FKzLookAtDebuggerCategory::CollectData(APlayerController* OwnerPC, AActor* DebugActor)
{
	User = DebugActor ? DebugActor : OwnerPC ? OwnerPC->GetPawn() : nullptr;
}

void FKzLookAtDebuggerCategory::DrawData(APlayerController* OwnerPC, FGameplayDebuggerCanvasContext& CanvasContext)
{
	CanvasContext.Printf(TEXT("{white}[SHIFT + C] {green}Frames: {yellow}%s"), bWholeChain ? TEXT("the whole chain") : TEXT("the head"));

	UWorld* World = CanvasContext.World.Get();
	const AActor* Actor = User.Get();
	if (!World || !Actor)
	{
		CanvasContext.Printf(TEXT("{red}Select a character, or possess one."));
		return;
	}

	CanvasContext.Printf(TEXT("{green}Look At of {white}%s"), *Actor->GetName());
	const UKzLookAtComponent* LookAt = Actor->FindComponentByClass<UKzLookAtComponent>();
	if (!LookAt)
	{
		CanvasContext.Printf(TEXT("{red}No Look At component."));
		return;
	}

	const UKzLookAtComponent::FRequest* Request = LookAt->GetRequest();
	if (Request)
	{
		CanvasContext.Printf(TEXT("Looking at {yellow}%s{white}, asked by {yellow}%s{white}, priority %d"), *GetNameSafe(Request->Target.Get()), *Describe(Request->Source.Get()), Request->Priority);
	}
	else
	{
		CanvasContext.Printf(TEXT("{yellow}Nothing to look at."));
	}
	CanvasContext.Printf(TEXT("Alpha {yellow}%.2f{white}, weight {yellow}%.2f"), LookAt->Alpha, LookAt->GetWeight());
	if (LookAt->bLookAtPerceived)
	{
		CanvasContext.Printf(TEXT("Perceived: {yellow}%s"), *GetNameSafe(LookAt->PerceivedTarget.Get()));
	}
	CanvasContext.Printf(TEXT("{orange}Max Yaw {white}%.0f degrees to either side"), LookAt->MaxYaw);

	// Max Yaw to either side of where the owner faces, flat at the eyes
	const FVector Eyes = LookAt->GetEyesLocation();
	const FQuat Body = Actor->GetActorQuat();
	const float HalfWidth = FMath::DegreesToRadians(LookAt->MaxYaw);
	for (const float Side : { -1.0f, 1.0f })
	{
		DrawDebugLine(World, Eyes, Eyes + Body.RotateVector(FRotator(0.0f, Side * LookAt->MaxYaw, 0.0f).Vector()) * YawRadius, FColor::Orange, false, -1.0f, SDPG_Foreground);
	}
	DrawDebugCircleArc(World, Eyes, YawRadius, Body, HalfWidth, 16, FColor::Orange, false, -1.0f, SDPG_Foreground);

	if (Request)
	{
		const FVector Wanted = UKzLookAtComponent::GetTargetPoint(*Request);
		DrawDebugLine(World, Eyes, Wanted, Grey, false, -1.0f, SDPG_Foreground);
		DrawDebugSphere(World, Wanted, SphereRadius, 8, Grey, false, -1.0f, SDPG_Foreground);
	}

	if (LookAt->Alpha <= 0.0f)
	{
		return;
	}

	DrawDebugSphere(World, LookAt->Location, SphereRadius, 8, FColor::White, false, -1.0f, SDPG_Foreground);

	const USkeletalMeshComponent* Mesh = GetMesh(*Actor);
	const FKzAnimNode_LookAt* Node = Mesh ? FindNode(Mesh->GetAnimInstance()) : nullptr;
	if (!Node || Node->Chain.IsEmpty())
	{
		CanvasContext.Printf(TEXT("{red}No Kz Look At node in its Anim Blueprint: no head to draw."));
		return;
	}

	// The node's axes on the bones as the mesh shows them, after the Look At and its Alpha
	const FVector Forward = Node->ForwardAxis.GetSafeNormal();
	const FVector Up = FVector::VectorPlaneProject(Node->UpAxis, Forward).GetSafeNormal();
	const FVector Right = FVector::CrossProduct(Up, Forward);
	for (int32 Index = bWholeChain ? 0 : Node->Chain.Num() - 1; Index < Node->Chain.Num(); ++Index)
	{
		const int32 BoneIndex = Mesh->GetBoneIndex(Node->Chain[Index].Bone.BoneName);
		if (BoneIndex == INDEX_NONE)
		{
			continue;
		}
		const FTransform Bone = Mesh->GetBoneTransform(BoneIndex);
		const FVector Origin = Bone.GetLocation();
		DrawDebugLine(World, Origin, Origin + Bone.TransformVectorNoScale(Forward) * AxisLength, FColor::Red, false, -1.0f, SDPG_Foreground);
		DrawDebugLine(World, Origin, Origin + Bone.TransformVectorNoScale(Right) * AxisLength, FColor::Green, false, -1.0f, SDPG_Foreground);
		DrawDebugLine(World, Origin, Origin + Bone.TransformVectorNoScale(Up) * AxisLength, FColor::Blue, false, -1.0f, SDPG_Foreground);

		if (Index == Node->Chain.Num() - 1)
		{
			DrawDebugLine(World, Origin, Origin + Bone.TransformVectorNoScale(Forward) * FVector::Dist(Origin, LookAt->Location), FColor::Yellow, false, -1.0f, SDPG_Foreground);
		}
	}
}
#endif