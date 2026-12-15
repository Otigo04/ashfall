#include "Inventory/AshfallLootContainer.h"

#include "Combat/AshfallHealthComponent.h"
#include "Core/AshfallCollision.h"
#include "Core/AshfallLog.h"
#include "Inventory/AshfallContainerComponent.h"
#include "Inventory/AshfallItemPickup.h"
#include "Inventory/AshfallLootTable.h"
#include "Player/AshfallPlayerController.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

AAshfallLootContainer::AAshfallLootContainer()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	ContainerName = NSLOCTEXT("Ashfall", "ContainerName", "Crate");

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	// a plain crate until a real mesh is set on the component (in a Blueprint or in the level)
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (CubeMesh.Succeeded())
	{
		Mesh->SetStaticMesh(CubeMesh.Object);
	}
	if (BasicMaterial.Succeeded())
	{
		Mesh->SetMaterial(0, BasicMaterial.Object);
	}
	Mesh->SetRelativeScale3D(FVector(0.8f, 0.5f, 0.5f));
	Mesh->SetRelativeLocation(FVector(0.f, 0.f, 25.f));
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	Mesh->SetCollisionResponseToChannel(ASHFALL_TRACE_INTERACT, ECR_Ignore);   // the aim box takes the trace

	AimBox = CreateDefaultSubobject<UBoxComponent>(TEXT("AimBox"));
	AimBox->SetupAttachment(Root);
	AimBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	AimBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	AimBox->SetCollisionResponseToChannel(ASHFALL_TRACE_INTERACT, ECR_Block);
	AimBox->SetGenerateOverlapEvents(false);
	AimBox->SetCanEverAffectNavigation(false);

	Contents = CreateDefaultSubobject<UAshfallContainerComponent>(TEXT("Contents"));
}

void AAshfallLootContainer::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAshfallLootContainer, LockedBy);
	DOREPLIFETIME(AAshfallLootContainer, bDeathBag);
	DOREPLIFETIME(AAshfallLootContainer, bStorage);
	DOREPLIFETIME(AAshfallLootContainer, StorageName);
	DOREPLIFETIME(AAshfallLootContainer, StorageGrid);
}

void AAshfallLootContainer::BeginPlay()
{
	Super::BeginPlay();
	ApplyLook();
	if (HasAuthority() && LootTable && !bDeathBag)
	{
		TArray<FAshfallItemStack> Found;
		LootTable->Roll(Found);
		for (const FAshfallItemStack& Stack : Found)
		{
			Contents->Add(Stack);
		}
		UE_LOG(LogAshfall, Log, TEXT("%s: %d finds from %s."), *GetName(), Found.Num(), *GetNameSafe(LootTable));
	}
}

void AAshfallLootContainer::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(LockTimer);
	Super::EndPlay(EndPlayReason);
}

void AAshfallLootContainer::OnRep_DeathBag()
{
	ApplyLook();
}

void AAshfallLootContainer::OnRep_Storage()
{
	ApplyLook();
}

void AAshfallLootContainer::InitStorage(const FText& Name, const FIntPoint& Grid)
{
	bStorage = true;
	StorageName = Name;
	StorageGrid = Grid;
	ApplyLook();
}

void AAshfallLootContainer::ApplyLook()
{
	if (bStorage)
	{
		Contents->GridSize = StorageGrid;
		Mesh->SetVisibility(false);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		AimBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);   // the piece takes the aim and the prompt
		return;
	}
	if (bDeathBag)
	{
		Contents->GridSize = DeathBagGridSize;
		Mesh->SetRelativeScale3D(DeathBagScale);
		Mesh->SetRelativeLocation(FVector(0.f, 0.f, 50.f * DeathBagScale.Z));
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);   // walk over a bag
	}
	// the aim box wraps the mesh, never tiny
	const FBoxSphereBounds Bounds = Mesh->CalcBounds(Mesh->GetComponentTransform());
	const FVector Extent = Bounds.BoxExtent.ComponentMax(FVector(15.f));
	AimBox->SetBoxExtent(Extent);
	AimBox->SetWorldLocation(Bounds.Origin);
}

FText AAshfallLootContainer::GetTitle() const
{
	return bDeathBag ? NSLOCTEXT("Ashfall", "DeathBagName", "Dropped bag") : (bStorage ? StorageName : ContainerName);
}

bool AAshfallLootContainer::IsInReachOf(const AActor* Pawn) const
{
	return IsValid(Pawn) && FVector::Dist(Pawn->GetActorLocation(), GetActorLocation()) <= ReleaseDistanceCm;
}

// ---------------------------------------------------------------- interaction

