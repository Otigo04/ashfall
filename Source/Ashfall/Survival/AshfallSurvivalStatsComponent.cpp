#include "Survival/AshfallSurvivalStatsComponent.h"

#include "Combat/AshfallHealthComponent.h"
#include "Core/AshfallGameState.h"
#include "Core/AshfallLog.h"
#include "Inventory/AshfallInventoryComponent.h"
#include "Player/AshfallPlayerState.h"
#include "UI/AshfallMoodleWidget.h"

#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

#if !UE_BUILD_SHIPPING
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/IConsoleManager.h"
#endif

namespace
{
	constexpr float MaxNeed = 100.f;
}

UAshfallSurvivalStatsComponent::UAshfallSurvivalStatsComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UAshfallSurvivalStatsComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// Only the owning player needs its own values, so nothing is sent to the others.
	DOREPLIFETIME_CONDITION(UAshfallSurvivalStatsComponent, Hunger, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UAshfallSurvivalStatsComponent, Thirst, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UAshfallSurvivalStatsComponent, Stamina, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UAshfallSurvivalStatsComponent, bExhausted, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UAshfallSurvivalStatsComponent, CarryCapacityBonusKg, COND_OwnerOnly);
}

void UAshfallSurvivalStatsComponent::BeginPlay()
{
	Super::BeginPlay();
	Health = GetOwner()->FindComponentByClass<UAshfallHealthComponent>();
	Inventory = GetOwner()->FindComponentByClass<UAshfallInventoryComponent>();

	const UAshfallVitalsSettings* Settings = UAshfallVitalsSettings::Get();
	if (GetOwner()->HasAuthority())
	{
		Stamina = Settings->MaxStamina;
		Hunger = Settings->StartHunger;
		Thirst = Settings->StartThirst;
		LastTickTime = GetWorld()->GetTimeSeconds();
		GetWorld()->GetTimerManager().SetTimer(VitalsTimer, this, &UAshfallSurvivalStatsComponent::TickVitals,
			Settings->VitalsTickSeconds, true);
	}
}

void UAshfallSurvivalStatsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(VitalsTimer);
	}
	StopLocalHUD();
	Super::EndPlay(EndPlayReason);
}

float UAshfallSurvivalStatsComponent::GetMaxStamina() const
{
	return UAshfallVitalsSettings::Get()->MaxStamina;
}

float UAshfallSurvivalStatsComponent::GetSeverity(EAshfallItemStat Stat) const
{
	switch (Stat)
	{
	case EAshfallItemStat::Health:
		return Health ? 1.f - Health->GetHealthShare() : 0.f;
	case EAshfallItemStat::Hunger:
		return FMath::Clamp(Hunger / MaxNeed, 0.f, 1.f);
	case EAshfallItemStat::Thirst:
		return FMath::Clamp(Thirst / MaxNeed, 0.f, 1.f);
	case EAshfallItemStat::Stamina:
		return 1.f - FMath::Clamp(Stamina / FMath::Max(GetMaxStamina(), 1.f), 0.f, 1.f);
	}
	return 0.f;
}

bool UAshfallSurvivalStatsComponent::CanSprint() const
{
	const UAshfallVitalsSettings* Settings = UAshfallVitalsSettings::Get();
	const bool bBlockedByLoad = Settings->bBlockSprintWhenFullyOverloaded && GetBurdenSeverity() >= 1.f;
	return !bExhausted && Stamina > 0.f && !bBlockedByLoad;
}

float UAshfallSurvivalStatsComponent::GetCarryCapacityKg() const
{
	static constexpr float MinCapacityKg = 1.f;
	return FMath::Max(UAshfallVitalsSettings::Get()->CarryCapacityKg + CarryCapacityBonusKg, MinCapacityKg);
}

float UAshfallSurvivalStatsComponent::GetBurdenSeverity() const
{
	if (!Inventory)
	{
		return 0.f;
	}
	const UAshfallVitalsSettings* Settings = UAshfallVitalsSettings::Get();
	const float Over = Inventory->GetWeight() - GetCarryCapacityKg();
	return FMath::Clamp(Over / FMath::Max(Settings->OverloadRangeKg, KINDA_SMALL_NUMBER), 0.f, 1.f);
}

