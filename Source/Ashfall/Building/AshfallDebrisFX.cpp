#include "Building/AshfallDebrisFX.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	/** Length of the shrinking at the end of a splinter's life (seconds). */
	constexpr float ShrinkSeconds = 0.8f;
	/** Speed under which a splinter that touches the floor stays there (cm/s). */
	constexpr float SettleSpeedCm = 60.f;
	/** After this many bounces it lies down whatever its speed. */
	constexpr int32 MaxBounces = 3;
}

AAshfallDebrisFX::AAshfallDebrisFX()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

AAshfallDebrisFX* AAshfallDebrisFX::Get(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return nullptr;
	}
	for (TActorIterator<AAshfallDebrisFX> It(World); It; ++It)
	{
		return *It;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	return World->SpawnActor<AAshfallDebrisFX>(Params);
}

void AAshfallDebrisFX::BeginPlay()
{
	Super::BeginPlay();
	Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"), nullptr, LOAD_NoWarn);
	Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Ashfall/Weapons/Shared/M_FX_Glow.M_FX_Glow"), nullptr, LOAD_NoWarn);
}

void AAshfallDebrisFX::Burst(const FVector& Point, const FVector& Normal, int32 Count, float SizeCm, const FLinearColor& Color)
{
	if (!Cube || Count <= 0)
	{
		return;
	}
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (Splinters.Num() >= MaxSplinters)
		{
			if (Splinters[0].Mesh)
			{
				Splinters[0].Mesh->DestroyComponent();
			}
			Splinters.RemoveAt(0, EAllowShrinking::No);
		}
		FAshfallSplinter Splinter;
		Splinter.Mesh = NewObject<UStaticMeshComponent>(this);
		Splinter.Mesh->SetStaticMesh(Cube);
		Splinter.Mesh->SetMobility(EComponentMobility::Movable);
		Splinter.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Splinter.Mesh->SetCastShadow(false);
		Splinter.Mesh->bReceivesDecals = false;
		Splinter.Mesh->RegisterComponent();
		if (Material)
		{
			if (UMaterialInstanceDynamic* Dynamic = Splinter.Mesh->CreateDynamicMaterialInstance(0, Material))
			{
				// a little variation, so the heap does not look cut from one board
				const float Shade = FMath::FRandRange(0.7f, 1.2f);
				Dynamic->SetVectorParameterValue(TEXT("Color"), FLinearColor(Color.R * Shade, Color.G * Shade, Color.B * Shade));
			}
		}
		// a thin strip: long, narrow, flat (the cube is 100 cm wide)
		const float Length = SizeCm * FMath::FRandRange(0.4f, 1.f);
		Splinter.Scale = FVector(Length, Length * FMath::FRandRange(0.08f, 0.2f), Length * FMath::FRandRange(0.03f, 0.08f)) / 100.f;
		Splinter.Rest = FMath::Max(Splinter.Scale.Z * 50.f, 0.5f);
		Splinter.Velocity = (Normal + FMath::VRand() * 0.9f).GetSafeNormal() * FMath::FRandRange(LaunchSpeedCmPerSecond.X, LaunchSpeedCmPerSecond.Y);
		Splinter.Spin = FRotator(FMath::FRandRange(-720.f, 720.f), FMath::FRandRange(-720.f, 720.f), FMath::FRandRange(-720.f, 720.f));
		Splinter.Life = FMath::FRandRange(LifeSeconds.X, LifeSeconds.Y);
		Splinter.Mesh->SetWorldTransform(FTransform(FMath::VRand().Rotation(), Point + FMath::VRand() * 3.f, Splinter.Scale));
		Splinters.Add(Splinter);
	}
	SetActorTickEnabled(true);
}

void AAshfallDebrisFX::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallDebris), false, this);
	for (int32 Index = Splinters.Num() - 1; Index >= 0; --Index)
	{
		FAshfallSplinter& Splinter = Splinters[Index];
		Splinter.Age += DeltaSeconds;
		if (!Splinter.Mesh || Splinter.Age >= Splinter.Life)
		{
			if (Splinter.Mesh)
			{
				Splinter.Mesh->DestroyComponent();
			}
			Splinters.RemoveAtSwap(Index);
			continue;
		}
		FVector Location = Splinter.Mesh->GetComponentLocation();
		FRotator Rotation = Splinter.Mesh->GetComponentRotation();
		if (!Splinter.bSettled)
		{
			Splinter.Velocity.Z -= GravityCmPerSecond2 * DeltaSeconds;
			FVector Next = Location + Splinter.Velocity * DeltaSeconds;
			Rotation += Splinter.Spin * DeltaSeconds;
			FHitResult Hit;
			if (GetWorld()->LineTraceSingleByChannel(Hit, Location, Next - FVector(0.f, 0.f, Splinter.Rest), ECC_Visibility, Params))
			{
				Next = Hit.ImpactPoint + Hit.ImpactNormal * Splinter.Rest;
				const float Into = FVector::DotProduct(Splinter.Velocity, Hit.ImpactNormal);
				Splinter.Velocity = (Splinter.Velocity - Hit.ImpactNormal * Into * 1.4f) * 0.5f;
				Splinter.Spin *= 0.5f;
				++Splinter.Bounces;
				if ((Splinter.Velocity.Size() < SettleSpeedCm || Splinter.Bounces >= MaxBounces) && Hit.ImpactNormal.Z > 0.6f)
				{
					Splinter.bSettled = true;
					Rotation = FRotator(0.f, Rotation.Yaw, 0.f);   // lies flat
					Next = Hit.ImpactPoint + FVector(0.f, 0.f, Splinter.Rest);
				}
			}
			Location = Next;
		}
		const float Remaining = Splinter.Life - Splinter.Age;
		const float Shrink = Remaining < ShrinkSeconds ? Remaining / ShrinkSeconds : 1.f;
		Splinter.Mesh->SetWorldTransform(FTransform(Rotation, Location, Splinter.Scale * Shrink));
	}
	if (Splinters.IsEmpty())
	{
		SetActorTickEnabled(false);
	}
}
