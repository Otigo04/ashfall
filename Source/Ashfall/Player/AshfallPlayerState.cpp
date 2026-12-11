#include "Player/AshfallPlayerState.h"

#include "Core/AshfallLog.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "HAL/IConsoleManager.h"
#include "Net/UnrealNetwork.h"

AAshfallPlayerState::AAshfallPlayerState()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AAshfallPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAshfallPlayerState, LifeState);
	DOREPLIFETIME(AAshfallPlayerState, RespawnEndTime);
}

void AAshfallPlayerState::SetRespawnEndTime(float ServerTime)
{
	if (HasAuthority())
	{
		RespawnEndTime = ServerTime;
		ForceNetUpdate();
	}
}

void AAshfallPlayerState::SetLifeState(EAshfallLifeState NewState)
{
	if (!HasAuthority() || NewState == LifeState)
	{
		return;
	}
	const EAshfallLifeState Old = LifeState;
	LifeState = NewState;
	ApplyLifeState(Old);
	ForceNetUpdate();
}

void AAshfallPlayerState::OnRep_LifeState(EAshfallLifeState OldState)
{
	ApplyLifeState(OldState);
}

void AAshfallPlayerState::ApplyLifeState(EAshfallLifeState OldState)
{
	UE_LOG(LogAshfall, Log, TEXT("PlayerState '%s' life state %s -> %s"), *GetPlayerName(),
		*UEnum::GetValueAsString(OldState), *UEnum::GetValueAsString(LifeState));
	OnLifeStateChanged.Broadcast(this, LifeState);
}

// Debug command: Ashfall.DebugSetLifeState <PlayerName> <Alive|Downed|Dead>. Server only, ignored on clients.
static FAutoConsoleCommandWithWorldAndArgs GDebugSetLifeState(
	TEXT("Ashfall.DebugSetLifeState"),
	TEXT("Server only. Usage: Ashfall.DebugSetLifeState <PlayerName> <Alive|Downed|Dead>"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client)
		{
			UE_LOG(LogAshfall, Warning, TEXT("Ashfall.DebugSetLifeState works on the server only."));
			return;
		}
		if (Args.Num() < 2)
		{
			UE_LOG(LogAshfall, Warning, TEXT("Usage: Ashfall.DebugSetLifeState <PlayerName> <Alive|Downed|Dead>"));
			return;
		}
		EAshfallLifeState NewState = EAshfallLifeState::Alive;
		if (Args[1].Equals(TEXT("Downed"), ESearchCase::IgnoreCase)) { NewState = EAshfallLifeState::Downed; }
		else if (Args[1].Equals(TEXT("Dead"), ESearchCase::IgnoreCase)) { NewState = EAshfallLifeState::Dead; }
		else if (!Args[1].Equals(TEXT("Alive"), ESearchCase::IgnoreCase))
		{
			UE_LOG(LogAshfall, Warning, TEXT("Unknown life state '%s' (Alive, Downed, Dead)."), *Args[1]);
			return;
		}
		const AGameStateBase* GameState = World->GetGameState();
		if (!GameState)
		{
			return;
		}
		// match: exact name, then list index ("0" = first player)
		AAshfallPlayerState* Found = nullptr;
		for (APlayerState* PS : GameState->PlayerArray)
		{
			AAshfallPlayerState* AshfallPS = Cast<AAshfallPlayerState>(PS);
			if (AshfallPS && AshfallPS->GetPlayerName().Equals(Args[0], ESearchCase::IgnoreCase))
			{
				Found = AshfallPS;
				break;
			}
		}
		if (!Found && Args[0].IsNumeric())
		{
			Found = Cast<AAshfallPlayerState>(GameState->PlayerArray.IsValidIndex(FCString::Atoi(*Args[0])) ? GameState->PlayerArray[FCString::Atoi(*Args[0])].Get() : nullptr);
		}
		if (Found)
		{
			Found->SetLifeState(NewState);
			return;
		}
		UE_LOG(LogAshfall, Warning, TEXT("No player named '%s'."), *Args[0]);
	}));