float UAshfallSurvivalStatsComponent::GetBurdenSpeedFactor() const
{
	return FMath::Lerp(1.f, UAshfallVitalsSettings::Get()->OverloadMinSpeedFactor, GetBurdenSeverity());
}

bool UAshfallSurvivalStatsComponent::GetBurdenMoodle(FAshfallMoodleTier& OutTier) const
{
	if (const FAshfallMoodleTier* Tier = UAshfallVitalsSettings::Get()->FindBurdenTier(GetBurdenSeverity()))
	{
		OutTier = *Tier;
		return true;
	}
	return false;
}

void UAshfallSurvivalStatsComponent::SetCarryCapacityBonus(float BonusKg)
{
	if (GetOwner()->HasAuthority())
	{
		CarryCapacityBonusKg = BonusKg;   // negative is fine (an injury could lower it); GetCarryCapacityKg keeps a floor
		OnCapacityChanged.Broadcast();
	}
}

bool UAshfallSurvivalStatsComponent::GetMoodle(EAshfallItemStat Stat, FAshfallMoodleTier& OutTier) const
{
	if (const FAshfallMoodleTier* Tier = UAshfallVitalsSettings::Get()->FindTier(Stat, GetSeverity(Stat)))
	{
		OutTier = *Tier;
		return true;
	}
	return false;
}

// ---------------------------------------------------------------- server

void UAshfallSurvivalStatsComponent::SetSprintWanted(bool bWanted)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	bSprintWanted = bWanted;
}

float UAshfallSurvivalStatsComponent::GetRegenFactor() const
{
	const UAshfallVitalsSettings* Settings = UAshfallVitalsSettings::Get();
	const float Worst = FMath::Max(GetSeverity(EAshfallItemStat::Hunger), GetSeverity(EAshfallItemStat::Thirst));
	const float Start = Settings->RegenPenaltyStartSeverity;
	const float Alpha = Worst <= Start ? 0.f : FMath::Clamp((Worst - Start) / FMath::Max(1.f - Start, KINDA_SMALL_NUMBER), 0.f, 1.f);
	const float NeedsFactor = FMath::Lerp(1.f, Settings->MinRegenFactor, Alpha);
	const float LoadFactor = FMath::Lerp(1.f, Settings->OverloadMinRegenFactor, GetBurdenSeverity());
	return NeedsFactor * LoadFactor;
}

bool UAshfallSurvivalStatsComponent::TrySpendStamina(float Amount)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || bExhausted || Stamina <= 0.f)
	{
		return false;
	}
	Stamina = FMath::Max(0.f, Stamina - FMath::Max(0.f, Amount));
	SecondsSinceSprint = 0.f;   // the pause before it comes back starts now
	if (Stamina <= 0.f)
	{
		SetExhausted(true);
	}
	OnVitalsChanged.Broadcast();
	return true;
}

void UAshfallSurvivalStatsComponent::SetExhausted(bool bNew)
{
	if (bExhausted == bNew)
	{
		return;
	}
	bExhausted = bNew;
	OnExhaustedChanged.Broadcast();   // the server applies it here, clients in OnRep_Exhausted
}

