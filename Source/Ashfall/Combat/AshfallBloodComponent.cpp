#include "Combat/AshfallBloodComponent.h"

#include "Combat/AshfallBloodFX.h"
#include "Components/DecalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Audio/AshfallAudioSubsystem.h"
#include "Sound/SoundBase.h"

UAshfallBloodComponent::UAshfallBloodComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UAshfallBloodComponent::BeginPlay()
{
	Super::BeginPlay();
	AActor* Owner = GetOwner();
	Owner->OnTakePointDamage.AddUniqueDynamic(this, &UAshfallBloodComponent::HandlePointDamage);
	if (UAshfallHealthComponent* Health = Owner->FindComponentByClass<UAshfallHealthComponent>())
	{
		Health->OnDeath.AddUniqueDynamic(this, &UAshfallBloodComponent::HandleDeath);
	}
	for (int32 i = 1; i <= 3; ++i)
	{
		const FString Path = FString::Printf(TEXT("/Game/Ashfall/Audio/SFX/Combat/SW_Flesh_%02d.SW_Flesh_%02d"), i, i);
		if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path, nullptr, LOAD_NoWarn))
		{
			Sounds.Add(Sound);
		}
	}
}

void UAshfallBloodComponent::AddWound(const FVector& Location, const FVector& Direction, bool bBig)
{
	AAshfallBloodFX* FX = AAshfallBloodFX::Get(GetWorld());
	if (!FX || Wounds.Num() >= MaxWounds)
	{
		return;
	}
	// stick the stain to the body part closest to the hit, so it moves with the limb
	TArray<UStaticMeshComponent*> Parts;
	GetOwner()->GetComponents(Parts);
	UStaticMeshComponent* Best = nullptr;
	float BestDistance = TNumericLimits<float>::Max();
	for (UStaticMeshComponent* Part : Parts)
	{
		if (!Part->IsVisible() || Part->bHiddenInGame || !Part->bReceivesDecals || !Part->GetStaticMesh())
		{
			continue;
		}
		const float Distance = FVector::DistSquared(Part->Bounds.GetBox().GetClosestPointTo(Location), Location)
			+ FVector::DistSquared(Part->Bounds.Origin, Location) * 0.1f;
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = Part;
		}
	}
	if (!Best)
	{
		return;
	}
	FRotator Rotation = Direction.Rotation();
	Rotation.Roll = FMath::FRandRange(0.f, 360.f);
	const float Size = bBig ? FMath::FRandRange(11.f, 15.f) : FMath::FRandRange(7.f, 11.f);
	if (UDecalComponent* Decal = UGameplayStatics::SpawnDecalAttached(FX->GetWoundMaterial(), FVector(16.f, Size, Size),
		Best, NAME_None, Location, Rotation, EAttachLocation::KeepWorldPosition, 0.f))
	{
		Decal->SetFadeScreenSize(0.0005f);
		Wounds.Add(Decal);
	}
}

void UAshfallBloodComponent::HandlePointDamage(AActor* DamagedActor, float Damage, AController* InstigatedBy,
	FVector HitLocation, UPrimitiveComponent*, FName BoneName, FVector ShotFromDirection, const UDamageType*, AActor*)
{
	const APawn* Attacker = InstigatedBy ? InstigatedBy->GetPawn() : nullptr;
	AAshfallBloodFX* FX = AAshfallBloodFX::Get(GetWorld());
	if (!FX || Damage <= 0.f || Amount <= 0.f || (Attacker && UAshfallHealthComponent::AreAllies(Attacker, DamagedActor)))
	{
		return;
	}
	const bool bHead = BoneName.ToString().StartsWith(TEXT("head")) || BoneName.ToString().StartsWith(TEXT("neck"));
	const FVector Direction = ShotFromDirection.GetSafeNormal();
	FX->Wound(HitLocation, Direction, Amount * (bHead ? 1.8f : 1.f));
	AddWound(HitLocation, Direction, bHead);
	AddWound(HitLocation + Direction * 14.f, -Direction, true);   // where it comes out

	const ACharacter* Character = Cast<ACharacter>(DamagedActor);
	if (Character && Character->GetMesh() && Character->GetMesh()->GetBoneIndex(BoneName) != INDEX_NONE)
	{
		FX->Drip(Character->GetMesh(), BoneName, HitLocation, DripTime);
	}
	if (Sounds.Num())
	{
		UAshfallAudioSubsystem::Play(this, Sounds[FMath::RandHelper(Sounds.Num())], HitLocation, EAshfallSoundCategory::Flesh,
			bHead ? 1.2f : 1.f, FMath::FRandRange(0.92f, 1.1f));
	}
}

void UAshfallBloodComponent::HandleDeath(const FAshfallDamageInfo&)
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	AAshfallBloodFX* FX = AAshfallBloodFX::Get(GetWorld());
	if (FX && Character && Amount > 0.f)
	{
		FX->Pool(Character->GetMesh(), TEXT("spine_03"), 1.3f, PoolSize * Amount);
		FX->Pool(Character->GetMesh(), TEXT("head"), 2.2f, PoolSize * 0.55f * Amount);
	}
}
