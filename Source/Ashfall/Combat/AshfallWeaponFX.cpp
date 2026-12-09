#include "Combat/AshfallWeaponFX.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Audio/AshfallAudioSubsystem.h"
#include "Sound/SoundBase.h"

namespace
{
	template <typename T>
	T* Load(const TCHAR* Path)
	{
		return LoadObject<T>(nullptr, Path, nullptr, LOAD_NoWarn);
	}
}

AAshfallWeaponFX::AAshfallWeaponFX()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AAshfallWeaponFX::BeginPlay()
{
	Super::BeginPlay();
	Plane = Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Plane.Plane"));
	Cube = Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Cube.Cube"));
	SmokeMaterial = Load<UMaterialInterface>(TEXT("/Game/Ashfall/Weapons/Shared/M_FX_Smoke.M_FX_Smoke"));
	GlowMaterial = Load<UMaterialInterface>(TEXT("/Game/Ashfall/Weapons/Shared/M_FX_Glow.M_FX_Glow"));
	HoleMaterial = Load<UMaterialInterface>(TEXT("/Game/Ashfall/Weapons/Shared/M_FX_BulletHole.M_FX_BulletHole"));
	for (int32 i = 1; i <= 3; ++i)
	{
		const FString Impact = FString::Printf(TEXT("/Game/Ashfall/Audio/SFX/Weapons/SW_Impact_%02d.SW_Impact_%02d"), i, i);
		if (USoundBase* Sound = Load<USoundBase>(*Impact)) { ImpactSounds.Add(Sound); }
	}
	// recorded casing drops, cut by SourceArt/Weapons/Sounds/cut_sounds.py
	for (int32 i = 1; i <= 6; ++i)
	{
		const FString Brass = FString::Printf(TEXT("/Game/Ashfall/Audio/SFX/Weapons/Recorded/SW_Casing_%02d.SW_Casing_%02d"), i, i);
		if (USoundBase* Sound = Load<USoundBase>(*Brass)) { CasingSounds.Add(Sound); }
	}
}

FAshfallParticle& AAshfallWeaponFX::Spawn(UStaticMesh* Mesh, const FTransform& At, UMaterialInterface* Material)
{
	FAshfallParticle Particle;
	Particle.Mesh = NewObject<UStaticMeshComponent>(this);
	Particle.Mesh->SetStaticMesh(Mesh);
	Particle.Mesh->SetMobility(EComponentMobility::Movable);
	Particle.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Particle.Mesh->bReceivesDecals = false;
	Particle.Mesh->RegisterComponent();
	Particle.Mesh->SetWorldTransform(At);
	if (Material)
	{
		Particle.Material = Particle.Mesh->CreateDynamicMaterialInstance(0, Material);
		Particle.Mesh->SetCastShadow(false);
	}
	Particle.StartScale = Particle.EndScale = At.GetScale3D();
	return Particles.Add_GetRef(Particle);
}

void AAshfallWeaponFX::Casing(UStaticMesh* Mesh, const FTransform& At, const FVector& Velocity)
{
	if (!Mesh)
	{
		return;
	}
	FAshfallParticle& P = Spawn(Mesh, At);
	P.Velocity = Velocity;
	P.Spin = FRotator(FMath::FRandRange(-900.f, 900.f), FMath::FRandRange(-700.f, 700.f), FMath::FRandRange(-900.f, 900.f));
	P.Gravity = 980.f;
	P.Life = 12.f;
	P.bBounce = true;
	P.Rest = 0.5f;
	P.BounceSound = CasingSounds.Num() ? CasingSounds[FMath::RandHelper(CasingSounds.Num())] : nullptr;
}

void AAshfallWeaponFX::Magazine(UStaticMesh* Mesh, const FTransform& At, const FVector& Velocity)
{
	if (!Mesh)
	{
		return;
	}
	FAshfallParticle& P = Spawn(Mesh, At);
	P.Velocity = Velocity;
	P.Spin = FRotator(FMath::FRandRange(-140.f, 140.f), FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-90.f, 90.f));
	P.Gravity = 980.f;
	P.Life = 20.f;
	P.bBounce = true;
	P.Rest = 1.6f;
}