void UAshfallSurvivalStatsComponent::TickVitals()
{
	const UAshfallVitalsSettings* Settings = UAshfallVitalsSettings::Get();
	const double Now = GetWorld()->GetTimeSeconds();
	const float Dt = FMath::Clamp(static_cast<float>(Now - LastTickTime), 0.f, 5.f);   // real elapsed time, timers can lag
	LastTickTime = Now;

	const AAshfallGameState* GameState = GetWorld()->GetGameState<AAshfallGameState>();
	const float WorldRate = GameState ? GameState->GetSurvivalRateMultiplier() : 1.f;

	// hunger and thirst rise by themselves
	Hunger = FMath::Clamp(Hunger + Dt * WorldRate * MaxNeed / (Settings->HungerMinutesToMax * 60.f), 0.f, MaxNeed);
	Thirst = FMath::Clamp(Thirst + Dt * WorldRate * MaxNeed / (Settings->ThirstMinutesToMax * 60.f), 0.f, MaxNeed);

	// stamina: drained while sprinting and moving, otherwise it comes back after a short pause
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const bool bMoving = Character && Character->GetVelocity().SizeSquared2D() > FMath::Square(Settings->SprintMinSpeed);
	const bool bDraining = bSprintWanted && bMoving && !bExhausted;
	if (bDraining)
	{
		SecondsSinceSprint = 0.f;
		Stamina = FMath::Max(0.f, Stamina - Settings->SprintDrainPerSecond * Dt);
		if (Stamina <= 0.f)
		{
			SetExhausted(true);
		}
	}
	else
	{
		SecondsSinceSprint += Dt;
		if (SecondsSinceSprint >= Settings->RegenDelaySeconds)
		{
			Stamina = FMath::Min(Settings->MaxStamina, Stamina + Settings->RegenPerSecond * GetRegenFactor() * Dt);
		}
		if (bExhausted && Stamina >= Settings->MaxStamina * Settings->SprintResumeShare)
		{
			SetExhausted(false);
		}
	}

	// starving and dehydration hurt, in whole points so the health component gets few, clear events
	if (Health && !Health->IsDead())
	{
		auto Hurt = [&](float& Accumulated, float PerSecond, bool bAtMax)
		{
			Accumulated = bAtMax ? Accumulated + PerSecond * Dt : 0.f;
			if (Accumulated >= 1.f)
			{
				const float Whole = FMath::FloorToFloat(Accumulated);
				Accumulated -= Whole;
				UGameplayStatics::ApplyDamage(GetOwner(), Whole, nullptr, GetOwner(), UDamageType::StaticClass());
			}
		};
		Hurt(StarvationDamage, Settings->StarvationDamagePerSecond, Hunger >= MaxNeed);
		Hurt(DehydrationDamage, Settings->DehydrationDamagePerSecond, Thirst >= MaxNeed);
	}

	OnVitalsChanged.Broadcast();
}

bool UAshfallSurvivalStatsComponent::ApplyItemEffects(const UAshfallItemDefinition* Item)
{
	if (!GetOwner()->HasAuthority() || !IsValid(Item) || !Item->bConsumable)
	{
		return false;
	}
	const UAshfallVitalsSettings* Settings = UAshfallVitalsSettings::Get();
	for (const FAshfallItemEffect& Effect : Item->Effects)
	{
		switch (Effect.Stat)
		{
		case EAshfallItemStat::Health:
			if (Health && Effect.Amount > 0.f)
			{
				Health->Heal(Effect.Amount);
			}
			else if (Health && Effect.Amount < 0.f)
			{
				UGameplayStatics::ApplyDamage(GetOwner(), -Effect.Amount, nullptr, GetOwner(), UDamageType::StaticClass());
			}
			break;
		case EAshfallItemStat::Hunger:
			Hunger = FMath::Clamp(Hunger + Effect.Amount, 0.f, MaxNeed);
			break;
		case EAshfallItemStat::Thirst:
			Thirst = FMath::Clamp(Thirst + Effect.Amount, 0.f, MaxNeed);
			break;
		case EAshfallItemStat::Stamina:
			Stamina = FMath::Clamp(Stamina + Effect.Amount, 0.f, Settings->MaxStamina);
			if (bExhausted && Stamina >= Settings->MaxStamina * Settings->SprintResumeShare)
			{
				SetExhausted(false);
			}
			break;
		}
	}
	OnVitalsChanged.Broadcast();
	return true;
}

