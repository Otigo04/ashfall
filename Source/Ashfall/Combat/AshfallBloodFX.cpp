#include "Combat/AshfallBloodFX.h"

#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	template <typename T>
	T* Load(const FString& Name)
	{
		return LoadObject<T>(nullptr, *FString::Printf(TEXT("/Game/Ashfall/VFX/Combat/Blood/%s.%s"), *Name, *Name),
			nullptr, LOAD_NoWarn);
	}

	const float DropletLife = 3.f;
}

AAshfallBloodFX::AAshfallBloodFX()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	Drops = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Drops"));
	SetRootComponent(Drops);
	Drops->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Drops->SetCastShadow(false);
	Drops->bReceivesDecals = false;
	Drops->SetMobility(EComponentMobility::Movable);
}

AAshfallBloodFX* AAshfallBloodFX::Get(UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AAshfallBloodFX> It(World); It; ++It)
	{
		return *It;
	}
	return World->SpawnActor<AAshfallBloodFX>();
}

void AAshfallBloodFX::BeginPlay()
{
	Super::BeginPlay();
	Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
	Drops->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	if (UMaterialInterface* Material = Load<UMaterialInterface>(TEXT("M_FX_BloodDrop")))
	{
		Drops->SetMaterial(0, Material);
	}
	MistMaterial = Load<UMaterialInterface>(TEXT("M_FX_BloodMist"));
	PoolMaterial = Load<UMaterialInterface>(TEXT("MI_FX_BloodPool"));
	for (int32 i = 1; i <= 4; ++i)
	{
		if (UMaterialInterface* Material = Load<UMaterialInterface>(FString::Printf(TEXT("MI_FX_BloodSplat_%02d"), i)))
		{
			SplatMaterials.Add(Material);
		}
	}
	Droplets.SetNum(MaxDroplets);
	Transforms.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), MaxDroplets);
	Drops->AddInstances(Transforms, false, true);
}

UMaterialInterface* AAshfallBloodFX::RandomSplat() const
{
	return SplatMaterials.Num() ? SplatMaterials[FMath::RandHelper(SplatMaterials.Num())].Get() : nullptr;
}

UMaterialInterface* AAshfallBloodFX::GetWoundMaterial() const
{
	return RandomSplat();
}

bool AAshfallBloodFX::TraceWorld(FHitResult& Hit, const FVector& From, const FVector& To) const
{
	// level geometry only: droplets must not stick to people
	const FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallBlood), false);
	return GetWorld()->LineTraceSingleByObjectType(Hit, From, To, Objects, Params);
}

void AAshfallBloodFX::Emit(const FVector& Location, const FVector& Velocity, float Size)
{
	if (Droplets.IsEmpty())
	{
		return;
	}
	FAshfallDroplet& Drop = Droplets[NextDroplet];
	NextDroplet = (NextDroplet + 1) % Droplets.Num();
	Drop.Location = Location;
	Drop.Velocity = Velocity;
	Drop.Size = Size;
	Drop.Age = 0.f;
	Drop.bAlive = true;
}

UDecalComponent* AAshfallBloodFX::Splat(const FVector& Point, const FVector& Normal, float Size, UMaterialInterface* Material)
{
	if (!Material)
	{
		return nullptr;
	}
	FRotator Rotation = (-Normal).Rotation();
	Rotation.Roll = FMath::FRandRange(0.f, 360.f);
	UDecalComponent* Decal = UGameplayStatics::SpawnDecalAtLocation(GetWorld(), Material, FVector(6.f, Size, Size),
		Point, Rotation, 0.f);
	if (!Decal)
	{
		return nullptr;
	}
	Decal->SetFadeScreenSize(0.0006f);
	Decal->SortOrder = Splats.Num() % 128;
	Splats.Add(Decal);
	while (Splats.Num() > MaxSplats)
	{
		if (Splats[0])
		{
			Splats[0]->DestroyComponent();
		}
		Splats.RemoveAt(0);
	}
	return Decal;
}

