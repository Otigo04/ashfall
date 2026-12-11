#include "Combat/AshfallDownedComponent.h"

#include "Combat/AshfallCombatSettings.h"
#include "Combat/AshfallFirearmComponent.h"
#include "Combat/AshfallMeleeComponent.h"
#include "Core/AshfallCollision.h"
#include "Core/AshfallLog.h"
#include "Inventory/AshfallInventoryComponent.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Player/AshfallCharacter.h"
#include "Player/AshfallPlayerController.h"
#include "Player/AshfallPlayerState.h"

#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "HAL/IConsoleManager.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

UAshfallDownedComponent::UAshfallDownedComponent()
{
	PrimaryComponentTick.bCanEverTick = false;   // everything runs on timers and replicated end times
	SetIsReplicatedByDefault(true);
}

void UAshfallDownedComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UAshfallDownedComponent, bIsDowned);
	DOREPLIFETIME(UAshfallDownedComponent, BleedOutEndTime);
	DOREPLIFETIME(UAshfallDownedComponent, ReviveEndTime);
	DOREPLIFETIME(UAshfallDownedComponent, ReviveDuration);
	DOREPLIFETIME(UAshfallDownedComponent, Reviver);
}

void UAshfallDownedComponent::BeginPlay()
{
	Super::BeginPlay();
	Character = Cast<ACharacter>(GetOwner());
	Health = GetOwner() ? GetOwner()->FindComponentByClass<UAshfallHealthComponent>() : nullptr;
	if (!Character || !Health)
	{
		return;
	}
	// the box a helper aims at: only exists as a target while the player is down
	ReviveBox = NewObject<UBoxComponent>(Character, TEXT("AshfallReviveBox"));
	ReviveBox->SetupAttachment(Character->GetRootComponent());
	ReviveBox->SetBoxExtent(FVector(60.f, 60.f, 90.f));
	ReviveBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ReviveBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	ReviveBox->SetCollisionResponseToChannel(ASHFALL_TRACE_INTERACT, ECR_Block);
	ReviveBox->SetGenerateOverlapEvents(false);
	ReviveBox->SetCanEverAffectNavigation(false);
	ReviveBox->RegisterComponent();

	if (GetOwner()->HasAuthority())
	{
		Health->CanGoDown.BindUObject(this, &UAshfallDownedComponent::ShouldGoDown);
		Health->OnDowned.AddUniqueDynamic(this, &UAshfallDownedComponent::HandleDowned);
		Health->OnDeath.AddUniqueDynamic(this, &UAshfallDownedComponent::HandleDeath);
	}
}

void UAshfallDownedComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BleedTimer);
		World->GetTimerManager().ClearTimer(ReviveTimer);
	}
	if (Health && GetOwner() && GetOwner()->HasAuthority())
	{
		Health->CanGoDown.Unbind();
	}
	Super::EndPlay(Reason);
}

// ---------------------------------------------------------------------------------------------- reading

float UAshfallDownedComponent::ServerNow() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	return GameState ? GameState->GetServerWorldTimeSeconds() : (World ? World->GetTimeSeconds() : 0.f);
}

float UAshfallDownedComponent::GetBleedOutRemaining() const
{
	return bIsDowned ? FMath::Max(0.f, BleedOutEndTime - ServerNow()) : 0.f;
}

float UAshfallDownedComponent::GetReviveProgress() const
{
	if (!bIsDowned || !Reviver || ReviveDuration <= 0.f)
	{
		return -1.f;
	}
	return FMath::Clamp(1.f - (ReviveEndTime - ServerNow()) / ReviveDuration, 0.f, 1.f);
}

// ---------------------------------------------------------------------------------------------- server: going down and dying

bool UAshfallDownedComponent::AnotherPlayerIsUp() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	const APlayerState* Own = Character ? Character->GetPlayerState() : nullptr;
	if (!GameState)
	{
		return false;
	}
	for (const APlayerState* Other : GameState->PlayerArray)
	{
		const AAshfallPlayerState* Mate = Cast<AAshfallPlayerState>(Other);
		if (Mate && Mate != Own && Mate->IsAlive() && UAshfallHealthComponent::IsAliveActor(Mate->GetPawn()))
		{
			return true;
		}
	}
	return false;
}