void UAshfallSurvivalStatsComponent::RestoreVitals(float NewHunger, float NewThirst, float NewStamina)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	Hunger = FMath::Clamp(NewHunger, 0.f, MaxNeed);
	Thirst = FMath::Clamp(NewThirst, 0.f, MaxNeed);
	Stamina = FMath::Clamp(NewStamina, 0.f, GetMaxStamina());
	SetExhausted(Stamina <= 0.f);
}

void UAshfallSurvivalStatsComponent::DebugSetVital(EAshfallItemStat Stat, float Value)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	switch (Stat)
	{
	case EAshfallItemStat::Health:
		if (Health)
		{
			const float Delta = Value - Health->GetHealth();
			if (Delta > 0.f) { Health->Heal(Delta); }
			else if (Delta < 0.f) { UGameplayStatics::ApplyDamage(GetOwner(), -Delta, nullptr, GetOwner(), UDamageType::StaticClass()); }
		}
		break;
	case EAshfallItemStat::Hunger: Hunger = FMath::Clamp(Value, 0.f, MaxNeed); break;
	case EAshfallItemStat::Thirst: Thirst = FMath::Clamp(Value, 0.f, MaxNeed); break;
	case EAshfallItemStat::Stamina:
		Stamina = FMath::Clamp(Value, 0.f, GetMaxStamina());
		if (Stamina <= 0.f) { SetExhausted(true); }
		break;
	}
	OnVitalsChanged.Broadcast();
}

// ---------------------------------------------------------------- client

void UAshfallSurvivalStatsComponent::OnRep_Vitals()
{
	OnVitalsChanged.Broadcast();
}

void UAshfallSurvivalStatsComponent::OnRep_CarryBonus()
{
	OnCapacityChanged.Broadcast();
}

void UAshfallSurvivalStatsComponent::OnRep_Exhausted()
{
	OnExhaustedChanged.Broadcast();
}

void UAshfallSurvivalStatsComponent::StartLocalHUD()
{
	if (Widget)
	{
		return;
	}
	const APawn* Pawn = Cast<APawn>(GetOwner());
	APlayerController* Controller = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!Controller || !Controller->IsLocalController())
	{
		return;
	}
	Widget = CreateWidget<UAshfallMoodleWidget>(Controller, UAshfallMoodleWidget::StaticClass());
	if (Widget)
	{
		Widget->Stats = this;
		Widget->SetVisibility(ESlateVisibility::HitTestInvisible);
		Widget->AddToViewport(16);
	}
}

void UAshfallSurvivalStatsComponent::StopLocalHUD()
{
	if (Widget)
	{
		Widget->RemoveFromParent();
		Widget = nullptr;
	}
}

// ---------------------------------------------------------------- debug commands (not in shipping)

#if !UE_BUILD_SHIPPING
namespace
{
	/** Player by name or list index ("0" = first). */
	UAshfallSurvivalStatsComponent* FindStats(UWorld* World, const FString& Who)
	{
		const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
		if (!GameState)
		{
			return nullptr;
		}
		APlayerState* Found = nullptr;
		for (APlayerState* PS : GameState->PlayerArray)
		{
			if (PS && PS->GetPlayerName().Equals(Who, ESearchCase::IgnoreCase))
			{
				Found = PS;
				break;
			}
		}
		if (!Found && Who.IsNumeric() && GameState->PlayerArray.IsValidIndex(FCString::Atoi(*Who)))
		{
			Found = GameState->PlayerArray[FCString::Atoi(*Who)];
		}
		const APawn* Pawn = Found ? Found->GetPawn() : nullptr;
		return Pawn ? Pawn->FindComponentByClass<UAshfallSurvivalStatsComponent>() : nullptr;
	}

	bool ParseStat(const FString& Name, EAshfallItemStat& Out)
	{
		if (Name.Equals(TEXT("Health"), ESearchCase::IgnoreCase)) { Out = EAshfallItemStat::Health; return true; }
		if (Name.Equals(TEXT("Hunger"), ESearchCase::IgnoreCase)) { Out = EAshfallItemStat::Hunger; return true; }
		if (Name.Equals(TEXT("Thirst"), ESearchCase::IgnoreCase)) { Out = EAshfallItemStat::Thirst; return true; }
		if (Name.Equals(TEXT("Stamina"), ESearchCase::IgnoreCase)) { Out = EAshfallItemStat::Stamina; return true; }
		return false;
	}
}

