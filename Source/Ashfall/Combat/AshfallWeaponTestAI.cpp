// -AshfallTestAI: both enemies fight a player who cannot die. Logs state, speed and ammo four times a second so that
// time spent running and shots fired can be measured.
#include "Combat/AshfallWeaponTestDriver.h"
#include "Combat/AshfallWeaponComponent.h"
#include "Combat/AshfallHealthComponent.h"
#include "AI/AshfallAIDebugComponent.h"
#include "AI/AshfallAlertableInterface.h"

#include "GameFramework/Character.h"

void AAshfallWeaponTestDriver::BuildAI()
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
	Mine->bInvulnerable = true;
	for (float T = 0.25f; T < 66.f; T += 0.25f)
	{
		At(T, [this] { ReportEnemies(); });
	}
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
	// the overlay is part of what is checked; a shot from the spawn point lets them hear something first
	At(0.5f, [Player]
	{
		if (UAshfallAIDebugComponent* Debug = Player->FindComponentByClass<UAshfallAIDebugComponent>())
		{
			Debug->SetDebugEnabled(true);
		}
	});
	Shot(1.2f, TEXT("ai_calm"));
	At(1.5f, [this] { Weapon->PressFire(); });
	At(1.6f, [this] { Weapon->ReleaseFire(); });
	Shot(3.f, TEXT("ai_noise"));
	Shot(5.3f, TEXT("ai_alerted"));

	// first position, then a second one from another side
	At(4.f, [this, Raider] { PlaceNear(Raider, 900.f); });
	At(5.f, Warn);
	At(36.f, [this, Marksman] { PlaceNear(Marksman, 1000.f); });
	At(36.5f, Warn);
	for (int32 i = 0; i < 12; ++i)
	{
		Shot(8.1f + i * 5.f, FString::Printf(TEXT("ai_%02d"), i));
	}
	At(66.f, [] { FPlatformMisc::RequestExit(false); });
	Steps.StableSort([](const FStep& A, const FStep& B) { return A.Time < B.Time; });
}
