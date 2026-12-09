// -AshfallTestLife: the calm side of the enemies. They patrol undisturbed (chats, glances), then a shot far away makes
// them listen and look, and finally one of them dies out of the other's sight so that the body has to be found.
#include "Combat/AshfallWeaponTestDriver.h"
#include "Combat/AshfallWeaponComponent.h"
#include "Combat/AshfallBodyLanguageComponent.h"
#include "Combat/AshfallHealthComponent.h"
#include "AI/AshfallAlertableInterface.h"

#include "Camera/CameraActor.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Perception/AISense_Hearing.h"

void AAshfallWeaponTestDriver::BuildLife()
{
	ACharacter* Player = Cast<ACharacter>(Weapon->GetOwner());
	ACharacter* Raider = FindEnemy(TEXT("Raider"));
	ACharacter* Marksman = FindEnemy(TEXT("Marksman"));
	UAshfallHealthComponent* Mine = Player->FindComponentByClass<UAshfallHealthComponent>();
	if (!Mine || !Raider || !Marksman)
	{
		At(1.f, [] { FPlatformMisc::RequestExit(false); });
		return;
	}
	Mine->bInvulnerable = true;
	// out of the way, behind everything
	At(0.5f, [Player]
	{
		Player->SetActorHiddenInGame(true);
		Player->SetActorEnableCollision(false);
		Player->SetActorLocation(Player->GetActorLocation() + FVector(0.f, 0.f, 3000.f), false, nullptr, ETeleportType::TeleportPhysics);
		Player->GetRootComponent()->ComponentVelocity = FVector::ZeroVector;
		Player->CustomTimeDilation = 0.f;
	});
	for (float T = 0.25f; T < 118.f; T += 0.25f)
	{
		At(T, [this] { ReportEnemies(); });
	}
	// a close-up of whoever is talking or pointing, every few seconds
	// the hand signals and a head turn, seen from the front
	const EAshfallGesture Gestures[] = { EAshfallGesture::Point, EAshfallGesture::Advance, EAshfallGesture::Halt, EAshfallGesture::Talk, EAshfallGesture::None };
	float When = 1.f;
	for (ACharacter* Who : { Raider, Marksman })
	{
		for (const EAshfallGesture Gesture : Gestures)
		{
			At(When, [this, Who, Gesture]
			{
				Subject = Who;
				ViewYaw = 20.f;
				ViewDistance = 270.f;
				ViewLift = 45.f;
				UAshfallBodyLanguageComponent* Language = Who->FindComponentByClass<UAshfallBodyLanguageComponent>();
				const FVector Ahead = Who->GetActorLocation() + Who->GetActorForwardVector() * 500.f;
				if (Gesture == EAshfallGesture::None)
				{
					Language->LookAtPoint(Who->GetActorLocation() + Who->GetActorRightVector() * 500.f + FVector(0.f, 0.f, 60.f), 2.f);
				}
				else
				{
					Language->PlayGesture(Gesture, Ahead - Who->GetActorRightVector() * 250.f, 1.4f);
				}
			});
			Shot(When + 0.9f, FString::Printf(TEXT("gesture_%s_%d"), Who == Raider ? TEXT("raider") : TEXT("marksman"),
				static_cast<int32>(Gesture)));
			When += 2.2f;
		}
	}
	for (int32 i = 8; i < 28; ++i)
	{
		ACharacter* Who = i % 2 ? Raider : Marksman;
		At(4.f + i * 2.5f - 0.4f, [this, Who] { Subject = Who; ViewYaw = 20.f; ViewDistance = 330.f; ViewLift = 40.f; });
		Shot(4.f + i * 2.5f, FString::Printf(TEXT("life_%02d"), i));
	}
	// a noise, as if something fell over
	At(76.f, [this, Player, Marksman]
	{
		const FVector Where = Marksman->GetActorLocation() + Marksman->GetActorRightVector() * 700.f;
		UAISense_Hearing::ReportNoiseEvent(this, Where, 1.f, Player, 5000.f);
	});
	// one of them drops where the other will come across him
	At(96.f, [Raider, Marksman]
	{
		Raider->SetActorLocation(Marksman->GetActorLocation() + Marksman->GetActorForwardVector() * 500.f, false, nullptr,
			ETeleportType::TeleportPhysics);
		UGameplayStatics::ApplyDamage(Raider, 100000.f, nullptr, nullptr, nullptr);
	});
	At(118.f, [] { FPlatformMisc::RequestExit(false); });
	Steps.StableSort([](const FStep& A, const FStep& B) { return A.Time < B.Time; });
}
