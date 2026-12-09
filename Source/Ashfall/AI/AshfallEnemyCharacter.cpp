#include "AI/AshfallEnemyCharacter.h"
#include "AI/AshfallEnemyController.h"
#include "AI/AshfallEnemyDefinition.h"

#include "Combat/AshfallWeaponComponent.h"
#include "Combat/AshfallWeaponDefinition.h"
#include "Components/CapsuleComponent.h"
#include "AI/AshfallBarkComponent.h"
#include "Combat/AshfallBloodComponent.h"
#include "Combat/AshfallBodyLanguageComponent.h"
#include "Player/AshfallFootstepComponent.h"
#include "Combat/AshfallHealthComponent.h"
#include "Combat/AshfallRagdollComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Inventory/AshfallLootComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/ConstructorHelpers.h"

AAshfallEnemyCharacter::AAshfallEnemyCharacter()
{
	GetCapsuleComponent()->InitCapsuleSize(35.f, 90.f);

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Body(
		TEXT("/Game/Ashfall/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	GetMesh()->SetSkeletalMeshAsset(Body.Object);
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -89.f), FRotator(0.f, -90.f, 0.f));
	GetMesh()->SetHiddenInGame(true);

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->NavAgentProps.bCanCrouch = true;
	Movement->SetCrouchedHalfHeight(62.f);
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.f, 500.f, 0.f);
	Movement->MaxWalkSpeed = 150.f;
	Movement->MaxWalkSpeedCrouched = 160.f;
	Movement->MaxAcceleration = 1200.f;
	Movement->bUseRVOAvoidance = true;
	Movement->AvoidanceConsiderationRadius = 150.f;
	bUseControllerRotationYaw = false;

	Health = CreateDefaultSubobject<UAshfallHealthComponent>(TEXT("Health"));
	Health->Team = 1;
	Ragdoll = CreateDefaultSubobject<UAshfallRagdollComponent>(TEXT("Ragdoll"));
	Blood = CreateDefaultSubobject<UAshfallBloodComponent>(TEXT("Blood"));
	Weapons = CreateDefaultSubobject<UAshfallWeaponComponent>(TEXT("Weapons"));
	Footsteps = CreateDefaultSubobject<UAshfallFootstepComponent>(TEXT("Footsteps"));
	BodyLanguage = CreateDefaultSubobject<UAshfallBodyLanguageComponent>(TEXT("BodyLanguage"));
	Voice = CreateDefaultSubobject<UAshfallBarkComponent>(TEXT("Voice"));
	Loot = CreateDefaultSubobject<UAshfallLootComponent>(TEXT("Loot"));

	AIControllerClass = AAshfallEnemyController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
}

void AAshfallEnemyCharacter::BuildBody()
{
	for (UStaticMeshComponent* Part : BodyParts)
	{
		if (Part)
		{
			Part->DestroyComponent();
		}
	}
	BodyParts.Reset();
	if (!Definition)
	{
		return;
	}
	for (const FAshfallBodyPart& Entry : Definition->Parts)
	{
		if (!Entry.Mesh)
		{
			continue;
		}
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		Part->SetStaticMesh(Entry.Mesh);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetupAttachment(GetMesh(), Entry.Socket);
		Part->RegisterComponent();
		BodyParts.Add(Part);
	}
}

void AAshfallEnemyCharacter::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildBody();
}

void AAshfallEnemyCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (!Definition || !GetWorld() || !GetWorld()->IsGameWorld())
	{
		return;
	}
	if (BodyParts.IsEmpty())
	{
		BuildBody();   // placed actors do not run the construction script again when the game loads them
	}
	Health->MaxHealth = Definition->MaxHealth;
	Weapons->Loadout = { Definition->Weapon };
	Weapons->DamageScale = Definition->DamageScale;
	Weapons->SpreadScale = Definition->SpreadScale;
	Weapons->bInfiniteReserve = true;
	Loot->LootName = Definition->DisplayName;
	Loot->WeaponItem = Definition->WeaponItem;
	Loot->Table = Definition->Loot;
}
