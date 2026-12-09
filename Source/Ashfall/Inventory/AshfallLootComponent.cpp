#include "Inventory/AshfallLootComponent.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Inventory/AshfallItemPickup.h"
#include "Combat/AshfallWeaponComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"

UAshfallLootComponent::UAshfallLootComponent()
{
	GridSize = FIntPoint(6, 5);
}

void UAshfallLootComponent::BeginPlay()
{
	Super::BeginPlay();
	if (UAshfallHealthComponent* Health = GetOwner()->FindComponentByClass<UAshfallHealthComponent>())
	{
		Health->OnDeath.AddUniqueDynamic(this, &UAshfallLootComponent::HandleDeath);
	}
	if (UAshfallWeaponComponent* Weapons = GetOwner()->FindComponentByClass<UAshfallWeaponComponent>())
	{
		Weapons->OnDropped.AddUniqueDynamic(this, &UAshfallLootComponent::HandleWeaponDropped);
	}
}

void UAshfallLootComponent::HandleDeath(const FAshfallDamageInfo& Info)
{
	if (bDead)
	{
		return;
	}
	bDead = true;
	for (const FAshfallLootEntry& Entry : Table)
	{
		if (Entry.Item && FMath::FRand() <= Entry.Chance)
		{
			FAshfallItemStack Stack;
			Stack.Item = Entry.Item;
			Stack.Count = FMath::RandRange(Entry.Min, FMath::Max(Entry.Min, Entry.Max));
			Add(Stack);
		}
	}
}

void UAshfallLootComponent::HandleWeaponDropped(UAshfallWeaponDefinition* Weapon, int32 Loaded, UPrimitiveComponent* Body,
	UMeshComponent* Mesh)
{
	if (!WeaponItem || WeaponItem->Weapon != Weapon)
	{
		return;
	}
	FAshfallItemStack Stack;
	Stack.Item = WeaponItem;
	Stack.Loaded = Loaded;
	AAshfallItemPickup::SpawnCarried(Stack, Body, Mesh);
}

FVector UAshfallLootComponent::GetLootLocation_Implementation() const
{
	// the ragdoll leaves the capsule behind: ask the hips
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	return Character && Character->GetMesh() ? Character->GetMesh()->GetSocketLocation(TEXT("pelvis"))
		: GetOwner()->GetActorLocation();
}