bool UAshfallDownedComponent::ShouldGoDown(const FAshfallDamageInfo&) const
{
	const AAshfallPlayerState* PS = Character ? Character->GetPlayerState<AAshfallPlayerState>() : nullptr;
	return UAshfallCombatSettings::Get()->bAllowDowned && (!PS || PS->IsAlive()) && AnotherPlayerIsUp();
}

void UAshfallDownedComponent::HandleDowned(const FAshfallDamageInfo&)
{
	if (!Character || !GetWorld())
	{
		return;
	}
	const UAshfallCombatSettings* Settings = UAshfallCombatSettings::Get();
	bIsDowned = true;
	BleedOutEndTime = ServerNow() + Settings->BleedOutSeconds;
	ReviveEndTime = 0.f;
	Reviver = nullptr;
	if (AAshfallPlayerState* PS = Character->GetPlayerState<AAshfallPlayerState>())
	{
		PS->SetLifeState(EAshfallLifeState::Downed);
	}
	if (UAshfallFirearmComponent* Firearm = Character->FindComponentByClass<UAshfallFirearmComponent>())
	{
		Firearm->ForceHolster();
	}
	if (UAshfallMeleeComponent* Melee = Character->FindComponentByClass<UAshfallMeleeComponent>())
	{
		Melee->CancelSwing();
	}
	if (AAshfallPlayerController* PC = Cast<AAshfallPlayerController>(Character->GetController()))
	{
		PC->Client_CloseInventoryScreen();
	}
	ApplyDownedEffects();
	GetWorld()->GetTimerManager().SetTimer(BleedTimer, this, &UAshfallDownedComponent::ServerBleedOut, FMath::Max(1.f, Settings->BleedOutSeconds), false);
	UE_LOG(LogAshfall, Log, TEXT("'%s' is down, bleeds out in %.0f s."), *GetNameSafe(GetOwner()), Settings->BleedOutSeconds);
}

void UAshfallDownedComponent::ServerBleedOut()
{
	UE_LOG(LogAshfall, Log, TEXT("'%s' bled out."), *GetNameSafe(GetOwner()));
	if (Health)
	{
		Health->Kill();
	}
}

void UAshfallDownedComponent::ServerForceDeath()
{
	if (bIsDowned && Health)
	{
		Health->Kill();
	}
}

void UAshfallDownedComponent::HandleDeath(const FAshfallDamageInfo&)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BleedTimer);
	}
	ServerAbortRevive();
	bIsDowned = false;
	BleedOutEndTime = 0.f;
	ApplyDownedEffects();
}

// ---------------------------------------------------------------------------------------------- server: revive

bool UAshfallDownedComponent::TakeMedicalItem(AAshfallCharacter* Helper, bool bConsume) const
{
	UAshfallInventoryComponent* Bag = Helper ? Helper->FindComponentByClass<UAshfallInventoryComponent>() : nullptr;
	static const FGameplayTag Medical = FGameplayTag::RequestGameplayTag(TEXT("Item.Consumable.Medical"), false);
	if (!Bag || !Medical.IsValid())
	{
		return false;
	}
	for (const FAshfallItemStack& Stack : Bag->GetItems())
	{
		if (Stack.IsValid() && Stack.Item->ItemTags.HasTag(Medical))
		{
			return !bConsume || Bag->Consume(Stack.Id, 1);
		}
	}
	return false;
}

bool UAshfallDownedComponent::ServerBeginRevive(AAshfallCharacter* Helper)
{
	const UAshfallCombatSettings* Settings = UAshfallCombatSettings::Get();
	if (!GetOwner()->HasAuthority() || !bIsDowned || !IsValid(Helper) || Helper == GetOwner() || Reviver || !GetWorld())
	{
		return false;
	}
	const AAshfallPlayerState* HelperState = Helper->GetPlayerState<AAshfallPlayerState>();
	if (!HelperState || !HelperState->IsAlive() || !UAshfallHealthComponent::IsAliveActor(Helper))
	{
		return false;
	}
	if (FVector::Dist(Helper->GetActorLocation(), GetOwner()->GetActorLocation()) > Settings->ReviveMaxDistanceCm + 50.f)
	{
		return false;
	}
	if (Settings->bReviveConsumesMedical && !TakeMedicalItem(Helper, false))
	{
		AAshfallPlayerController::SendNotice(Helper, NSLOCTEXT("Ashfall", "NeedMedical", "You need a bandage to revive"));
		return false;
	}
	const UAshfallHealthComponent* HelperHealth = Helper->FindComponentByClass<UAshfallHealthComponent>();
	ReviveHelper = Helper;
	ReviveHelperHealthAtStart = HelperHealth ? HelperHealth->GetHealth() : 0.f;
	Reviver = Helper->GetPlayerState();
	ReviveDuration = Settings->ReviveSeconds;
	ReviveEndTime = ServerNow() + ReviveDuration;
	GetWorld()->GetTimerManager().SetTimer(ReviveTimer, this, &UAshfallDownedComponent::ServerTickRevive, 0.1f, true);
	UE_LOG(LogAshfall, Log, TEXT("'%s' starts reviving '%s'."), *GetNameSafe(Helper), *GetNameSafe(GetOwner()));
	return true;
}

