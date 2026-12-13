#include "Zombie/AshfallZombieSubsystem.h"
#include "Zombie/AshfallZombieCharacter.h"
#include "Zombie/AshfallZombieSettings.h"
#include "Zombie/AshfallZombiePopulation.h"

#include "Combat/AshfallHealthComponent.h"
#include "Core/AshfallLog.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"

bool UAshfallZombieSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UAshfallZombieSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() != NM_Client)
	{
		InWorld.GetTimerManager().SetTimer(UpdateTimer, this, &UAshfallZombieSubsystem::Update,
			UAshfallZombieSettings::Get()->UpdateIntervalSeconds, true);
	}
}

TArray<APawn*> UAshfallZombieSubsystem::PlayerBodies(const UWorld* World)
{
	TArray<APawn*> Bodies;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Player = It->Get();
		APawn* Body = Player ? Player->GetPawn() : nullptr;
		const UAshfallHealthComponent* Health = Body ? Body->FindComponentByClass<UAshfallHealthComponent>() : nullptr;
		if (Body && !(Health && Health->IsDead()))   // a downed player counts, a corpse does not
		{
			Bodies.Add(Body);
		}
	}
	return Bodies;
}

int32 UAshfallZombieSubsystem::CountAlive() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AAshfallZombieCharacter>& Zombie : Zombies)
	{
		Count += Zombie.IsValid() && !Zombie->IsZombieDead() ? 1 : 0;
	}
	return Count;
}

int32 UAshfallZombieSubsystem::CountPlanned() const
{
	int32 Count = 0;
	for (const TWeakObjectPtr<AAshfallZombiePopulation>& Population : Populations)
	{
		Count += Population.IsValid() ? Population->NumPlanned() : 0;
	}
	return Count;
}

void UAshfallZombieSubsystem::Update()
{
	const TArray<APawn*> Players = PlayerBodies(GetWorld());
	if (Players.IsEmpty())
	{
		return;   // everybody is dead or still joining: leave things as they are
	}
	const UAshfallZombieSettings* Settings = UAshfallZombieSettings::Get();
	const float SleepSq = FMath::Square(Settings->SleepDistanceCm);
	const float WakeSq = FMath::Square(FMath::Min(Settings->WakeDistanceCm, Settings->SleepDistanceCm));

	for (const TWeakObjectPtr<AAshfallZombieCharacter>& Entry : Zombies)
	{
		AAshfallZombieCharacter* Zombie = Entry.Get();
		if (!Zombie || Zombie->IsZombieDead())
		{
			continue;
		}
		float NearestSq = TNumericLimits<float>::Max();
		for (const APawn* Player : Players)
		{
			NearestSq = FMath::Min(NearestSq, static_cast<float>(FVector::DistSquared(Player->GetActorLocation(), Zombie->GetActorLocation())));
		}
		// only a zombie with nothing on its mind falls asleep: one shot from very far away gets to react
		const bool bCalm = Zombie->GetZombieState() == EAshfallZombieState::Idle || Zombie->GetZombieState() == EAshfallZombieState::Wander;
		if (Zombie->IsAsleep() ? NearestSq < WakeSq : (bCalm && NearestSq > SleepSq))
		{
			Zombie->SetAsleep(!Zombie->IsAsleep());
		}
	}

	for (const TWeakObjectPtr<AAshfallZombiePopulation>& Population : Populations)
	{
		if (Population.IsValid())
		{
			Population->ServerUpdate(*this, Players);
		}
	}
}

// ---------------------------------------------------------------- debug (server console)

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorld CmdDebugZombieStats(
	TEXT("Ashfall.DebugZombieStats"), TEXT("Logs how many zombies are awake, asleep and dead (server only)."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		const UAshfallZombieSubsystem* Subsystem = World ? World->GetSubsystem<UAshfallZombieSubsystem>() : nullptr;
		if (!Subsystem)
		{
			return;
		}
		int32 Awake = 0, Asleep = 0, Dead = 0;
		for (const TWeakObjectPtr<AAshfallZombieCharacter>& Zombie : Subsystem->GetZombies())
		{
			if (!Zombie.IsValid())
			{
				continue;
			}
			if (Zombie->IsZombieDead()) { ++Dead; }
			else if (Zombie->IsAsleep()) { ++Asleep; }
			else { ++Awake; }
		}
		UE_LOG(LogAshfall, Display, TEXT("ZombieStats: awake %d, asleep %d, dead %d, planned %d"), Awake, Asleep, Dead, Subsystem->CountPlanned());
		for (const TWeakObjectPtr<AAshfallZombieCharacter>& Zombie : Subsystem->GetZombies())
		{
			if (Zombie.IsValid())
			{
				UE_LOG(LogAshfall, Display, TEXT("ZombieStats: zombie at %s"), *Zombie->GetActorLocation().ToString());
			}
		}
		for (const APawn* Player : UAshfallZombieSubsystem::PlayerBodies(World))
		{
			UE_LOG(LogAshfall, Display, TEXT("ZombieStats: player at %s"), *Player->GetActorLocation().ToString());
		}
	}));

// moves a player, so a test can walk somewhere without input
static FAutoConsoleCommandWithWorldAndArgs CmdDebugPlayerPlace(
	TEXT("Ashfall.DebugPlayerPlace"), TEXT("Ashfall.DebugPlayerPlace <X> <Y> [PlayerIndex]: move a player (server only)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 2)
		{
			return;
		}
		const TArray<APawn*> Players = UAshfallZombieSubsystem::PlayerBodies(World);
		const int32 Index = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 0;
		if (Players.IsValidIndex(Index))
		{
			APawn* Body = Players[Index];
			Body->TeleportTo(FVector(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), Body->GetActorLocation().Z), Body->GetActorRotation());
			UE_LOG(LogAshfall, Display, TEXT("DebugPlayerPlace: %s to %s"), *Body->GetName(), *Body->GetActorLocation().ToString());
		}
	}));

static FAutoConsoleCommand CmdDebugZombieSleepDistance(
	TEXT("Ashfall.DebugZombieSleepDistance"), TEXT("Ashfall.DebugZombieSleepDistance <SleepCm> <WakeCm>: for this session."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		if (Args.Num() >= 2)
		{
			UAshfallZombieSettings* Settings = GetMutableDefault<UAshfallZombieSettings>();
			Settings->SleepDistanceCm = FCString::Atof(*Args[0]);
			Settings->WakeDistanceCm = FCString::Atof(*Args[1]);
		}
	}));
#endif
