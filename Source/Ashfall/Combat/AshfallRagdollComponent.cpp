#include "Combat/AshfallRagdollComponent.h"

#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

UAshfallRagdollComponent::UAshfallRagdollComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UAshfallRagdollComponent::BeginPlay()
{
	Super::BeginPlay();
	if (UAshfallHealthComponent* Health = GetOwner()->FindComponentByClass<UAshfallHealthComponent>())
	{
		Health->OnDeath.AddUniqueDynamic(this, &UAshfallRagdollComponent::HandleDeath);
	}
}

void UAshfallRagdollComponent::HandleDeath(const FAshfallDamageInfo& Info)
{
	StartRagdoll(Info);
}

void UAshfallRagdollComponent::StartRagdoll(const FAshfallDamageInfo& Info)
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character || !Character->GetMesh())
	{
		return;
	}
	const FVector Velocity = Character->GetVelocity();
	if (APlayerController* Controller = Cast<APlayerController>(Character->GetController()))
	{
		Character->DisableInput(Controller);
	}
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	Movement->SetComponentTickEnabled(false);
	Character->GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	USkeletalMeshComponent* Mesh = Character->GetMesh();
	Mesh->SetCollisionProfileName(TEXT("Ragdoll"));
	Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);   // the body can still be shot
	Mesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Mesh->SetAllBodiesSimulatePhysics(true);
	Mesh->SetSimulatePhysics(true);
	Mesh->WakeAllRigidBodies();
	Mesh->bBlendPhysics = true;
	Mesh->SetAllPhysicsLinearVelocity(Velocity);

	FVector Flat = Info.Direction.GetSafeNormal2D();
	if (Flat.IsNearlyZero())
	{
		Flat = -Character->GetActorForwardVector();
	}
	const float Twist = FMath::FRandRange(-0.45f, 0.45f);
	Flat = Flat.RotateAngleAxisRad(Twist, FVector::UpVector);
	for (const TCHAR* Name : { TEXT("spine_03"), TEXT("spine_05"), TEXT("head") })
	{
		Mesh->SetPhysicsLinearVelocity(Flat * KnockSpeed + FVector(0.f, 0.f, 40.f), true, Name);
	}
	// the legs are swept the other way
	for (const TCHAR* Name : { TEXT("calf_l"), TEXT("calf_r") })
	{
		Mesh->SetPhysicsLinearVelocity(-Flat * KnockSpeed * 0.35f, true, Name);
	}

	const FName Bone = Info.bPoint && Mesh->GetBoneIndex(Info.Bone) != INDEX_NONE ? Info.Bone : FName(TEXT("spine_03"));
	const FVector Push = (Info.Direction + FVector(0.f, 0.f, 0.15f)).GetSafeNormal() * HitImpulse;
	Mesh->AddImpulse(Push, Bone, false);

	if (CorpseLifeSpan > 0.f && Character->HasAuthority())   // the server removes the corpse, clients follow
	{
		Character->SetLifeSpan(CorpseLifeSpan);
	}
}
