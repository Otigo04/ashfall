// -AshfallTestCombat: plays through patrol, spotting, hits, cover, death of both enemies and death of the player,
// writes screenshots and logs the AI states twice a second.
#include "Combat/AshfallWeaponTestDriver.h"
#include "Combat/AshfallWeaponComponent.h"
#include "Combat/AshfallHealthComponent.h"
#include "UI/AshfallVitalsComponent.h"
#include "AI/AshfallEnemyController.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogFICombatTest, Log, All);

ACharacter* AAshfallWeaponTestDriver::FindEnemy(const TCHAR* Name) const
{
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		const UAshfallHealthComponent* Health = It->FindComponentByClass<UAshfallHealthComponent>();
		if (Health && Health->Team != 0 && It->GetClass()->GetName().Contains(Name))
		{
			return *It;
		}
	}
	return nullptr;
}

void AAshfallWeaponTestDriver::ReportEnemies() const
{
	const ACharacter* Player = Cast<ACharacter>(Weapon->GetOwner());
	const UAshfallHealthComponent* Mine = Player->FindComponentByClass<UAshfallHealthComponent>();
	FString Text = FString::Printf(TEXT("t=%.1f player hp=%.0f"), Time, Mine ? Mine->GetHealth() : -1.f);
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		const UAshfallHealthComponent* Health = It->FindComponentByClass<UAshfallHealthComponent>();
		const AAshfallEnemyController* Brain = Cast<AAshfallEnemyController>(It->GetController());
		const UAshfallWeaponComponent* Gun = It->FindComponentByClass<UAshfallWeaponComponent>();
		if (!Health || Health->Team == 0)
		{
			continue;
		}
		Text += FString::Printf(TEXT(" | %s %s hp=%.0f at=(%.0f,%.0f) v=%.0f crouch=%d ammo=%d dist=%.0f"),
			*It->GetClass()->GetName().Replace(TEXT("BP_Enemy_"), TEXT("")).Replace(TEXT("_C"), TEXT("")),
			Brain ? *UEnum::GetDisplayValueAsText(Brain->GetState()).ToString() : TEXT("-"), Health->GetHealth(),
			It->GetActorLocation().X, It->GetActorLocation().Y, It->GetVelocity().Size2D(), It->bIsCrouched ? 1 : 0,
			Gun ? Gun->GetAmmo() : -1, FVector::Dist(It->GetActorLocation(), Player->GetActorLocation()));
	}
	UE_LOG(LogFICombatTest, Display, TEXT("[AshfallCombat] %s"), *Text);
}

void AAshfallWeaponTestDriver::PlaceNear(ACharacter* Enemy, float Distance)
{
	ACharacter* Player = Cast<ACharacter>(Weapon->GetOwner());
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Enemy || !Navigation)
	{
		return;
	}
	const FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	// start in front of the enemy and work around until there is a free line to it
	for (float Wanted = Distance; Wanted > 250.f; Wanted -= 150.f)
	{
		for (int32 i = 0; i < 24; ++i)
		{
			const float Angle = Enemy->GetActorRotation().Yaw + (i % 2 ? 1 : -1) * ((i + 1) / 2) * 15.f;
			FNavLocation Point;
			if (!Navigation->ProjectPointToNavigation(Enemy->GetActorLocation() + FRotator(0.f, Angle, 0.f).Vector() * Wanted,
				Point, FVector(60.f, 60.f, 150.f)))
			{
				continue;
			}
			const FVector Eye = Point.Location + FVector(0.f, 0.f, 150.f);
			const FVector Chest = Enemy->GetActorLocation() + FVector(0.f, 0.f, 30.f);
			if (GetWorld()->LineTraceTestByObjectType(Eye, Chest, Objects))
			{
				continue;
			}
			const FRotator Facing = (Chest - Eye).Rotation();
			Player->SetActorLocationAndRotation(Point.Location + FVector(0.f, 0.f, 92.f), FRotator(0.f, Facing.Yaw, 0.f),
				false, nullptr, ETeleportType::TeleportPhysics);
			GetWorld()->GetFirstPlayerController()->SetControlRotation(Facing);
			UE_LOG(LogFICombatTest, Display, TEXT("[AshfallCombat] player placed %.0f from %s"), Wanted, *Enemy->GetName());
			return;
		}
	}
	UE_LOG(LogFICombatTest, Warning, TEXT("[AshfallCombat] no free spot near %s"), *Enemy->GetName());
}

