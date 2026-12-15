#include "Combat/AshfallHealthComponent.h"

#include "Combat/AshfallCombatSettings.h"
#include "Core/AshfallLog.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"

UAshfallHealthComponent::UAshfallHealthComponent()
{
	// the tick only runs on the server while the health regenerates, see ApplyHealth / TickComponent
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
}

void UAshfallHealthComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UAshfallHealthComponent, Health);
	DOREPLIFETIME(UAshfallHealthComponent, bDowned);
}

void UAshfallHealthComponent::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth;   // clients start with the same value and get corrections by replication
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
	if (!GetOwner()->HasAuthority() || IsDead() || Health >= MaxHealth || RegenPerSecond <= 0.f)
	{
		SetComponentTickEnabled(false);   // nothing to regenerate; the next hit or SetRegen wakes it again
		return;
	}
	if (GetTimeSinceDamage() > RegenDelay)
	{
		ApplyHealth(Health + RegenPerSecond * DeltaTime);
	}
}

float UAshfallHealthComponent::GetTimeSinceDamage() const
{
	const UWorld* World = GetWorld();
	return World ? static_cast<float>(World->GetTimeSeconds() - LastDamageTime) : 1000.f;
}

void UAshfallHealthComponent::NoteDamageTime()
{
	if (const UWorld* World = GetWorld())
	{
		LastDamageTime = World->GetTimeSeconds();
	}
}

void UAshfallHealthComponent::ApplyHealth(float NewHealth)
{
	NewHealth = FMath::Clamp(NewHealth, 0.f, MaxHealth);
	if (FMath::IsNearlyEqual(NewHealth, Health))
	{
		return;
	}
	const float Old = Health;
	Health = NewHealth;
	OnHealthChanged.Broadcast(Health, Old);
	if (RegenPerSecond > 0.f && !IsDead() && Health < MaxHealth)
	{
		SetComponentTickEnabled(true);
	}
}

void UAshfallHealthComponent::OnRep_Health(float OldHealth)
{
	if (Health < OldHealth)
	{
		NoteDamageTime();   // clients never see the damage event, only the new value
	}
	OnHealthChanged.Broadcast(Health, OldHealth);
}

void UAshfallHealthComponent::SetRegen(float PerSecond, float Delay)
{
	RegenPerSecond = PerSecond;
	RegenDelay = Delay;
	if (GetOwner()->HasAuthority() && RegenPerSecond > 0.f && !IsDead() && Health < MaxHealth)
	{
		SetComponentTickEnabled(true);
	}
}

void UAshfallHealthComponent::ResetToFull()
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	bDowned = false;
	LastDamageTime = NeverHit;
	ApplyHealth(MaxHealth);
}

void UAshfallHealthComponent::Heal(float Amount)
{
	if (GetOwner()->HasAuthority() && !IsDead() && !bDowned && Amount > 0.f)
	{
		ApplyHealth(Health + Amount);
	}
}

