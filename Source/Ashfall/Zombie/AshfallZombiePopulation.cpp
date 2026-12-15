#include "Zombie/AshfallZombiePopulation.h"
#include "Zombie/AshfallZombieCharacter.h"
#include "Zombie/AshfallZombieDefinition.h"
#include "Zombie/AshfallZombieSettings.h"
#include "Zombie/AshfallZombieSubsystem.h"

#include "Components/BoxComponent.h"
#include "Core/AshfallLog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "NavigationSystem.h"

namespace
{
	/** Heights above the floor that must all be hidden: hips, chest and head; and how wide a body is. */
	constexpr float BodyCheckHeightsCm[] = { 80.f, 130.f, 175.f };
	constexpr float BodyCheckHalfWidthCm = 40.f;
	/** A player can look from the eyes or, with the camera behind and above, from higher up. */
	constexpr float EyeHeightCm = 165.f;
	constexpr float RaisedViewCm = 100.f;
	/** Tries to find a hidden middle for a group before the farthest one found has to do. */
	constexpr int32 GroupTries = 24;
	/** Updates without a single usable spot (navmesh not there yet) before an area counts as empty. */
	constexpr int32 MaxPlanAttempts = 20;

	/** Every point a player can look from right now. */
	void AddViewPoints(const TArray<APawn*>& Players, TArray<FVector>& Out)
	{
		for (const APawn* Player : Players)
		{
			const FVector Eyes = Player->GetPawnViewLocation();
			Out.Add(Eyes);
			Out.Add(Eyes + FVector(0.f, 0.f, RaisedViewCm));
			if (const APlayerController* Controller = Cast<APlayerController>(Player->GetController()))
			{
				FVector Camera;
				FRotator Rotation;
				Controller->GetPlayerViewPoint(Camera, Rotation);
				Out.Add(Camera);
			}
		}
	}

	/** Would a zombie standing on Floor be visible from any of these points, whichever way the player turns? */
	bool IsInSight(const UWorld* World, const FVector& Floor, const TArray<FVector>& ViewPoints, const TArray<APawn*>& Players)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallZombieSight), false);
		for (const APawn* Player : Players)
		{
			Params.AddIgnoredActor(Player);
		}
		for (const FVector& From : ViewPoints)
		{
			const FVector Side = FVector::CrossProduct(FVector::UpVector, (Floor - From).GetSafeNormal2D()) * BodyCheckHalfWidthCm;
			for (const float Height : BodyCheckHeightsCm)
			{
				const FVector Middle = Floor + FVector(0.f, 0.f, Height);
				for (const FVector& To : { Middle, Middle + Side, Middle - Side })
				{
					if (!World->LineTraceTestByChannel(From, To, ECC_Visibility, Params))
					{
						return true;
					}
				}
			}
		}
		return false;
	}

	float NearestDistance(const FVector& Point, const TArray<FVector>& Others)
	{
		float Nearest = TNumericLimits<float>::Max();
		for (const FVector& Other : Others)
		{
			Nearest = FMath::Min(Nearest, static_cast<float>(FVector::Dist2D(Point, Other)));
		}
		return Nearest;
	}
}

AAshfallZombiePopulation::AAshfallZombiePopulation()
{
	PrimaryActorTick.bCanEverTick = false;

	Area = CreateDefaultSubobject<UBoxComponent>(TEXT("Area"));
	Area->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Area->SetGenerateOverlapEvents(false);
	Area->SetCanEverAffectNavigation(false);
	Area->ShapeColor = FColor(120, 200, 90);
	SetRootComponent(Area);
}

void AAshfallZombiePopulation::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	Area->SetBoxExtent(AreaHalfExtentCm);
}

void AAshfallZombiePopulation::BeginPlay()
{
	Super::BeginPlay();
	if (UAshfallZombieSubsystem* Subsystem = GetWorld()->GetSubsystem<UAshfallZombieSubsystem>(); Subsystem && HasAuthority())
	{
		Subsystem->Register(this);
	}
}

void AAshfallZombiePopulation::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UAshfallZombieSubsystem* Subsystem = GetWorld()->GetSubsystem<UAshfallZombieSubsystem>())
	{
		Subsystem->Unregister(this);
	}
	Super::EndPlay(Reason);
}

