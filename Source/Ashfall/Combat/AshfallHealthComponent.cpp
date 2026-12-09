#include "Combat/AshfallHealthComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "Net/UnrealNetwork.h"

UAshfallHealthComponent::UAshfallHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

void UAshfallHealthComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UAshfallHealthComponent, Health);
}

void UAshfallHealthComponent::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth;
	AActor* Owner = GetOwner();
	Owner->OnTakePointDamage.AddUniqueDynamic(this, &UAshfallHealthComponent::HandlePointDamage);
	Owner->OnTakeAnyDamage.AddUniqueDynamic(this, &UAshfallHealthComponent::HandleAnyDamage);

	// bullets are traced against the body, not the capsule, so hits have a bone (head, arm, leg)
	if (const ACharacter* Character = Cast<ACharacter>(Owner))
	{
		if (USkeletalMeshComponent* Mesh = Character->GetMesh())
		{
			if (Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
			{
				Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			}
			Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
			Mesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
			Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		}
	}
}

void UAshfallHealthComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	SinceDamage += DeltaTime;
	if (!IsDead() && RegenPerSecond > 0.f && SinceDamage > RegenDelay && GetOwner()->HasAuthority())
	{
		Health = FMath::Min(MaxHealth, Health + RegenPerSecond * DeltaTime);
	}
}

void UAshfallHealthComponent::Heal(float Amount)
{
	if (!IsDead() && Amount > 0.f)
	{
		Health = FMath::Min(MaxHealth, Health + Amount);
	}
}

bool UAshfallHealthComponent::AreAllies(const AActor* A, const AActor* B)
{
	const UAshfallHealthComponent* First = A ? A->FindComponentByClass<UAshfallHealthComponent>() : nullptr;
	const UAshfallHealthComponent* Second = B ? B->FindComponentByClass<UAshfallHealthComponent>() : nullptr;
	return First && Second && First->Team == Second->Team;
}

bool UAshfallHealthComponent::IsAliveActor(const AActor* Actor)
{
	const UAshfallHealthComponent* Component = Actor ? Actor->FindComponentByClass<UAshfallHealthComponent>() : nullptr;
	return Component && !Component->IsDead();
}

void UAshfallHealthComponent::HandlePointDamage(AActor*, float Damage, AController* InstigatedBy, FVector HitLocation,
	UPrimitiveComponent*, FName BoneName, FVector ShotFromDirection, const UDamageType*, AActor* DamageCauser)
{
	// the engine calls this first and HandleAnyDamage right after for the same hit
	Pending = FAshfallDamageInfo();
	Pending.Amount = Damage;
	Pending.Location = HitLocation;
	Pending.Direction = ShotFromDirection.GetSafeNormal();
	Pending.Bone = BoneName;
	Pending.Instigator = InstigatedBy;
	Pending.Causer = DamageCauser;
	Pending.bPoint = true;
	bHasPending = true;
}

void UAshfallHealthComponent::HandleAnyDamage(AActor* DamagedActor, float Damage, const UDamageType*,
	AController* InstigatedBy, AActor* DamageCauser)
{
	FAshfallDamageInfo Info;
	if (bHasPending)
	{
		Info = Pending;
		bHasPending = false;
	}
	else
	{
		Info.Location = DamagedActor->GetActorLocation();
		Info.Direction = DamageCauser ? (DamagedActor->GetActorLocation() - DamageCauser->GetActorLocation()).GetSafeNormal()
			: -DamagedActor->GetActorForwardVector();
		Info.Instigator = InstigatedBy;
		Info.Causer = DamageCauser;
	}
	Info.Amount = Damage;

	const APawn* Attacker = InstigatedBy ? InstigatedBy->GetPawn() : nullptr;
	if (IsDead() || bInvulnerable || Damage <= 0.f || (Attacker && Attacker != DamagedActor && AreAllies(Attacker, DamagedActor)))
	{
		return;
	}
	const FString Bone = Info.Bone.ToString();
	Info.bHeadshot = Info.bPoint && (Bone.StartsWith(TEXT("head")) || Bone.StartsWith(TEXT("neck")));
	if (Info.bHeadshot)
	{
		Info.Amount *= HeadshotMultiplier;
	}
	Health = FMath::Max(0.f, Health - Info.Amount);
	SinceDamage = 0.f;
	OnDamaged.Broadcast(Info);
	if (IsDead())
	{
		OnDeath.Broadcast(Info);
	}
}
