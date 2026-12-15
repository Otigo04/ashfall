#include "Core/AshfallGameMode.h"
#include "Save/AshfallSaveSubsystem.h"

#include "Combat/AshfallCombatSettings.h"
#include "Combat/AshfallDownedComponent.h"
#include "Combat/AshfallHealthComponent.h"
#include "Core/AshfallGameState.h"
#include "Core/AshfallLog.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Player/AshfallCharacter.h"
#include "Player/AshfallPlayerController.h"
#include "Player/AshfallPlayerState.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "TimerManager.h"

AAshfallGameMode::AAshfallGameMode()
{
	PrimaryActorTick.bCanEverTick = false;
	DefaultPawnClass = AAshfallCharacter::StaticClass();
	PlayerControllerClass = AAshfallPlayerController::StaticClass();
	PlayerStateClass = AAshfallPlayerState::StaticClass();
	GameStateClass = AAshfallGameState::StaticClass();
}

bool AAshfallGameMode::IsStartOccupiedByPawn(const AActor* Start, const AController* Asking) const
{
	return DistanceToClosestPawn(Start, Asking) < PlayerStartClearRadius;
}

float AAshfallGameMode::DistanceToClosestPawn(const AActor* Start, const AController* Asking) const
{
	float Closest = TNumericLimits<float>::Max();
	const UWorld* World = GetWorld();
	if (!World || !Start)
	{
		return Closest;
	}
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		const APawn* Pawn = *It;
		if (!IsValid(Pawn) || (Asking && Pawn->GetController() == Asking))
		{
			continue;
		}
		Closest = FMath::Min(Closest, FVector::Dist2D(Pawn->GetActorLocation(), Start->GetActorLocation()));
	}
	return Closest;
}

AActor* AAshfallGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	// A player who is asked again (respawn) gives the old start back first.
	ClaimedStarts.Remove(Player);

	TArray<AActor*> Starts;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			Starts.Add(*It);
		}
	}
	if (Starts.IsEmpty())
	{
		return Super::ChoosePlayerStart_Implementation(Player);
	}

	TSet<const AActor*> Claimed;
	for (const TPair<TWeakObjectPtr<const AController>, TWeakObjectPtr<AActor>>& Pair : ClaimedStarts)
	{
		if (Pair.Key.IsValid() && Pair.Value.IsValid())
		{
			Claimed.Add(Pair.Value.Get());
		}
	}

	AActor* Chosen = nullptr;
	// 1) free: not claimed and nobody standing there
	for (AActor* Start : Starts)
	{
		if (!Claimed.Contains(Start) && !IsStartOccupiedByPawn(Start, Player))
		{
			Chosen = Start;
			break;
		}
	}
	// 2) fallback: not claimed, farthest from every pawn
	if (!Chosen)
	{
		float Best = -1.f;
		for (AActor* Start : Starts)
		{
			if (Claimed.Contains(Start))
			{
				continue;
			}
			const float Distance = DistanceToClosestPawn(Start, Player);
			if (Distance > Best)
			{
				Best = Distance;
				Chosen = Start;
			}
		}
	}
	// 3) more players than starts: farthest from every pawn
	if (!Chosen)
	{
		float Best = -1.f;
		for (AActor* Start : Starts)
		{
			const float Distance = DistanceToClosestPawn(Start, Player);
			if (Distance > Best)
			{
				Best = Distance;
				Chosen = Start;
			}
		}
		UE_LOG(LogAshfall, Warning, TEXT("GameMode: %d PlayerStarts for more players, a start is shared."), Starts.Num());
	}

	if (Chosen)
	{
		ClaimedStarts.Add(Player, Chosen);
	}
	return Chosen;
}

void AAshfallGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	APlayerState* PS = NewPlayer ? NewPlayer->PlayerState.Get() : nullptr;
	// Without a platform service (NULL subsystem, Phase 1) every player would carry the machine name.
	// Give readable, unique names; a real service (Steam, later) keeps its own names.
	if (PS && PS->GetUniqueId().IsValid() && PS->GetUniqueId().GetType() == FName(TEXT("NULL")))
	{
		PS->SetPlayerName(FString::Printf(TEXT("Survivor%d"), NextGuestNumber++));
	}
	UE_LOG(LogAshfall, Log, TEXT("GameMode PostLogin: name='%s' uniqueId=%s players=%d"),
		PS ? *PS->GetPlayerName() : TEXT("?"),
		PS ? *PS->GetUniqueId().ToString() : TEXT("none"),
		GameState ? GameState->PlayerArray.Num() : 0);
	BindPlayerState(PS);
	if (UAshfallSaveSubsystem* Saves = UAshfallSaveSubsystem::Get(GetWorld()))
	{
		Saves->RestoreProfileWhenReady(NewPlayer);   // a returning player gets their gear and place back
	}
}

void AAshfallGameMode::Logout(AController* Exiting)
{
	const APlayerState* PS = Exiting ? Exiting->PlayerState.Get() : nullptr;
	UE_LOG(LogAshfall, Log, TEXT("GameMode Logout: name='%s' uniqueId=%s"),
		PS ? *PS->GetPlayerName() : TEXT("?"),
		PS ? *PS->GetUniqueId().ToString() : TEXT("none"));
	if (UAshfallSaveSubsystem* Saves = UAshfallSaveSubsystem::Get(GetWorld()))
	{
		Saves->OnPlayerLeaving(Exiting);   // while the body still exists
	}
	ClaimedStarts.Remove(Exiting);
	if (FTimerHandle* Handle = RespawnTimers.Find(Exiting))
	{
		GetWorldTimerManager().ClearTimer(*Handle);
		RespawnTimers.Remove(Exiting);
	}
	Super::Logout(Exiting);
	CheckGroupWipe();   // the last one standing may have been the one who left
}

void AAshfallGameMode::BindPlayerState(APlayerState* PS)
{
	if (AAshfallPlayerState* Mine = Cast<AAshfallPlayerState>(PS))
	{
		Mine->OnLifeStateChanged.AddUniqueDynamic(this, &AAshfallGameMode::HandleLifeStateChanged);
	}
}

void AAshfallGameMode::HandleLifeStateChanged(AAshfallPlayerState* PlayerState, EAshfallLifeState NewState)
{
	if (!PlayerState)
	{
		return;
	}
	if (NewState == EAshfallLifeState::Dead)
	{
		if (AController* PlayerOwner = Cast<AController>(PlayerState->GetOwner()))
		{
			RequestRespawn(PlayerOwner);
		}
	}
	CheckGroupWipe();
	UpdateSpectators();
}

void AAshfallGameMode::CheckGroupWipe()
{
	AAshfallGameState* State = GetGameState<AAshfallGameState>();
	if (!HasAuthority() || !State || State->IsGameOver() || State->PlayerArray.IsEmpty())
	{
		return;
	}
	for (const APlayerState* PS : State->PlayerArray)
	{
		const AAshfallPlayerState* Mine = Cast<AAshfallPlayerState>(PS);
		if (Mine && Mine->IsAlive())
		{
			return;   // somebody is still up
		}
	}
	UE_LOG(LogAshfall, Log, TEXT("GameMode: the whole group is down or dead. Game over."));
	State->SetGameOver(true);
	if (UAshfallSaveSubsystem* Saves = UAshfallSaveSubsystem::Get(GetWorld()))
	{
		Saves->OnGroupWiped();
	}
	for (TPair<TWeakObjectPtr<AController>, FTimerHandle>& Pair : RespawnTimers)
	{
		GetWorldTimerManager().ClearTimer(Pair.Value);
	}
	RespawnTimers.Empty();
	for (const APlayerState* PS : State->PlayerArray)
	{
		if (const APawn* Pawn = PS ? PS->GetPawn() : nullptr)
		{
			if (UAshfallDownedComponent* Downed = Pawn->FindComponentByClass<UAshfallDownedComponent>())
			{
				Downed->ServerForceDeath();
			}
		}
		if (AAshfallPlayerState* Mine = const_cast<AAshfallPlayerState*>(Cast<AAshfallPlayerState>(PS)))
		{
			Mine->SetRespawnEndTime(0.f);
		}
	}
}