void UAshfallDownedComponent::ServerEndRevive(const AActor* Helper)
{
	if (Helper && ReviveHelper.Get() == Helper)
	{
		ServerAbortRevive();
	}
}

void UAshfallDownedComponent::ServerAbortRevive()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ReviveTimer);
	}
	ReviveHelper.Reset();
	Reviver = nullptr;
	ReviveEndTime = 0.f;
	ReviveDuration = 0.f;
}

void UAshfallDownedComponent::ServerTickRevive()
{
	AAshfallCharacter* Helper = ReviveHelper.Get();
	const UAshfallCombatSettings* Settings = UAshfallCombatSettings::Get();
	const AAshfallPlayerState* HelperState = Helper ? Helper->GetPlayerState<AAshfallPlayerState>() : nullptr;
	const UAshfallHealthComponent* HelperHealth = Helper ? Helper->FindComponentByClass<UAshfallHealthComponent>() : nullptr;
	const bool bStillOk = bIsDowned && Helper && HelperState && HelperState->IsAlive() && UAshfallHealthComponent::IsAliveActor(Helper)
		&& FVector::Dist(Helper->GetActorLocation(), GetOwner()->GetActorLocation()) <= Settings->ReviveMaxDistanceCm + 50.f
		&& (!HelperHealth || HelperHealth->GetHealth() >= ReviveHelperHealthAtStart - 0.01f);   // hurt = interrupted
	if (!bStillOk)
	{
		UE_LOG(LogAshfall, Log, TEXT("Revive of '%s' interrupted."), *GetNameSafe(GetOwner()));
		ServerAbortRevive();
		return;
	}
	if (ServerNow() >= ReviveEndTime)
	{
		ServerCompleteRevive(Helper);
	}
}

void UAshfallDownedComponent::ServerCompleteRevive(AAshfallCharacter* Helper)
{
	const UAshfallCombatSettings* Settings = UAshfallCombatSettings::Get();
	if (Settings->bReviveConsumesMedical && !TakeMedicalItem(Helper, true))
	{
		AAshfallPlayerController::SendNotice(Helper, NSLOCTEXT("Ashfall", "NeedMedical", "You need a bandage to revive"));
		ServerAbortRevive();
		return;
	}
	ServerAbortRevive();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BleedTimer);
	}
	bIsDowned = false;
	BleedOutEndTime = 0.f;
	if (Health)
	{
		Health->Revive(Settings->ReviveHealthShare);
	}
	if (AAshfallPlayerState* PS = Character ? Character->GetPlayerState<AAshfallPlayerState>() : nullptr)
	{
		PS->SetLifeState(EAshfallLifeState::Alive);
	}
	ApplyDownedEffects();
	UE_LOG(LogAshfall, Log, TEXT("'%s' was revived by '%s'."), *GetNameSafe(GetOwner()), *GetNameSafe(Helper));
}

// ---------------------------------------------------------------------------------------------- every machine

void UAshfallDownedComponent::OnRep_Downed()
{
	ApplyDownedEffects();
}

