#include "Inventory/AshfallItemPickup.h"
#include "Inventory/AshfallItemDefinition.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

AAshfallItemPickup::AAshfallItemPickup()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

void AAshfallItemPickup::BeginPlay()
{
	Super::BeginPlay();
	if (!CarrierBody)
	{
		BuildVisual();
	}
}

void AAshfallItemPickup::BuildVisual()
{
	if (Visual || !Stack.IsValid())
	{
		return;
	}
	FRotator Lay = FRotator::ZeroRotator;
	FVector Scale = FVector::OneVector;
	if (Stack.Item->WorldSkeletalMesh)
	{
		USkeletalMeshComponent* Mesh = NewObject<USkeletalMeshComponent>(this);
		Mesh->SetSkeletalMesh(Stack.Item->WorldSkeletalMesh);
		Visual = Mesh;
		Lay = FRotator(0.f, 0.f, 90.f);   // a gun lies on its side
	}
	else if (Stack.Item->WorldMesh)
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
		Mesh->SetStaticMesh(Stack.Item->WorldMesh);
		Visual = Mesh;
		Scale = FVector(Stack.Item->WorldScale);
		Mesh->SetRelativeScale3D(Scale);
	}
	else
	{
		return;
	}
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Visual->SetupAttachment(Root);
	Visual->SetRelativeRotation(Lay);
	Visual->RegisterComponent();
	// sit the lowest point on the floor
	const FBoxSphereBounds Bounds = Visual->CalcBounds(FTransform(Lay, FVector::ZeroVector, Scale));
	Visual->SetRelativeLocation(FVector(-Bounds.Origin.X, -Bounds.Origin.Y, Bounds.BoxExtent.Z - Bounds.Origin.Z + 0.3f));

	// lids and caps ride on the body at their pivot
	for (const FAshfallItemPart& Part : Stack.Item->WorldParts)
	{
		if (!Part.Mesh)
		{
			continue;
		}
		UStaticMeshComponent* PartMesh = NewObject<UStaticMeshComponent>(this);
		PartMesh->SetStaticMesh(Part.Mesh);
		PartMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PartMesh->SetupAttachment(Visual);
		PartMesh->SetRelativeLocation(Part.PivotCm);
		PartMesh->RegisterComponent();
	}
}

AAshfallItemPickup* AAshfallItemPickup::SpawnAt(UWorld* World, const FAshfallItemStack& Stack, const FVector& Location, float Yaw)
{
	if (!World || !Stack.IsValid())
	{
		return nullptr;
	}
	FVector Floor = Location;
	FHitResult Hit;
	if (World->LineTraceSingleByObjectType(Hit, Location + FVector(0.f, 0.f, 80.f), Location - FVector(0.f, 0.f, 600.f),
		FCollisionObjectQueryParams(ECC_WorldStatic)))
	{
		Floor = Hit.ImpactPoint;
	}
	AAshfallItemPickup* Pickup = World->SpawnActorDeferred<AAshfallItemPickup>(StaticClass(), FTransform(FRotator(0.f, Yaw, 0.f), Floor),
		nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Pickup->Stack = Stack;
	Pickup->Stack.World = nullptr;
	Pickup->FinishSpawning(FTransform(FRotator(0.f, Yaw, 0.f), Floor));
	return Pickup;
}

AAshfallItemPickup* AAshfallItemPickup::SpawnCarried(const FAshfallItemStack& Stack, UPrimitiveComponent* Body, UMeshComponent* Mesh)
{
	if (!Body || !Stack.IsValid())
	{
		return nullptr;
	}
	UWorld* World = Body->GetWorld();
	const FTransform At(Body->GetComponentLocation());
	AAshfallItemPickup* Pickup = World->SpawnActorDeferred<AAshfallItemPickup>(StaticClass(), At, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Pickup->Stack = Stack;
	Pickup->CarrierBody = Body;
	Pickup->CarrierMesh = Mesh;
	Pickup->FinishSpawning(At);
	Pickup->AttachToComponent(Body, FAttachmentTransformRules::KeepWorldTransform);
	return Pickup;
}

void AAshfallItemPickup::Consume()
{
	if (CarrierMesh)
	{
		CarrierMesh->DestroyComponent();
		CarrierMesh = nullptr;
	}
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	if (CarrierBody)
	{
		CarrierBody->DestroyComponent();
		CarrierBody = nullptr;
	}
	Destroy();
}