void AAshfallWeaponTestDriver::BuildCombat()
{
	ACharacter* Player = Cast<ACharacter>(Weapon->GetOwner());
	UAshfallHealthComponent* Mine = Player->FindComponentByClass<UAshfallHealthComponent>();
	ACharacter* Raider = FindEnemy(TEXT("Raider"));
	ACharacter* Marksman = FindEnemy(TEXT("Marksman"));
	UE_LOG(LogFICombatTest, Display, TEXT("[AshfallCombat] health=%d raider=%d marksman=%d"), Mine != nullptr, Raider != nullptr,
		Marksman != nullptr);
	if (!Mine || !Raider || !Marksman)
	{
		At(1.f, [] { FPlatformMisc::RequestExit(false); });
		return;
	}
	if (UAshfallVitalsComponent* Vitals = Player->FindComponentByClass<UAshfallVitalsComponent>())
	{
		Vitals->RestartDelay = 0.f;
	}
	const TSubclassOf<ACharacter> RaiderClass = Raider->GetClass();
	for (float T = 0.5f; T < 70.f; T += 0.5f)
	{
		At(T, [this] { ReportEnemies(); });
	}

	auto Watch = [this](float T, ACharacter* Who, float Yaw, float Distance, float Lift = 0.f)
	{
		At(T, [this, Who, Yaw, Distance, Lift] { Subject = Who; ViewYaw = Yaw; ViewDistance = Distance; ViewLift = Lift; });
	};
	auto Play = [this](float T) { At(T, [this] { ViewDistance = 0.f; }); };
	auto Lock = [this](float T, ACharacter* Who, FName Bone)
	{
		At(T, [this, Who, Bone] { LockOn = Who; LockBone = Bone; });
	};
	auto Fire = [this](float T)
	{
		At(T, [this] { Weapon->PressFire(); });
		At(T + 0.05f, [this] { Weapon->ReleaseFire(); });
	};

	At(0.1f, [this, Mine] { Mine->bInvulnerable = true; Weapon->SpreadScale = 0.f; });   // every test shot lands

	// ---- the two of them on patrol
	const TPair<ACharacter*, const TCHAR*> Both[] = { { Raider, TEXT("raider") }, { Marksman, TEXT("marksman") } };
	float T = 1.f;
	for (const auto& Who : Both)
	{
		const TPair<const TCHAR*, float> Sides[] = { { TEXT("front"), 15.f }, { TEXT("side"), 90.f }, { TEXT("back"), 165.f } };
		for (const auto& Side : Sides)
		{
			Watch(T, Who.Key, Side.Value, 150.f);
			Shot(T + 0.35f, FString::Printf(TEXT("c0_%s_%s"), Who.Value, Side.Key));
			T += 0.4f;
		}
		Watch(T, Who.Key, 25.f, 55.f, 62.f);
		Shot(T + 0.35f, FString::Printf(TEXT("c0_%s_head"), Who.Value));
		T += 0.45f;
	}
	Watch(T, Raider, 90.f, 190.f);
	Film(T + 0.2f, TEXT("c1_walk"), 8, 0.14f);

	// ---- the raider sees the player
	At(7.0f, [this, Raider] { PlaceNear(Raider, 700.f); });
	Play(7.05f);
	Shot(7.15f, TEXT("c2_seen_0"));
	Shot(7.9f, TEXT("c2_seen_1"));
	At(8.0f, [Mine] { Mine->bInvulnerable = false; Mine->RegenPerSecond = 500.f; Mine->RegenDelay = 0.6f; });

	// ---- first hit
	At(8.1f, [this, Raider] { PlaceNear(Raider, 520.f); Weapon->PressAim(); });
	Lock(8.15f, Raider, TEXT("spine_03"));
	Fire(9.0f);
	Watch(9.03f, Raider, 90.f, 170.f);
	Shot(9.05f, TEXT("c3_hit_0"));
	Shot(9.12f, TEXT("c3_hit_1"));
	Shot(9.25f, TEXT("c3_hit_2"));
	Shot(9.55f, TEXT("c3_hit_3"));
	Shot(10.1f, TEXT("c3_hit_4"));
	At(10.2f, [this] { LockOn = nullptr; Weapon->ReleaseAim(); });

	// ---- he takes cover and fights back
	for (int32 i = 0; i < 9; ++i)
	{
		Watch(10.3f + i, Raider, i % 2 ? 100.f : 40.f, 260.f, 60.f);
		Shot(10.7f + i, FString::Printf(TEXT("c4_cover_%d"), i));
		Play(10.8f + i);
		Shot(11.2f + i, FString::Printf(TEXT("c5_playerview_%d"), i));
	}

	// ---- finish the raider
	At(19.8f, [this, Raider, Mine] { Mine->bInvulnerable = true; PlaceNear(Raider, 450.f); Weapon->PressAim(); });
	Lock(19.85f, Raider, TEXT("spine_03"));
	Play(19.85f);
	for (int32 i = 0; i < 5; ++i)
	{
		Fire(20.6f + i * 0.35f);
	}
	At(22.3f, [Raider, Player]
	{
		const UAshfallHealthComponent* Health = Raider->FindComponentByClass<UAshfallHealthComponent>();
		if (!Health->IsDead())
		{
			UE_LOG(LogFICombatTest, Display, TEXT("[AshfallCombat] raider survived the volley with %.0f, finishing"), Health->GetHealth());
			FHitResult Hit;
			Hit.ImpactPoint = Hit.Location = Raider->GetMesh()->GetSocketLocation(TEXT("spine_03"));
			Hit.BoneName = TEXT("spine_03");
			Hit.Component = Raider->GetMesh();
			UGameplayStatics::ApplyPointDamage(Raider, 500.f, (Raider->GetActorLocation() - Player->GetActorLocation()).GetSafeNormal(),
				Hit, Player->GetController(), Player, nullptr);
		}
	});
	At(22.35f, [this] { LockOn = nullptr; Weapon->ReleaseAim(); });
	Watch(22.36f, Raider, 80.f, 220.f, 60.f);
	const float Fall[] = { 22.4f, 22.55f, 22.8f, 23.2f, 24.2f, 26.5f };
	for (int32 i = 0; i < UE_ARRAY_COUNT(Fall); ++i)
	{
		Shot(Fall[i], FString::Printf(TEXT("c6_death_%d"), i));
	}
	Watch(31.f, Raider, 40.f, 190.f, 170.f);
	Shot(32.f, TEXT("c6_pool"));

	// ---- the marksman: head shot, then his fight
	At(33.f, [this, Marksman] { Weapon->Reload(); });
	At(36.f, [this, Marksman, Mine] { Mine->bInvulnerable = false; Mine->Heal(1000.f); PlaceNear(Marksman, 800.f); Weapon->PressAim(); });
	Lock(36.05f, Marksman, TEXT("head"));
	Play(36.05f);
	Shot(36.8f, TEXT("c7_aim_marksman"));
	Fire(36.9f);
	Watch(36.93f, Marksman, 90.f, 150.f, 20.f);
	Shot(36.96f, TEXT("c7_headshot_0"));
	Shot(37.05f, TEXT("c7_headshot_1"));
	Shot(37.25f, TEXT("c7_headshot_2"));
	Shot(37.8f, TEXT("c7_headshot_3"));
	At(37.9f, [this] { LockOn = nullptr; Weapon->ReleaseAim(); });
	for (int32 i = 0; i < 10; ++i)
	{
		Watch(38.f + i, Marksman, i % 2 ? -80.f : 35.f, 240.f, 50.f);
		Shot(38.4f + i, FString::Printf(TEXT("c8_fight_%d"), i));
		Play(38.5f + i);
		Shot(38.9f + i, FString::Printf(TEXT("c9_playerview_%d"), i));
	}
	At(48.2f, [this, Marksman, Mine] { Mine->bInvulnerable = true; PlaceNear(Marksman, 450.f); Weapon->PressAim(); });
	Lock(48.25f, Marksman, TEXT("head"));
	Play(48.25f);
	for (int32 i = 0; i < 4; ++i)
	{
		Fire(49.f + i * 0.4f);
	}
	At(50.8f, [this] { LockOn = nullptr; Weapon->ReleaseAim(); });
	Watch(50.85f, Marksman, -70.f, 220.f, 90.f);
	Shot(51.1f, TEXT("d0_marksman_down"));
	Shot(55.f, TEXT("d0_marksman_pool"));
	Play(55.2f);
	Shot(55.8f, TEXT("d1_aftermath"));

	// ---- a fresh raider kills the player
	At(57.f, [this, RaiderClass, Player, Mine]
	{
		const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
		FNavLocation Point;
		Player->SetActorTransform(Start, false, nullptr, ETeleportType::TeleportPhysics);
		const FVector Ahead = Start.GetLocation() + Start.GetRotation().GetForwardVector() * 450.f;
		if (Navigation && Navigation->ProjectPointToNavigation(Ahead, Point, FVector(200.f, 200.f, 200.f)))
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
			const FRotator Facing = (Start.GetLocation() - Point.Location).Rotation();
			GetWorld()->SpawnActor<ACharacter>(RaiderClass, Point.Location + FVector(0.f, 0.f, 95.f),
				FRotator(0.f, Facing.Yaw, 0.f), Params);
		}
		GetWorld()->GetFirstPlayerController()->SetControlRotation(FRotator(-8.f, Start.Rotator().Yaw, 0.f));
		Mine->bInvulnerable = false;
		Mine->RegenPerSecond = 0.f;
		Mine->Heal(1000.f);
		UGameplayStatics::ApplyDamage(Player, 88.f, nullptr, nullptr, nullptr);
	});
	Play(57.05f);
	for (int32 i = 0; i < 6; ++i)
	{
		Shot(58.f + i, FString::Printf(TEXT("e0_underfire_%d"), i));
	}
	At(65.f, [Mine, Player]
	{
		if (!Mine->IsDead())
		{
			FHitResult Hit;
			Hit.ImpactPoint = Hit.Location = Player->GetMesh()->GetSocketLocation(TEXT("spine_03"));
			Hit.BoneName = TEXT("spine_03");
			Hit.Component = Player->GetMesh();
			UGameplayStatics::ApplyPointDamage(Player, 500.f, -Player->GetActorForwardVector(), Hit, nullptr, nullptr, nullptr);
		}
	});
	Shot(65.2f, TEXT("e1_dead_0"));
	Shot(66.f, TEXT("e1_dead_1"));
	Shot(68.f, TEXT("e1_dead_2"));
	Watch(68.2f, Player, 90.f, 230.f, 90.f);
	Shot(69.f, TEXT("e1_dead_side"));
	At(70.f, [] { FPlatformMisc::RequestExit(false); });

	Steps.StableSort([](const FStep& A, const FStep& B) { return A.Time < B.Time; });
}
