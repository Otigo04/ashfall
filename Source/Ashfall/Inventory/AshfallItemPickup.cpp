#include "Inventory/AshfallItemPickup.h"
#include "Core/AshfallCollision.h"
#include "Core/AshfallLog.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Player/AshfallPlayerController.h"

#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

AAshfallItemPickup::AAshfallItemPickup()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	AimBox = CreateDefaultSubobject<UBoxComponent>(TEXT("AimBox"));
	AimBox->SetupAttachment(Root);
	AimBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	AimBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	AimBox->SetCollisionResponseToChannel(ASHFALL_TRACE_INTERACT, ECR_Block);
	AimBox->SetGenerateOverlapEvents(false);
	AimBox->SetCanEverAffectNavigation(false);
}

void AAshfallItemPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAshfallItemPickup, Stack);
}

void AAshfallItemPickup::OnRep_Stack()
{
	BuildVisual();   // does nothing when it is already built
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

	// the aim box wraps the look (the meshes themselves have no collision), never smaller than MinAimExtentCm
	const FVector Extent = Bounds.BoxExtent.ComponentMax(FVector(MinAimExtentCm));
	AimBox->SetBoxExtent(Extent);
	AimBox->SetRelativeLocation(FVector(0.f, 0.f, Extent.Z));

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
	Pickup->bSpawnedInGame = true;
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
	Pickup->SetReplicates(false);   // the carrier body is local
	Pickup->Stack = Stack;
	Pickup->CarrierBody = Body;
	Pickup->CarrierMesh = Mesh;
	Pickup->FinishSpawning(At);
	Pickup->AttachToComponent(Body, FAttachmentTransformRules::KeepWorldTransform);
	return Pickup;
}

FText AAshfallItemPickup::GetInteractionPrompt_Implementation() const
{
	if (!Stack.IsValid())
	{
		return FText::GetEmpty();
	}
	const FText Name = Stack.Item->DisplayName;
	return Stack.Count > 1
		? FText::Format(NSLOCTEXT("Ashfall", "PickupPromptMany", "Pick up {0} x{1}"), Name, FText::AsNumber(Stack.Count))
		: FText::Format(NSLOCTEXT("Ashfall", "PickupPrompt", "Pick up {0}"), Name);
}

bool AAshfallItemPickup::CanInteract_Implementation(const APawn* Interactor) const
{
	return Stack.IsValid() && IsValid(Interactor) && Interactor->FindComponentByClass<UAshfallInventoryComponent>() != nullptr;
}

void AAshfallItemPickup::Interact_Implementation(APawn* Interactor)
{
	if (!HasAuthority() || !Stack.IsValid() || !IsValid(Interactor))
	{
		return;
	}
	UAshfallInventoryComponent* Bag = Interactor->FindComponentByClass<UAshfallInventoryComponent>();
	if (!Bag)
	{
		return;
	}
	const int32 Before = Stack.Count;
	const int32 Left = Bag->Add(Stack);
	if (Left <= 0)
	{
		Destroy();   // everything went into the bag; clients lose the actor through replication
	}
	else
	{
		if (Left < Before)
		{
			Stack.Count = Left;   // part of it fit: the rest stays lying here
			ForceNetUpdate();
		}
		UE_LOG(LogAshfall, Log, TEXT("%s: the bag of '%s' has no room for all of it."), *GetName(), *GetNameSafe(Interactor));
		AAshfallPlayerController::SendNotice(Interactor, NSLOCTEXT("Ashfall", "BagFull", "Bag full"));
	}
}

FGameplayTag AAshfallItemPickup::GetInteractionTag_Implementation() const
{
	return FGameplayTag::RequestGameplayTag(FName(TEXT("Interaction.Pickup")), false);
}

void AAshfallItemPickup::RestoreStack(const FAshfallItemStack& NewStack)
{
	if (HasAuthority() && NewStack.IsValid())
	{
		Stack = NewStack;
		Stack.World = nullptr;
		OnRep_Stack();
		ForceNetUpdate();
	}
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