void UAshfallDownedComponent::ApplyDownedEffects()
{
	if (!Character)
	{
		return;
	}
	if (ReviveBox)
	{
		ReviveBox->SetCollisionEnabled(bIsDowned ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	}
	// the owner predicts its own crouch, the server decides for everybody else; the others see it replicated
	if (Character->HasAuthority() || Character->IsLocallyControlled())
	{
		if (bIsDowned)
		{
			Character->Crouch();
		}
		else
		{
			Character->UnCrouch();
		}
	}
	// the crawl: the crouched walk speed is the only one that counts while down
	if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
	{
		if (SavedCrouchSpeed < 0.f)
		{
			SavedCrouchSpeed = Movement->MaxWalkSpeedCrouched;
		}
		Movement->MaxWalkSpeedCrouched = bIsDowned ? UAshfallCombatSettings::Get()->DownedMoveSpeed : SavedCrouchSpeed;
	}
}

// ---------------------------------------------------------------------------------------------- debug

#if !UE_BUILD_SHIPPING
// Ashfall.DebugKill <PlayerName|Index>   (server only): ends a player at once, downed or not
static FAutoConsoleCommandWithWorldAndArgs GDebugKill(
	TEXT("Ashfall.DebugKill"),
	TEXT("Server only. Usage: Ashfall.DebugKill <PlayerName|Index>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || Args.IsEmpty() || !World->GetGameState())
		{
			UE_LOG(LogAshfall, Warning, TEXT("Usage (server only): Ashfall.DebugKill <PlayerName|Index>"));
			return;
		}
		const TArray<TObjectPtr<APlayerState>>& Players = World->GetGameState()->PlayerArray;
		APlayerState* Found = nullptr;
		for (APlayerState* PS : Players)
		{
			if (PS && PS->GetPlayerName().Equals(Args[0], ESearchCase::IgnoreCase))
			{
				Found = PS;
			}
		}
		if (!Found && Args[0].IsNumeric() && Players.IsValidIndex(FCString::Atoi(*Args[0])))
		{
			Found = Players[FCString::Atoi(*Args[0])];
		}
		if (UAshfallHealthComponent* Health = (Found && Found->GetPawn()) ? Found->GetPawn()->FindComponentByClass<UAshfallHealthComponent>() : nullptr)
		{
			Health->Kill();
		}
		else
		{
			UE_LOG(LogAshfall, Warning, TEXT("Ashfall.DebugKill: no such player with a pawn."));
		}
	}));
// Ashfall.DebugRevive <Helper> <Target> [Release]   (server only): puts the helper next to the downed target and starts
// the revive as if the helper held the key. "Release" lets go again (tests the abort).
static FAutoConsoleCommandWithWorldAndArgs GDebugRevive(
	TEXT("Ashfall.DebugRevive"),
	TEXT("Server only. Usage: Ashfall.DebugRevive <HelperName|Index> <TargetName|Index> [Release]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 2 || !World->GetGameState())
		{
			UE_LOG(LogAshfall, Warning, TEXT("Usage (server only): Ashfall.DebugRevive <Helper> <Target> [Release]"));
			return;
		}
		auto Find = [World](const FString& Key) -> AAshfallCharacter*
		{
			const TArray<TObjectPtr<APlayerState>>& Players = World->GetGameState()->PlayerArray;
			for (APlayerState* PS : Players)
			{
				if (PS && PS->GetPlayerName().Equals(Key, ESearchCase::IgnoreCase))
				{
					return Cast<AAshfallCharacter>(PS->GetPawn());
				}
			}
			return Key.IsNumeric() && Players.IsValidIndex(FCString::Atoi(*Key)) && Players[FCString::Atoi(*Key)]
				? Cast<AAshfallCharacter>(Players[FCString::Atoi(*Key)]->GetPawn()) : nullptr;
		};
		AAshfallCharacter* Helper = Find(Args[0]);
		AAshfallCharacter* Target = Find(Args[1]);
		UAshfallDownedComponent* Downed = Target ? Target->GetDowned() : nullptr;
		if (!Helper || !Downed)
		{
			UE_LOG(LogAshfall, Warning, TEXT("Ashfall.DebugRevive: helper or target not found."));
			return;
		}
		if (Args.Num() > 2)
		{
			Downed->ServerEndRevive(Helper);
			return;
		}
		Helper->TeleportTo(Target->GetActorLocation() + FVector(120.f, 0.f, 0.f), Helper->GetActorRotation());
		UE_LOG(LogAshfall, Log, TEXT("Ashfall.DebugRevive: begin -> %s"), Downed->ServerBeginRevive(Helper) ? TEXT("started") : TEXT("refused"));
	}));
#endif