void UAshfallHealthComponent::RestoreHealth(float NewHealth)
{
	if (GetOwner()->HasAuthority() && !IsDead())
	{
		ApplyHealth(FMath::Clamp(NewHealth, 1.f, MaxHealth));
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
	return Component && !Component->IsDead() && !Component->IsDowned();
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

	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	const APawn* Attacker = InstigatedBy ? InstigatedBy->GetPawn() : nullptr;
	if (IsDead() || bDowned || bInvulnerable || Damage <= 0.f)
	{
		return;   // a downed player can only bleed out
	}
	if (Attacker && Attacker != DamagedActor && AreAllies(Attacker, DamagedActor))
	{
		const float Scale = bUsesFriendlyFireRules ? UAshfallCombatSettings::Get()->FriendlyFireScale : 0.f;
		if (Scale <= 0.f)
		{
			return;
		}
		Info.Amount *= Scale;
	}
	const FString Bone = Info.Bone.ToString();
	Info.bHeadshot = Info.bPoint && (Bone.StartsWith(TEXT("head")) || Bone.StartsWith(TEXT("neck")));
	if (Info.bHeadshot)
	{
		Info.Amount *= HeadshotMultiplier;
	}
	NoteDamageTime();
	if (Health - Info.Amount <= 0.f && CanGoDown.IsBound() && CanGoDown.Execute(Info))
	{
		bDowned = true;
		ApplyHealth(FMath::Clamp(UAshfallCombatSettings::Get()->DownedHealth, 1.f, MaxHealth));
		OnDamaged.Broadcast(Info);
		OnDowned.Broadcast(Info);
		return;
	}
	ApplyHealth(Health - Info.Amount);
	OnDamaged.Broadcast(Info);
	if (IsDead())
	{
		OnDeath.Broadcast(Info);
	}
}

void UAshfallHealthComponent::Kill()
{
	if (!GetOwner()->HasAuthority() || IsDead())
	{
		return;
	}
	bDowned = false;
	FAshfallDamageInfo Info;
	Info.Amount = Health;
	Info.Location = GetOwner()->GetActorLocation();
	ApplyHealth(0.f);
	OnDeath.Broadcast(Info);
}

void UAshfallHealthComponent::Revive(float HealthShare)
{
	if (!GetOwner()->HasAuthority() || IsDead() || !bDowned)
	{
		return;
	}
	bDowned = false;
	ApplyHealth(MaxHealth * FMath::Clamp(HealthShare, 0.01f, 1.f));
}

// ---------------------------------------------------------------- debug commands (not in shipping)

#if !UE_BUILD_SHIPPING
namespace
{
	APawn* FindPlayerPawn(const UWorld* World, const FString& NameOrIndex)
	{
		if (!World || !World->GetGameState())
		{
			return nullptr;
		}
		const TArray<TObjectPtr<APlayerState>>& Players = World->GetGameState()->PlayerArray;
		for (APlayerState* PS : Players)
		{
			if (PS && PS->GetPlayerName().Equals(NameOrIndex, ESearchCase::IgnoreCase))
			{
				return PS->GetPawn();
			}
		}
		if (NameOrIndex.IsNumeric() && Players.IsValidIndex(FCString::Atoi(*NameOrIndex)) && Players[FCString::Atoi(*NameOrIndex)])
		{
			return Players[FCString::Atoi(*NameOrIndex)]->GetPawn();
		}
		return nullptr;
	}
}

// Ashfall.DebugInvulnerable: no player takes damage any more (server only), for load tests.
static FAutoConsoleCommandWithWorld GDebugInvulnerable(
	TEXT("Ashfall.DebugInvulnerable"), TEXT("Server only: players take no more damage."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || !World->GetGameState())
		{
			return;
		}
		for (const APlayerState* PS : World->GetGameState()->PlayerArray)
		{
			const APawn* Body = PS ? PS->GetPawn() : nullptr;
			if (UAshfallHealthComponent* Health = Body ? Body->FindComponentByClass<UAshfallHealthComponent>() : nullptr)
			{
				Health->bInvulnerable = true;
			}
		}
	}));

// Ashfall.DebugDamage <Target> <Amount> [Attacker]   (server only; Attacker makes it a hit from that player, e.g. to try friendly fire)
static FAutoConsoleCommandWithWorldAndArgs GDebugDamage(
	TEXT("Ashfall.DebugDamage"),
	TEXT("Server only. Usage: Ashfall.DebugDamage <PlayerName|Index> <Amount> [AttackerPlayerName|Index]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 2)
		{
			UE_LOG(LogAshfall, Warning, TEXT("Usage (server only): Ashfall.DebugDamage <PlayerName|Index> <Amount> [AttackerPlayerName|Index]"));
			return;
		}
		APawn* Target = FindPlayerPawn(World, Args[0]);
		APawn* Attacker = Args.Num() > 2 ? FindPlayerPawn(World, Args[2]) : nullptr;
		if (!Target || (Args.Num() > 2 && !Attacker))
		{
			UE_LOG(LogAshfall, Warning, TEXT("Ashfall.DebugDamage: no such player with a pawn."));
			return;
		}
		UGameplayStatics::ApplyDamage(Target, FCString::Atof(*Args[1]), Attacker ? Attacker->GetController() : nullptr,
			Attacker ? Attacker : Target, UDamageType::StaticClass());
	}));
#endif