int32 AAshfallZombiePopulation::PickMixIndex() const
{
	float Total = 0.f;
	for (const FAshfallZombieMixEntry& Entry : Mix)
	{
		Total += Entry.Definition ? Entry.Weight : 0.f;
	}
	float Pick = FMath::FRandRange(0.f, Total);
	for (int32 Index = 0; Index < Mix.Num(); ++Index)
	{
		if (Mix[Index].Definition && Total > 0.f && (Pick -= Mix[Index].Weight) <= 0.f)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

/** A random spot on the navmesh within Radius of Around that is still inside the area. */
bool AAshfallZombiePopulation::FindFloor(const FVector& Around, float Radius, FVector& OutFloor) const
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const FVector Wanted = Around + FVector(FMath::FRandRange(-Radius, Radius), FMath::FRandRange(-Radius, Radius), 0.f);
	FNavLocation Spot;
	if (!Navigation || !Navigation->ProjectPointToNavigation(Wanted, Spot, FVector(50.f, 50.f, AreaHalfExtentCm.Z)))
	{
		return false;
	}
	const FVector Local = GetActorTransform().InverseTransformPositionNoScale(Spot.Location);
	if (FMath::Abs(Local.X) > AreaHalfExtentCm.X || FMath::Abs(Local.Y) > AreaHalfExtentCm.Y)
	{
		return false;
	}
	OutFloor = Spot.Location;
	return true;
}

/** Rolls where the zombies of this match are. Happens once, before anyone has walked anywhere. */
void AAshfallZombiePopulation::Plan(const TArray<APawn*>& Players)
{
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Navigation || Navigation->IsNavigationBuildInProgress())
	{
		return;   // try again at the next update
	}

	// late joiners appear at a player start, so those count as places a player is
	TArray<FVector> Homes;
	TArray<FVector> ViewPoints;
	for (TActorIterator<APlayerStart> Start(GetWorld()); Start; ++Start)
	{
		Homes.Add(Start->GetActorLocation());
		const FVector Eyes = Start->GetActorLocation() + FVector(0.f, 0.f, EyeHeightCm - Start->GetSimpleCollisionHalfHeight());
		ViewPoints.Add(Eyes);
		ViewPoints.Add(Eyes + FVector(0.f, 0.f, RaisedViewCm));
	}
	for (const APawn* Player : Players)
	{
		Homes.Add(Player->GetActorLocation());
	}
	AddViewPoints(Players, ViewPoints);

	// a spot only counts if one can walk there from where the players are (not the top of a crate)
	const ANavigationData* NavData = Navigation->GetDefaultNavDataInstance();
	const FVector From = Players[0]->GetNavAgentLocation();
	const auto IsReachable = [this, Navigation, NavData, From](const FVector& To)
	{
		if (!NavData)
		{
			return false;
		}
		FPathFindingQuery Query(this, *NavData, From, To);
		Query.SetAllowPartialPaths(false);
		return Navigation->TestPathSync(Query);
	};
	const auto IsFarEnough = [this, &Homes](const FVector& Floor) { return NearestDistance(Floor, Homes) >= MinPlayerDistanceCm; };

	const int32 Wanted = FMath::RandRange(MinZombies, FMath::Max(MinZombies, MaxZombies));
	const float HalfMax = FMath::Max(AreaHalfExtentCm.X, AreaHalfExtentCm.Y);
	for (int32 Group = 0; Group < Wanted && Planned.Num() < Wanted; ++Group)
	{
		FVector Middle = FVector::ZeroVector;
		float MiddleDistance = -1.f;
		for (int32 Try = 0; Try < GroupTries; ++Try)
		{
			FVector Spot;
			if (!FindFloor(GetActorLocation(), HalfMax, Spot) || !IsFarEnough(Spot) || !IsReachable(Spot))
			{
				continue;
			}
			if (!IsInSight(GetWorld(), Spot, ViewPoints, Players))
			{
				Middle = Spot;
				MiddleDistance = 0.f;
				break;   // hidden: take it
			}
			if (const float Distance = NearestDistance(Spot, Homes); Distance > MiddleDistance)
			{
				Middle = Spot;
				MiddleDistance = Distance;
			}
		}
		if (MiddleDistance < 0.f)
		{
			continue;
		}
		const int32 Size = FMath::Min(FMath::RandRange(1, MaxGroupSize), Wanted - Planned.Num());
		for (int32 Member = 0; Member < Size; ++Member)
		{
			FVector Floor = Middle;
			if (Member > 0 && !(FindFloor(Middle, GroupRadiusCm, Floor) && IsFarEnough(Floor) && IsReachable(Floor)))
			{
				continue;
			}
			if (const int32 MixIndex = PickMixIndex(); MixIndex != INDEX_NONE)
			{
				Planned.Add({ Floor, MixIndex });
			}
		}
	}
	if (Planned.IsEmpty() && Wanted > 0)
	{
		if (++PlanAttempts < MaxPlanAttempts)
		{
			return;   // no navmesh yet, or nothing found by bad luck
		}
		UE_LOG(LogAshfall, Warning, TEXT("%s: found no place for any zombie. Check the area, the navmesh and MinPlayerDistanceCm."), *GetName());
	}
	bPlanned = true;
	UE_LOG(LogAshfall, Log, TEXT("%s: %d zombies live here this match (rolled %d)."), *GetName(), Planned.Num(), Wanted);
}