void AAshfallBloodFX::Wound(const FVector& Location, const FVector& Direction, float Amount)
{
	const FVector Forward = Direction.GetSafeNormal();
	const int32 Count = FMath::RoundToInt32(DropletsPerWound * Amount);
	for (int32 i = 0; i < Count; ++i)
	{
		// two thirds leave through the back, the rest sprays towards the shooter
		const bool bExit = i % 3 != 0;
		const FVector Aim = (bExit ? Forward : -Forward) + FMath::VRand() * (bExit ? 0.55f : 0.8f) + FVector(0.f, 0.f, 0.25f);
		const float Speed = bExit ? FMath::FRandRange(120.f, 620.f) : FMath::FRandRange(60.f, 300.f);
		const float Size = FMath::Square(FMath::FRand()) * 1.9f + 0.55f;
		Emit(Location + FMath::VRand() * 2.f, Aim.GetSafeNormal() * Speed, Size);
	}

	// the wall behind the victim
	FHitResult Hit;
	if (TraceWorld(Hit, Location, Location + Forward * WallReach))
	{
		const float Near = 1.f - Hit.Distance / WallReach;
		Splat(Hit.ImpactPoint, Hit.ImpactNormal, (22.f + 40.f * Near) * Amount, RandomSplat());
		for (int32 i = 0; i < 4; ++i)
		{
			const FVector Around = Hit.ImpactPoint + FVector::VectorPlaneProject(FMath::VRand(), Hit.ImpactNormal) * 55.f;
			FHitResult Small;
			if (TraceWorld(Small, Around + Hit.ImpactNormal * 20.f, Around - Hit.ImpactNormal * 20.f))
			{
				Splat(Small.ImpactPoint, Small.ImpactNormal, FMath::FRandRange(6.f, 16.f), RandomSplat());
			}
		}
	}
	// and the floor underneath
	for (int32 i = 0; i < 3; ++i)
	{
		const FVector From = Location + Forward * FMath::FRandRange(10.f, 130.f) + FVector(FMath::FRandRange(-35.f, 35.f),
			FMath::FRandRange(-35.f, 35.f), 0.f);
		FHitResult Floor;
		if (TraceWorld(Floor, From, From - FVector(0.f, 0.f, 400.f)))
		{
			Splat(Floor.ImpactPoint, Floor.ImpactNormal, FMath::FRandRange(12.f, 30.f) * Amount, RandomSplat());
		}
	}

	if (!MistMaterial)
	{
		return;
	}
	for (int32 i = 0; i < FMath::RoundToInt32(7 * Amount); ++i)
	{
		FAshfallMist& Mist = Mists.AddDefaulted_GetRef();
		Mist.Mesh = NewObject<UStaticMeshComponent>(this);
		Mist.Mesh->SetStaticMesh(Plane);
		Mist.Mesh->SetMobility(EComponentMobility::Movable);
		Mist.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mist.Mesh->SetCastShadow(false);
		Mist.Mesh->bReceivesDecals = false;
		Mist.Mesh->RegisterComponent();
		Mist.Mesh->SetWorldLocation(Location + FMath::VRand() * 5.f);
		Mist.Mesh->SetWorldScale3D(FVector(0.01f));
		Mist.Material = Mist.Mesh->CreateDynamicMaterialInstance(0, MistMaterial);
		const FVector Aim = (i % 3 == 0 ? -Forward : Forward) + FMath::VRand() * 0.6f;
		Mist.Velocity = Aim.GetSafeNormal() * FMath::FRandRange(50.f, 220.f);
		Mist.Life = FMath::FRandRange(0.3f, 0.65f);
		Mist.StartSize = FMath::FRandRange(8.f, 14.f);
		Mist.EndSize = FMath::FRandRange(30.f, 62.f);
		Mist.Roll = FMath::FRandRange(0.f, 360.f);
	}
}

void AAshfallBloodFX::Drip(USceneComponent* Source, FName Bone, const FVector& Location, float Duration)
{
	if (!Source)
	{
		return;
	}
	FAshfallBleed& Bleed = Bleeds.AddDefaulted_GetRef();
	Bleed.Source = Source;
	Bleed.Bone = Bone;
	Bleed.Offset = Source->GetSocketTransform(Bone).InverseTransformPosition(Location);
	Bleed.Duration = Duration;
}

void AAshfallBloodFX::Pool(USceneComponent* Source, FName Bone, float Delay, float Size)
{
	if (!Source)
	{
		return;
	}
	FAshfallBleed& Bleed = Bleeds.AddDefaulted_GetRef();
	Bleed.Source = Source;
	Bleed.Bone = Bone;
	Bleed.Delay = Delay;
	Bleed.Duration = 9.f;
	Bleed.Size = Size;
	Bleed.bPool = true;
}

