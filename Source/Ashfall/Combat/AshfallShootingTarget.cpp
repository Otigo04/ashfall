#include "Combat/AshfallShootingTarget.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AAshfallShootingTarget::AAshfallShootingTarget()
{
	PrimaryActorTick.bCanEverTick = true;
	SetCanBeDamaged(true);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	auto Make = [this](const TCHAR* Name, UStaticMesh* Mesh, USceneComponent* Parent, const FVector& Location,
		const FRotator& Rotation, const FVector& Scale)
	{
		UStaticMeshComponent* Component = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Component->SetupAttachment(Parent);
		Component->SetStaticMesh(Mesh);
		Component->SetRelativeLocationAndRotation(Location, Rotation);
		Component->SetRelativeScale3D(Scale);
		Component->SetCollisionProfileName(TEXT("BlockAll"));
		return Component;
	};

	Base = Make(TEXT("Base"), Cube.Object, Root, FVector(0, 0, 3), FRotator::ZeroRotator, FVector(0.45, 0.55, 0.06));
	Post = Make(TEXT("Post"), Cylinder.Object, Root, FVector(0, 0, 55), FRotator::ZeroRotator, FVector(0.06, 0.06, 1.0));
	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
	Hinge->SetupAttachment(Root);
	Hinge->SetRelativeLocation(FVector(0, 0, 106));
	// the face looks down +X
	const FRotator Face(90.f, 0.f, 0.f);
	Plate = Make(TEXT("Plate"), Cylinder.Object, Hinge, FVector(0, 0, 28), Face, FVector(0.56, 0.56, 0.035));
	Ring = Make(TEXT("Ring"), Cylinder.Object, Hinge, FVector(1.9, 0, 28), Face, FVector(0.36, 0.36, 0.006));
	Center = Make(TEXT("Center"), Cylinder.Object, Hinge, FVector(2.4, 0, 28), Face, FVector(0.15, 0.15, 0.006));
	Ring->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Center->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AAshfallShootingTarget::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	auto Paint = [](UStaticMeshComponent* Component, const TCHAR* Path)
	{
		if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn))
		{
			Component->SetMaterial(0, Material);
		}
	};
	const TCHAR* Steel = TEXT("/Game/Ashfall/Weapons/Shared/MI_Target_Steel.MI_Target_Steel");
	Paint(Base, Steel);
	Paint(Post, Steel);
	Paint(Plate, TEXT("/Game/Ashfall/Weapons/Shared/MI_Target_White.MI_Target_White"));
	Paint(Ring, TEXT("/Game/Ashfall/Weapons/Shared/MI_Target_Orange.MI_Target_Orange"));
	Paint(Center, TEXT("/Game/Ashfall/Weapons/Shared/MI_Target_Red.MI_Target_Red"));
}

float AAshfallShootingTarget::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);
	if (DownTime >= 0.f)
	{
		return 0.f;
	}
	++Hits;
	Damage += DamageAmount;

	float Side = 1.f;
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent& Point = static_cast<const FPointDamageEvent&>(DamageEvent);
		Side = FVector::DotProduct(Point.ShotDirection, GetActorForwardVector()) <= 0.f ? 1.f : -1.f;
	}
	Velocity += 190.f * Side;
	if (Damage >= Health)
	{
		DownTime = 0.f;
		Velocity += 260.f * Side;
	}
	return DamageAmount;
}

void AAshfallShootingTarget::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Step = FMath::Min(DeltaSeconds, 1.f / 30.f);
	float Rest = 0.f;
	if (DownTime >= 0.f)
	{
		DownTime += DeltaSeconds;
		Rest = Angle >= 0.f ? 85.f : -85.f;
		if (DownTime > ResetDelay)
		{
			DownTime = -1.f;
			Damage = 0.f;
			Rest = 0.f;
		}
	}
	Velocity += ((Rest - Angle) * 110.f - Velocity * 5.5f) * Step;
	Angle = FMath::Clamp(Angle + Velocity * Step, -88.f, 88.f);
	// positive angle tips the top away from the shooter (towards -X)
	Hinge->SetRelativeRotation(FRotator(Angle, 0.f, 0.f));
}