void AAshfallZombiePopulation::ExportPlan(TArray<FVector>& OutFloors, TArray<int32>& OutMixIndices) const
{
	for (const FPlannedZombie& Zombie : Planned)
	{
		OutFloors.Add(Zombie.Floor);
		OutMixIndices.Add(Zombie.MixIndex);
	}
}

void AAshfallZombiePopulation::ImportPlan(const TArray<FVector>& Floors, const TArray<int32>& MixIndices)
{
	Planned.Reset();
	Materialized.Reset();
	for (int32 i = 0; i < Floors.Num() && i < MixIndices.Num(); ++i)
	{
		if (Mix.IsValidIndex(MixIndices[i]) && Mix[MixIndices[i]].Definition)   // the mix may have changed since the save
		{
			Planned.Add({ Floors[i], MixIndices[i] });
		}
	}
	bPlanned = true;
	UE_LOG(LogAshfall, Log, TEXT("%s: %d planned zombies loaded from the save."), *GetName(), Planned.Num());
}

void AAshfallZombiePopulation::ServerUpdate(const UAshfallZombieSubsystem& Subsystem, const TArray<APawn*>& Players)
{
	const bool bFirst = !bPlanned;   // the planning update, and any before it that found nothing
	if (bFirst)
	{
		Plan(Players);
	}
	if (Planned.IsEmpty())
	{
		return;
	}

	TArray<FVector> ViewPoints;
	AddViewPoints(Players, ViewPoints);

	// at the start of the match everything within reach is simply there; later nothing may pop into view
	int32 Budget = UAshfallZombieSettings::Get()->MaxAliveZombies - Subsystem.CountAlive();
	int32 ThisUpdate = bFirst ? Planned.Num() : MaxPerUpdate;
	for (int32 Index = Planned.Num() - 1; Index >= 0; --Index)
	{
		const FPlannedZombie& Zombie = Planned[Index];
		float Nearest = TNumericLimits<float>::Max();
		for (const APawn* Player : Players)
		{
			Nearest = FMath::Min(Nearest, static_cast<float>(FVector::Dist(Player->GetActorLocation(), Zombie.Floor)));
		}
		if (Nearest < MinPlayerDistanceCm)
		{
			UE_LOG(LogAshfall, Verbose, TEXT("%s: a player reached a planned place first, it stays empty."), *GetName());
			Planned.RemoveAtSwap(Index);   // a player has been here: the place stays empty
			continue;
		}
		if (Nearest > MaterializeDistanceCm || Budget <= 0 || ThisUpdate <= 0
			|| (!bFirst && IsInSight(GetWorld(), Zombie.Floor, ViewPoints, Players)))
		{
			continue;
		}
		if (AAshfallZombieCharacter::Spawn(GetWorld(), Mix[Zombie.MixIndex].Definition, Zombie.Floor, FMath::FRandRange(-180.f, 180.f), Materialized))
		{
			if (!bFirst)
			{
				UE_LOG(LogAshfall, Log, TEXT("%s: a zombie appears out of sight, %.0f cm from the nearest player."), *GetName(), Nearest);
			}
			Planned.RemoveAtSwap(Index);
			--Budget;
			--ThisUpdate;
		}
	}
}