void AAshfallWeaponFX::Smoke(const FVector& At, const FVector& Velocity, float StartSize, float EndSize, float Life,
	float Opacity)
{
	if (!SmokeMaterial)
	{
		return;
	}
	FAshfallParticle& P = Spawn(Plane, FTransform(FRotator::ZeroRotator, At, FVector(StartSize / 100.f)), SmokeMaterial);
	P.Velocity = Velocity;
	P.StartScale = FVector(StartSize / 100.f);
	P.EndScale = FVector(EndSize / 100.f);
	P.Life = Life;
	P.Drag = 3.5f;
	P.Gravity = -25.f;
	P.Opacity = Opacity;
	P.Roll = FMath::FRandRange(0.f, 360.f);
	P.bFaceCamera = true;
	if (P.Material)
	{
		P.Material->SetScalarParameterValue(TEXT("Seed"), FMath::FRandRange(0.f, 50.f));
		P.Material->SetScalarParameterValue(TEXT("Opacity"), Opacity);
	}
}

void AAshfallWeaponFX::Tracer(const FVector& From, const FVector& To)
{
	const float Distance = FVector::Dist(From, To);
	if (!GlowMaterial || Distance < 250.f)
	{
		return;
	}
	const FVector Direction = (To - From) / Distance;
	const float Length = 140.f;
	FAshfallParticle& P = Spawn(Cube, FTransform(Direction.Rotation(), From + Direction * (Length * 0.6f),
		FVector(Length / 100.f, 0.007f, 0.007f)), GlowMaterial);
	P.Velocity = Direction * 26000.f;
	P.Travel = Distance - Length;
	P.Life = 1.f;
	P.bTracer = true;
	if (P.Material)
	{
		P.Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(18.f, 9.f, 2.5f));
	}
}

void AAshfallWeaponFX::Impact(const FHitResult& Hit, bool bDecal)
{
	const FVector Normal = Hit.ImpactNormal;
	const FVector Point = Hit.ImpactPoint;

	if (bDecal && HoleMaterial && Hit.GetComponent())
	{
		FRotator Rotation = (-Normal).Rotation();
		Rotation.Roll = FMath::FRandRange(0.f, 360.f);
		const float Size = FMath::FRandRange(3.6f, 4.6f);
		if (UDecalComponent* Decal = UGameplayStatics::SpawnDecalAttached(HoleMaterial, FVector(4.f, Size, Size),
			Hit.GetComponent(), NAME_None, Point, Rotation, EAttachLocation::KeepWorldPosition, 45.f))
		{
			Decal->SetFadeScreenSize(0.0005f);
			Decal->SetFadeOut(35.f, 10.f, false);
		}
	}

	for (int32 i = 0; i < 5; ++i)
	{
		Smoke(Point + Normal * (3.f + i * 2.5f), Normal * FMath::FRandRange(60.f, 240.f) + FMath::VRand() * 45.f,
			6.f, FMath::FRandRange(32.f, 60.f), FMath::FRandRange(0.45f, 1.0f), 0.65f);
	}
	if (GlowMaterial)
	{
		const int32 Sparks = FMath::RandRange(9, 15);
		for (int32 i = 0; i < Sparks; ++i)
		{
			const FVector Velocity = (Normal + FMath::VRand() * 0.8f).GetSafeNormal() * FMath::FRandRange(150.f, 620.f);
			FAshfallParticle& P = Spawn(Cube, FTransform(Velocity.Rotation(), Point + Normal,
				FVector(0.06f, 0.005f, 0.005f)), GlowMaterial);
			P.Velocity = Velocity;
			P.Gravity = 980.f;
			P.Life = FMath::FRandRange(0.15f, 0.45f);
			P.EndScale = FVector(0.004f, 0.0015f, 0.0015f);
			P.bAlignToVelocity = true;
			if (P.Material)
			{
				P.Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(30.f, 12.f, 2.f));
			}
		}
		// debris chips
		for (int32 i = 0; i < 5; ++i)
		{
			FAshfallParticle& P = Spawn(Cube, FTransform(FMath::VRand().Rotation(), Point + Normal * 2.f,
				FVector(FMath::FRandRange(0.006f, 0.014f))), GlowMaterial);
			P.Velocity = (Normal + FMath::VRand() * 0.7f).GetSafeNormal() * FMath::FRandRange(90.f, 300.f);
			P.Gravity = 980.f;
			P.Life = FMath::FRandRange(0.35f, 0.7f);
			P.bBounce = true;
			P.Rest = 0.4f;
			if (P.Material)
			{
				P.Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.06f, 0.05f, 0.04f));
			}
		}
	}
	if (ImpactSounds.Num())
	{
		UAshfallAudioSubsystem::Play(this, ImpactSounds[FMath::RandHelper(ImpactSounds.Num())], Point,
			EAshfallSoundCategory::Impact, 1.f, FMath::FRandRange(0.9f, 1.12f));
	}
}