void AAshfallGameMode::UpdateSpectators()
{
	const AGameStateBase* State = GameState;
	if (!State)
	{
		return;
	}
	for (const APlayerState* PS : State->PlayerArray)
	{
		const AAshfallPlayerState* Mine = Cast<AAshfallPlayerState>(PS);
		APlayerController* PC = Mine ? Cast<APlayerController>(Mine->GetOwner()) : nullptr;
		if (!PC || Mine->GetLifeState() != EAshfallLifeState::Dead)
		{
			continue;
		}
		// keep the current target while it lives, else the first team mate who is up
		const AActor* Current = PC->GetViewTarget();
		const AAshfallPlayerState* CurrentState = Current && Current != PC->GetPawn() ? Cast<AAshfallPlayerState>(Cast<APawn>(Current) ? Cast<APawn>(Current)->GetPlayerState() : nullptr) : nullptr;
		if (CurrentState && CurrentState != Mine && CurrentState->IsAlive())
		{
			continue;
		}
		for (const APlayerState* Other : State->PlayerArray)
		{
			const AAshfallPlayerState* Mate = Cast<AAshfallPlayerState>(Other);
			if (Mate && Mate != Mine && Mate->IsAlive() && Mate->GetPawn())
			{
				PC->SetViewTargetWithBlend(Mate->GetPawn(), 0.5f);
				break;
			}
		}
	}
}

void AAshfallGameMode::RequestRespawn(AController* Controller)
{
	AAshfallGameState* State = GetGameState<AAshfallGameState>();
	if (!HasAuthority() || !IsValid(Controller) || !bAllowRespawn || (State && State->IsGameOver()))
	{
		return;
	}
	const float Delay = UAshfallCombatSettings::Get()->RespawnSeconds;
	if (AAshfallPlayerState* PS = Controller->GetPlayerState<AAshfallPlayerState>())
	{
		PS->SetRespawnEndTime((State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) + Delay);
	}
	FTimerHandle& Handle = RespawnTimers.FindOrAdd(Controller);
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, WeakController = TWeakObjectPtr<AController>(Controller)]()
	{
		if (AController* Target = WeakController.Get())
		{
			RespawnNow(Target);
		}
	}), FMath::Max(Delay, 0.01f), false);
}

void AAshfallGameMode::RespawnNow(AController* Controller)
{
	RespawnTimers.Remove(Controller);
	const AAshfallGameState* State = GetGameState<AAshfallGameState>();
	AAshfallPlayerState* PS = Controller ? Controller->GetPlayerState<AAshfallPlayerState>() : nullptr;
	if (!PS || PS->GetLifeState() != EAshfallLifeState::Dead || (State && State->IsGameOver()))
	{
		return;
	}
	// the old body stays as a corpse next to its death bag; the player gets a fresh one at a start, without gear
	if (APawn* Corpse = Controller->GetPawn())
	{
		Controller->UnPossess();
		Corpse->SetLifeSpan(CorpseLifeSeconds);
	}
	PS->SetRespawnEndTime(0.f);
	PS->SetLifeState(EAshfallLifeState::Alive);
	RestartPlayer(Controller);
	UE_LOG(LogAshfall, Log, TEXT("GameMode: '%s' respawned."), *PS->GetPlayerName());
}

void AAshfallGameMode::RestartRun()
{
	if (HasAuthority() && GetWorld())
	{
		GetWorld()->ServerTravel(TEXT("?restart"), false);   // same map, same options (stays a listen server)
	}
}
