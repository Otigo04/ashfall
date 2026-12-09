// -AshfallTestHunt: how dangerous are the enemies? Phase A: the player stands in the open. Phase B: the player hides
// behind a crate and does not move. Phase C: a scripted shooter fires at every enemy that is visible for 0.35 s.
// The player's health is refilled continuously and the damage added up, so the log tells when a player with
// 100 health would have died; in phase C the hits landed on the enemies are counted as well.
#include "Combat/AshfallWeaponTestDriver.h"
#include "Combat/AshfallWeaponComponent.h"
#include "Combat/AshfallHealthComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "AI/AshfallAIDebugComponent.h"
#include "AI/AshfallAlertableInterface.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "NavigationSystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogFIHunt, Log, All);

void AAshfallWeaponTestDriver::PlaceHidden(ACharacter* First, ACharacter* Second)
{
	ACharacter* Player = Cast<ACharacter>(Weapon->GetOwner());
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	auto Hidden = [this, &Objects](const ACharacter* Enemy, const FVector& Feet)
	{
		const FVector Eyes = Enemy->GetPawnViewLocation();
		for (const float Height : { 60.f, 110.f, 165.f })
		{
			if (!GetWorld()->LineTraceTestByObjectType(Eyes, Feet + FVector(0.f, 0.f, Height), Objects))
			{
				return false;
			}
		}
		return true;
	};
	const FVector Middle = (First->GetActorLocation() + Second->GetActorLocation()) * 0.5f;
	FVector Best = FVector::ZeroVector;
	float BestDistance = BIG_NUMBER;
	for (float Radius = 500.f; Radius <= 1800.f; Radius += 100.f)
	{
		for (float Angle = 0.f; Angle < 360.f; Angle += 10.f)
		{
			FNavLocation Point;
			if (!Navigation->ProjectPointToNavigation(Middle + FRotator(0.f, Angle, 0.f).Vector() * Radius, Point,
				FVector(60.f, 60.f, 150.f)) || !Hidden(First, Point.Location) || !Hidden(Second, Point.Location))
			{
				continue;
			}
			const float Distance = FMath::Abs(FVector::Dist(Point.Location, Middle) - 1000.f);
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				Best = Point.Location;
			}
		}
	}
	if (Best.IsZero())
	{
		UE_LOG(LogFIHunt, Warning, TEXT("[AshfallHunt] no hiding place found"));
		return;
	}
	const FRotator Facing(0.f, (Middle - Best).Rotation().Yaw, 0.f);
	Player->SetActorLocationAndRotation(Best + FVector(0.f, 0.f, 92.f), Facing, false, nullptr, ETeleportType::TeleportPhysics);
	GetWorld()->GetFirstPlayerController()->SetControlRotation(Facing);
	UE_LOG(LogFIHunt, Display, TEXT("[AshfallHunt] player hidden at %s"), *Best.ToCompactString());
}