void AAshfallBloodFX::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// ---- droplets
	bool bAny = false;
	for (int32 i = 0; i < Droplets.Num(); ++i)
	{
		FAshfallDroplet& Drop = Droplets[i];
		if (!Drop.bAlive)
		{
			Transforms[i].SetScale3D(FVector::ZeroVector);
			continue;
		}
		bAny = true;
		Drop.Age += DeltaSeconds;
		Drop.Velocity.Z -= 980.f * DeltaSeconds;
		const FVector Next = Drop.Location + Drop.Velocity * DeltaSeconds;
		FHitResult Hit;
		if (TraceWorld(Hit, Drop.Location, Next))
		{
			// not every drop leaves a mark, bigger ones do
			if (Drop.Size > 1.4f || FMath::FRand() < 0.3f)
			{
				Splat(Hit.ImpactPoint, Hit.ImpactNormal, Drop.Size * FMath::FRandRange(2.6f, 5.5f), RandomSplat());
			}
			Drop.bAlive = false;
			Transforms[i].SetScale3D(FVector::ZeroVector);
			continue;
		}
		Drop.Location = Next;
		Drop.bAlive = Drop.Age < DropletLife;
		// stretched along the flight path
		const float Stretch = FMath::Clamp(Drop.Velocity.Size() / 160.f, 1.f, 3.5f);
		Transforms[i] = FTransform(FRotationMatrix::MakeFromX(Drop.Velocity.GetSafeNormal()).ToQuat(), Drop.Location,
			FVector(Drop.Size * Stretch, Drop.Size, Drop.Size) / 100.f);
	}
	if ((bAny || bDirty) && Transforms.Num())
	{
		Drops->BatchUpdateInstancesTransforms(0, Transforms, true, true, true);
	}
	bDirty = bAny;

	// ---- mist
	FVector CameraLocation = FVector::ZeroVector;
	FRotator CameraRotation = FRotator::ZeroRotator;
	if (const APlayerController* Controller = GetWorld()->GetFirstPlayerController())
	{
		Controller->GetPlayerViewPoint(CameraLocation, CameraRotation);
	}
	for (int32 i = Mists.Num() - 1; i >= 0; --i)
	{
		FAshfallMist& Mist = Mists[i];
		Mist.Age += DeltaSeconds;
		if (!Mist.Mesh || Mist.Age >= Mist.Life)
		{
			if (Mist.Mesh)
			{
				Mist.Mesh->DestroyComponent();
			}
			Mists.RemoveAtSwap(i);
			continue;
		}
		const float Alpha = Mist.Age / Mist.Life;
		Mist.Velocity *= FMath::Exp(-5.f * DeltaSeconds);
		const FVector Location = Mist.Mesh->GetComponentLocation() + Mist.Velocity * DeltaSeconds;
		const FQuat Face = FRotationMatrix::MakeFromZ(CameraLocation - Location).ToQuat();
		Mist.Mesh->SetWorldTransform(FTransform(Face * FQuat(FVector::UpVector, FMath::DegreesToRadians(Mist.Roll)),
			Location, FVector(FMath::Lerp(Mist.StartSize, Mist.EndSize, FMath::Sqrt(Alpha)) / 100.f)));
		if (Mist.Material)
		{
			Mist.Material->SetScalarParameterValue(TEXT("Opacity"), 0.95f * (1.f - Alpha));
		}
	}

	// ---- dripping wounds and pools
	for (int32 i = Bleeds.Num() - 1; i >= 0; --i)
	{
		FAshfallBleed& Bleed = Bleeds[i];
		Bleed.Age += DeltaSeconds;
		const float Time = Bleed.Age - Bleed.Delay;
		if (Time < 0.f)
		{
			continue;
		}
		if (Time > Bleed.Duration || (!Bleed.Pool && !IsValid(Bleed.Source)))
		{
			Bleeds.RemoveAtSwap(i);
			continue;
		}
		if (!Bleed.bPool)
		{
			Bleed.Next -= DeltaSeconds;
			if (Bleed.Next <= 0.f)
			{
				Bleed.Next = FMath::FRandRange(0.03f, 0.1f) * (1.f + Time);
				Emit(Bleed.Source->GetSocketTransform(Bleed.Bone).TransformPosition(Bleed.Offset),
					FVector(FMath::FRandRange(-25.f, 25.f), FMath::FRandRange(-25.f, 25.f), FMath::FRandRange(-40.f, 40.f)),
					FMath::FRandRange(1.f, 2.2f));
			}
			continue;
		}
		if (!Bleed.Pool)
		{
			const FVector From = Bleed.Source->GetSocketLocation(Bleed.Bone) + FVector(0.f, 0.f, 20.f);
			FHitResult Floor;
			if (!TraceWorld(Floor, From, From - FVector(0.f, 0.f, 200.f)))
			{
				Bleeds.RemoveAtSwap(i);
				continue;
			}
			Bleed.Pool = Splat(Floor.ImpactPoint, Floor.ImpactNormal, 8.f, PoolMaterial);
			if (!Bleed.Pool)
			{
				Bleeds.RemoveAtSwap(i);
				continue;
			}
		}
		const float Grown = FMath::Lerp(8.f, Bleed.Size, FMath::InterpEaseOut(0.f, 1.f, Time / Bleed.Duration, 2.2f));
		Bleed.Pool->DecalSize = FVector(6.f, Grown, Grown);
		Bleed.Pool->MarkRenderStateDirty();
	}
}