FText AAshfallLootContainer::GetInteractionPrompt_Implementation() const
{
	return IsLocked()
		? FText::Format(NSLOCTEXT("Ashfall", "ContainerBusy", "{0} (in use)"), GetTitle())
		: FText::Format(NSLOCTEXT("Ashfall", "ContainerSearch", "Search {0}"), GetTitle());
}

bool AAshfallLootContainer::CanInteract_Implementation(const APawn* Interactor) const
{
	return IsValid(Interactor) && (!IsLocked() || IsLockedBy(Interactor->GetPlayerState()));
}

void AAshfallLootContainer::Interact_Implementation(APawn* Interactor)
{
	if (!HasAuthority() || !IsValid(Interactor))
	{
		return;
	}
	APlayerState* Player = Interactor->GetPlayerState();
	AAshfallPlayerController* Controller = Cast<AAshfallPlayerController>(Interactor->GetController());
	if (!Player || !Controller || (IsLocked() && !IsLockedBy(Player)))
	{
		return;
	}
	LockedBy = Player;
	ForceNetUpdate();
	GetWorldTimerManager().SetTimer(LockTimer, this, &AAshfallLootContainer::CheckLock, LockCheckSeconds, true);
	Controller->Client_OpenLoot(this);
}

FGameplayTag AAshfallLootContainer::GetInteractionTag_Implementation() const
{
	return FGameplayTag::RequestGameplayTag(FName(TEXT("Interaction.Container")), false);
}

// ---------------------------------------------------------------- lock

void AAshfallLootContainer::CheckLock()
{
	if (!LockedBy)
	{
		RemoveIfSpent();
		return;
	}
	const APlayerController* Controller = LockedBy->GetPlayerController();
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!Pawn || !UAshfallHealthComponent::IsAliveActor(Pawn) || !IsInReachOf(Pawn))
	{
		ForceRelease();
	}
}

void AAshfallLootContainer::ForceRelease()
{
	if (AAshfallPlayerController* Controller = LockedBy ? Cast<AAshfallPlayerController>(LockedBy->GetPlayerController()) : nullptr)
	{
		Controller->Client_CloseLoot();
	}
	Release();
}

void AAshfallLootContainer::Release()
{
	if (!HasAuthority())
	{
		return;
	}
	LockedBy = nullptr;
	GetWorldTimerManager().ClearTimer(LockTimer);
	ForceNetUpdate();
	RemoveIfSpent();
}

void AAshfallLootContainer::RemoveIfSpent()
{
	if (bDeathBag && !IsLocked() && Contents->GetItems().IsEmpty())
	{
		Destroy();
	}
}

// ---------------------------------------------------------------- death bag

AAshfallLootContainer* AAshfallLootContainer::SpawnEmptyDeathBag(UWorld* World, const FTransform& Where)
{
	if (!World || World->GetNetMode() == NM_Client)
	{
		return nullptr;
	}
	AAshfallLootContainer* Bag = World->SpawnActorDeferred<AAshfallLootContainer>(StaticClass(), Where, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Bag)
	{
		Bag->bDeathBag = true;
		Bag->FinishSpawning(Where);
	}
	return Bag;
}

AAshfallLootContainer* AAshfallLootContainer::SpawnDeathBag(UWorld* World, const FVector& Where, UAshfallInventoryComponent* From)
{
	if (!World || !From)
	{
		return nullptr;
	}
	FVector Floor = Where;
	FHitResult Hit;
	if (World->LineTraceSingleByObjectType(Hit, Where + FVector(0.f, 0.f, 80.f), Where - FVector(0.f, 0.f, 600.f),
		FCollisionObjectQueryParams(ECC_WorldStatic)))
	{
		Floor = Hit.ImpactPoint;
	}
	AAshfallLootContainer* Bag = World->SpawnActorDeferred<AAshfallLootContainer>(StaticClass(), FTransform(Floor), nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Bag)
	{
		return nullptr;
	}
	Bag->bDeathBag = true;
	Bag->FinishSpawning(FTransform(Floor));

	TArray<FAshfallItemStack> Left;
	From->DrainInto(Bag->GetContents(), Left);
	for (const FAshfallItemStack& Stack : Left)
	{
		AAshfallItemPickup::SpawnAt(World, Stack, Floor + FVector(40.f, 0.f, 0.f), 0.f);   // does not fit: it lies next to the bag
	}
	if (Bag->GetContents()->GetItems().IsEmpty())
	{
		Bag->Destroy();   // the player carried nothing
		return nullptr;
	}
	UE_LOG(LogAshfall, Log, TEXT("Death bag %s with %d stacks."), *Bag->GetName(), Bag->GetContents()->GetItems().Num());
	return Bag;
}
