#include "Core/AshfallGameMode.h"

#include "Core/AshfallGameState.h"
#include "Core/AshfallLog.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Player/AshfallCharacter.h"
#include "Player/AshfallPlayerController.h"
#include "Player/AshfallPlayerState.h"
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
}

void AAshfallGameMode::Logout(AController* Exiting)
{
	const APlayerState* PS = Exiting ? Exiting->PlayerState.Get() : nullptr;
	UE_LOG(LogAshfall, Log, TEXT("GameMode Logout: name='%s' uniqueId=%s"),
		PS ? *PS->GetPlayerName() : TEXT("?"),
		PS ? *PS->GetUniqueId().ToString() : TEXT("none"));
	ClaimedStarts.Remove(Exiting);
	Super::Logout(Exiting);
}

void AAshfallGameMode::RequestRespawn(AController* Controller)
{
	if (!HasAuthority() || !IsValid(Controller) || !bAllowRespawn)
	{
		return;
	}
	TWeakObjectPtr<AController> WeakController(Controller);
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, WeakController]()
	{
		if (AController* Target = WeakController.Get())
		{
			RestartPlayer(Target);
		}
	}), FMath::Max(RespawnDelaySeconds, 0.01f), false);
}