void AAshfallWeaponFX::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	FVector CameraLocation = FVector::ZeroVector;
	FRotator CameraRotation = FRotator::ZeroRotator;
	if (const APlayerController* Controller = GetWorld()->GetFirstPlayerController())
	{
		Controller->GetPlayerViewPoint(CameraLocation, CameraRotation);
	}

	for (int32 i = Particles.Num() - 1; i >= 0; --i)
	{
		FAshfallParticle& P = Particles[i];
		P.Age += DeltaSeconds;
		if (!P.Mesh || P.Age >= P.Life || (P.bTracer && P.Travel <= 0.f))
		{
			if (P.Mesh)
			{
				P.Mesh->DestroyComponent();
			}
			Particles.RemoveAtSwap(i);
			continue;
		}
		const float Alpha = P.Age / P.Life;

		FVector Location = P.Mesh->GetComponentLocation();
		FRotator Rotation = P.Mesh->GetComponentRotation();
		if (!P.bSettled)
		{
			P.Velocity.Z -= P.Gravity * DeltaSeconds;
			P.Velocity *= FMath::Exp(-P.Drag * DeltaSeconds);
			FVector Next = Location + P.Velocity * DeltaSeconds;
			if (P.bTracer)
			{
				P.Travel -= (P.Velocity * DeltaSeconds).Size();
			}
			Rotation += P.Spin * DeltaSeconds;

			if (P.bBounce)
			{
				FHitResult Hit;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallWeaponFX), false, this);
				Params.AddIgnoredActor(GetOwner());
				if (GetWorld()->LineTraceSingleByChannel(Hit, Location, Next - FVector(0.f, 0.f, P.Rest),
					ECC_Visibility, Params))
				{
					Next = Hit.ImpactPoint + Hit.ImpactNormal * P.Rest;
					const float Into = FVector::DotProduct(P.Velocity, Hit.ImpactNormal);
					P.Velocity = (P.Velocity - Hit.ImpactNormal * Into * 1.45f) * 0.55f;
					P.Spin *= 0.55f;
					if (P.BounceSound && Into < -60.f)
					{
						UAshfallAudioSubsystem::Play(this, P.BounceSound, Next, EAshfallSoundCategory::Casing, 1.f,
							FMath::FRandRange(0.9f, 1.15f));
						P.BounceSound = nullptr;
					}
					if (P.Velocity.Size() < 45.f && Hit.ImpactNormal.Z > 0.6f)
					{
						P.bSettled = true;
						Rotation = FRotator(0.f, Rotation.Yaw, 0.f);
					}
				}
			}
			Location = Next;
		}

		if (P.bAlignToVelocity)
		{
			Rotation = P.Velocity.Rotation();
		}
		if (P.bFaceCamera)
		{
			const FQuat Face = FRotationMatrix::MakeFromZ(CameraLocation - Location).ToQuat();
			Rotation = (Face * FQuat(FVector::UpVector, FMath::DegreesToRadians(P.Roll))).Rotator();
			if (P.Material)
			{
				P.Material->SetScalarParameterValue(TEXT("Opacity"), P.Opacity * FMath::Square(1.f - Alpha));
			}
		}
		const FVector Scale = FMath::Lerp(P.StartScale, P.EndScale, FMath::Sqrt(Alpha));
		P.Mesh->SetWorldTransform(FTransform(Rotation, Location, Scale));
	}
}