// Ashfall.DebugSetVital <PlayerName|Index> <Health|Hunger|Thirst|Stamina> <Value>   (server only)
static FAutoConsoleCommandWithWorldAndArgs GDebugSetVital(
	TEXT("Ashfall.DebugSetVital"),
	TEXT("Server only. Usage: Ashfall.DebugSetVital <PlayerName|Index> <Health|Hunger|Thirst|Stamina> <Value>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		EAshfallItemStat Stat;
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 3 || !ParseStat(Args[1], Stat))
		{
			UE_LOG(LogAshfall, Warning, TEXT("Usage (server only): Ashfall.DebugSetVital <PlayerName|Index> <Health|Hunger|Thirst|Stamina> <Value>"));
			return;
		}
		if (UAshfallSurvivalStatsComponent* Stats = FindStats(World, Args[0]))
		{
			Stats->DebugSetVital(Stat, FCString::Atof(*Args[2]));
			return;
		}
		UE_LOG(LogAshfall, Warning, TEXT("No player with a pawn named '%s'."), *Args[0]);
	}));

// Ashfall.DebugSetCarryBonus <PlayerName|Index> <Kg>   e.g. -15 lowers the capacity from 25 to 10 kg
static FAutoConsoleCommandWithWorldAndArgs GDebugSetCarryBonus(
	TEXT("Ashfall.DebugSetCarryBonus"),
	TEXT("Server only. Usage: Ashfall.DebugSetCarryBonus <PlayerName|Index> <Kg>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 2)
		{
			UE_LOG(LogAshfall, Warning, TEXT("Usage (server only): Ashfall.DebugSetCarryBonus <PlayerName|Index> <Kg>"));
			return;
		}
		if (UAshfallSurvivalStatsComponent* Stats = FindStats(World, Args[0]))
		{
			Stats->SetCarryCapacityBonus(FCString::Atof(*Args[1]));
			return;
		}
		UE_LOG(LogAshfall, Warning, TEXT("No player with a pawn named '%s'."), *Args[0]);
	}));

// Ashfall.DebugUseItem <PlayerName|Index> <ItemName>   e.g. CannedBeans. Applies the effects, does not touch an inventory.
static FAutoConsoleCommandWithWorldAndArgs GDebugUseItem(
	TEXT("Ashfall.DebugUseItem"),
	TEXT("Server only. Usage: Ashfall.DebugUseItem <PlayerName|Index> <ItemName, part of the asset name>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 2)
		{
			UE_LOG(LogAshfall, Warning, TEXT("Usage (server only): Ashfall.DebugUseItem <PlayerName|Index> <ItemName>"));
			return;
		}
		UAshfallSurvivalStatsComponent* Stats = FindStats(World, Args[0]);
		if (!Stats)
		{
			UE_LOG(LogAshfall, Warning, TEXT("No player with a pawn named '%s'."), *Args[0]);
			return;
		}
		TArray<FAssetData> Assets;
		FAssetRegistryModule::GetRegistry().GetAssetsByClass(UAshfallItemDefinition::StaticClass()->GetClassPathName(), Assets, true);
		for (const FAssetData& Asset : Assets)
		{
			if (Asset.AssetName.ToString().Contains(Args[1], ESearchCase::IgnoreCase))
			{
				const bool bUsed = Stats->ApplyItemEffects(Cast<UAshfallItemDefinition>(Asset.GetAsset()));
				UE_LOG(LogAshfall, Log, TEXT("DebugUseItem %s: %s"), *Asset.AssetName.ToString(), bUsed ? TEXT("applied") : TEXT("not consumable"));
				return;
			}
		}
		UE_LOG(LogAshfall, Warning, TEXT("No item asset matches '%s'."), *Args[1]);
	}));
#endif