void AAshfallWeaponTestDriver::BuildHunt()
{
	ACharacter* Player = Cast<ACharacter>(Weapon->GetOwner());
	UAshfallHealthComponent* Mine = Player->FindComponentByClass<UAshfallHealthComponent>();
	ACharacter* Raider = FindEnemy(TEXT("Raider"));
	ACharacter* Marksman = FindEnemy(TEXT("Marksman"));
	if (!Mine || !Raider || !Marksman)
	{
		At(1.f, [] { FPlatformMisc::RequestExit(false); });
		return;
	}
	Mine->MaxHealth = 100000.f;
	Mine->RegenPerSecond = 0.f;
	Mine->Heal(100000.f);

	struct FScore
	{
		float Total = 0.f;
		float Start = 0.f;
		float Last = 0.f;
		bool bFirst = false;
		bool bDown = false;
	};
	TSharedRef<FScore> Score = MakeShared<FScore>();
	auto Begin = [this, Score, Mine](const TCHAR* Phase)
	{
		Mine->Heal(100000.f);
		*Score = FScore();
		Score->Start = GetWorld()->GetTimeSeconds();
		Score->Last = Mine->GetHealth();
		UE_LOG(LogFIHunt, Display, TEXT("[AshfallHunt] phase %s begins"), Phase);
	};
	auto Poll = [this, Score, Mine](const TCHAR* Phase)
	{
		const float Taken = Score->Last - Mine->GetHealth();
		Score->Last = Mine->GetHealth();
		if (Taken <= 0.f)
		{
			return;
		}
		const float Age = GetWorld()->GetTimeSeconds() - Score->Start;
		Score->Total += Taken;
		if (!Score->bFirst)
		{
			Score->bFirst = true;
			UE_LOG(LogFIHunt, Display, TEXT("[AshfallHunt] phase %s first hit after %.1fs"), Phase, Age);
		}
		if (!Score->bDown && Score->Total >= 100.f)
		{
			Score->bDown = true;
			UE_LOG(LogFIHunt, Display, TEXT("[AshfallHunt] phase %s player would be dead after %.1fs"), Phase, Age);
		}
	};
	auto End = [Score](const TCHAR* Phase)
	{
		UE_LOG(LogFIHunt, Display, TEXT("[AshfallHunt] phase %s total damage %.0f"), Phase, Score->Total);
	};
	auto Warn = [Player, Raider, Marksman]
	{
		for (ACharacter* Enemy : { Raider, Marksman })
		{
			if (Enemy->GetController() && Enemy->GetController()->Implements<UAshfallAlertableInterface>())
			{
				IAshfallAlertableInterface::Execute_AlertToThreat(Enemy->GetController(), Player, Player->GetActorLocation());
			}
		}
	};

	At(0.5f, [Player]
	{
		if (UAshfallAIDebugComponent* Debug = Player->FindComponentByClass<UAshfallAIDebugComponent>())
		{
			Debug->SetDebugEnabled(true);
		}
	});
	for (float T = 0.25f; T < 115.f; T += 0.25f)
	{
		At(T, [this] { ReportEnemies(); });
	}
	// A: in the open
	At(3.f, [this, Raider] { PlaceNear(Raider, 900.f); });
	At(3.5f, [Warn, Begin] { Begin(TEXT("A")); Warn(); });
	for (float T = 3.6f; T < 23.f; T += 0.1f)
	{
		At(T, [Poll] { Poll(TEXT("A")); });
	}
	Shot(8.f, TEXT("h_open_0"));
	Shot(15.f, TEXT("h_open_1"));
	At(23.f, [End] { End(TEXT("A")); });
	// B: hidden, not moving
	At(24.f, [this, Raider, Marksman] { PlaceHidden(Raider, Marksman); });
	At(24.5f, [Warn, Begin] { Begin(TEXT("B")); Warn(); });
	for (float T = 24.6f; T < 70.f; T += 0.1f)
	{
		At(T, [Poll] { Poll(TEXT("B")); });
	}
	for (int32 i = 0; i < 9; ++i)
	{
		Shot(27.f + i * 5.f, FString::Printf(TEXT("h_hidden_%d"), i));
	}
	At(70.f, [End] { End(TEXT("B")); });

	// C: shoot back
	struct FGunner
	{
		TWeakObjectPtr<ACharacter> Aimed;
		float Visible = 0.f;
		float Cooldown = 0.f;
		int32 Shots = 0;
		int32 Hits = 0;
		float Health[2] = { 0.f, 0.f };
	};
	TSharedRef<FGunner> Gunner = MakeShared<FGunner>();
	Weapon->bInfiniteReserve = true;
	At(71.f, [this, Raider] { PlaceNear(Raider, 800.f); });
	At(71.5f, [Warn, Begin, Gunner, Raider, Marksman]
	{
		Begin(TEXT("C"));
		int32 i = 0;
		for (ACharacter* Enemy : { Raider, Marksman })
		{
			UAshfallHealthComponent* Health = Enemy->FindComponentByClass<UAshfallHealthComponent>();
			Health->MaxHealth = 100000.f;
			Health->Heal(100000.f);
			Gunner->Health[i++] = Health->GetHealth();
		}
		Warn();
	});
	const float Step = 0.05f;
	for (float T = 71.6f; T < 112.f; T += Step)
	{
		At(T, [this, Gunner, Poll, Player, Raider, Marksman, Step]
		{
			Poll(TEXT("C"));
			int32 i = 0;
			for (ACharacter* Enemy : { Raider, Marksman })
			{
				const float Now = Enemy->FindComponentByClass<UAshfallHealthComponent>()->GetHealth();
				Gunner->Hits += Now < Gunner->Health[i] - 0.5f ? 1 : 0;
				Gunner->Health[i++] = Now;
			}
			Weapon->ReleaseFire();
			// nearest enemy whose chest or head can be seen
			ACharacter* Best = nullptr;
			for (ACharacter* Enemy : { Raider, Marksman })
			{
				FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallHunt), true, Player);
				Params.AddIgnoredActor(Enemy);
				const FCollisionObjectQueryParams Objects(ECC_WorldStatic);
				const FVector Eyes = Player->GetPawnViewLocation();
				const bool bSeen = !GetWorld()->LineTraceTestByObjectType(Eyes,
					Enemy->GetMesh()->GetSocketLocation(TEXT("spine_03")), Objects, Params);
				if (bSeen && (!Best || FVector::Dist(Eyes, Enemy->GetActorLocation()) < FVector::Dist(Eyes, Best->GetActorLocation())))
				{
					Best = Enemy;
				}
			}
			Gunner->Visible = Best && Gunner->Aimed.Get() == Best ? Gunner->Visible + Step : 0.f;
			Gunner->Aimed = Best;
			Gunner->Cooldown -= Step;
			if (!Best)
			{
				LockOn = nullptr;
				return;
			}
			LockOn = Best;
			LockBone = TEXT("spine_03");
			Weapon->PressAim();
			if (Gunner->Visible >= 0.35f && Gunner->Cooldown <= 0.f && !Weapon->IsReloading())
			{
				Gunner->Cooldown = 0.28f;
				++Gunner->Shots;
				Weapon->PressFire();
			}
		});
	}
	Shot(80.f, TEXT("h_fight_0"));
	Shot(95.f, TEXT("h_fight_1"));
	At(112.f, [this, End, Gunner]
	{
		LockOn = nullptr;
		Weapon->ReleaseFire();
		End(TEXT("C"));
		UE_LOG(LogFIHunt, Display, TEXT("[AshfallHunt] phase C shooter: %d shots, %d hits"), Gunner->Shots, Gunner->Hits);
	});
	At(112.5f, [] { FPlatformMisc::RequestExit(false); });
	Steps.StableSort([](const FStep& A, const FStep& B) { return A.Time < B.Time; });
}
