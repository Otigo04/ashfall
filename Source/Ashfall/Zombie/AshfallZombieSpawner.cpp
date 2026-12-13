#include "Zombie/AshfallZombieSpawner.h"
#include "Zombie/AshfallZombieCharacter.h"
#include "Zombie/AshfallZombieDefinition.h"
#include "Zombie/AshfallZombieSettings.h"
#include "Zombie/AshfallZombieSubsystem.h"

#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Core/AshfallLog.h"
#include "Engine/World.h"
#include "NavigationSystem.h"

namespace
{
	/** Heights above the floor that must both be hidden from a player: chest and head. */
	constexpr float SightCheckHeightsCm[] = { 110.f, 175.f };
	constexpr int32 SpotTries = 8;
}

AAshfallZombieSpawner::AAshfallZombieSpawner()
{
	PrimaryActorTick.bCanEverTick = false;

	Radius = CreateDefaultSubobject<USphereComponent>(TEXT("Radius"));
	Radius->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Radius->SetGenerateOverlapEvents(false);
	Radius->SetCanEverAffectNavigation(false);
	Radius->ShapeColor = FColor(120, 200, 90);
	SetRootComponent(Radius);
}

void AAshfallZombieSpawner::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Radius->SetSphereRadius(SpawnRadiusCm);
}

void AAshfallZombieSpawner::BeginPlay()
{
	Super::BeginPlay();
	if (UAshfallZombieSubsystem* Subsystem = GetWorld()->GetSubsystem<UAshfallZombieSubsystem>(); Subsystem && HasAuthority())
	{
		Subsystem->Register(this);
	}
}

void AAshfallZombieSpawner::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UAshfallZombieSubsystem* Subsystem = GetWorld()->GetSubsystem<UAshfallZombieSubsystem>())
	{
		Subsystem->Unregister(this);
	}
	Super::EndPlay(Reason);
}

void AAshfallZombieSpawner::ServerUpdate(const UAshfallZombieSubsystem& Subsystem, const TArray<APawn*>& Players)
{
	Mine.RemoveAll([](const TWeakObjectPtr<AAshfallZombieCharacter>& Zombie) { return !Zombie.IsValid() || Zombie->IsZombieDead(); });
	const double Now = GetWorld()->GetTimeSeconds();
	if (Mine.Num() < AliveLastUpdate)
	{
		NextRespawnTime = Now + RespawnSeconds;   // the wait starts with the latest loss
	}
	AliveLastUpdate = Mine.Num();

	int32 Missing = Count - (RespawnSeconds > 0.f ? Mine.Num() : SpawnedTotal);
	if (RespawnSeconds > 0.f && Now < NextRespawnTime)
	{
		return;
	}
	Missing = FMath::Min3(Missing, MaxPerUpdate, UAshfallZombieSettings::Get()->MaxAliveZombies - Subsystem.CountAlive());
	if (Missing <= 0)
	{
		return;
	}
	const bool bActive = Players.ContainsByPredicate([this](const APawn* Player)
	{
		return FVector::DistSquared(Player->GetActorLocation(), GetActorLocation()) <= FMath::Square(ActivationDistanceCm);
	});
	if (!bActive)
	{
		return;
	}
	for (int32 Index = 0; Index < Missing; ++Index)
	{
		if (!TrySpawnOne(Players))
		{
			break;   // no hidden spot right now, try again at the next update
		}
	}
	AliveLastUpdate = Mine.Num();
}

bool AAshfallZombieSpawner::IsSpotAllowed(const FVector& Floor, const TArray<APawn*>& Players) const
{
	for (const APawn* Player : Players)
	{
		if (FVector::DistSquared(Player->GetActorLocation(), Floor) < FMath::Square(MinPlayerDistanceCm))
		{
			return false;
		}
		if (!bOnlyOutOfSight)
		{
			continue;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallZombieSpawnSight), false, Player);
		const FVector Eyes = Player->GetPawnViewLocation();
		for (const float Height : SightCheckHeightsCm)
		{
			if (!GetWorld()->LineTraceTestByChannel(Eyes, Floor + FVector(0.f, 0.f, Height), ECC_Visibility, Params))
			{
				return false;   // the player would see it appear
			}
		}
	}
	return true;
}

UAshfallZombieDefinition* AAshfallZombieSpawner::PickDefinition() const
{
	float Total = 0.f;
	for (const FAshfallZombieSpawnEntry& Entry : Spawns)
	{
		Total += Entry.Definition ? Entry.Weight : 0.f;
	}
	float Pick = FMath::FRandRange(0.f, Total);
	for (const FAshfallZombieSpawnEntry& Entry : Spawns)
	{
		if (Entry.Definition && Total > 0.f && (Pick -= Entry.Weight) <= 0.f)
		{
			return Entry.Definition;
		}
	}
	return nullptr;
}

bool AAshfallZombieSpawner::TrySpawnOne(const TArray<APawn*>& Players)
{
	UAshfallZombieDefinition* Definition = PickDefinition();
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Definition || !Navigation)
	{
		return false;
	}
	for (int32 Try = 0; Try < SpotTries; ++Try)
	{
		FNavLocation Spot;
		if (!Navigation->GetRandomReachablePointInRadius(GetActorLocation(), FMath::Max(SpawnRadiusCm, 1.f), Spot)
			|| !IsSpotAllowed(Spot.Location, Players))
		{
			continue;
		}
		if (AAshfallZombieCharacter::Spawn(GetWorld(), Definition, Spot.Location, FMath::FRandRange(-180.f, 180.f), Mine))
		{
			++SpawnedTotal;
			UE_LOG(LogAshfall, Log, TEXT("%s: spawned a zombie (%d of %d)."), *GetName(), SpawnedTotal, Count);
			return true;
		}
	}
	return false;
}
