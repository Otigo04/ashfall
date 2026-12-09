#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InputCoreTypes.h"
#include "AshfallWeaponTestDriver.generated.h"

class ACameraActor;
class ACharacter;
class AAshfallShootingTarget;
class UAshfallWeaponComponent;

/**
 * Debug only. Plays a fixed script through the real input path (equip, run, aim, fire, reload, SMG, holster),
 * writes screenshots and logs measurements, then quits. Started with -AshfallWeaponTest.
 * With -AshfallTestMotion it records film strips of walking, running, firing, reloading and drawing instead.
 * With -AshfallTestCombat it plays through the enemy encounter (AshfallWeaponTestCombat.cpp).
 * With -AshfallTestHunt it measures how fast the enemies get the player in the open and in hiding (AshfallWeaponTestHunt.cpp).
 * With -AshfallTestLife it watches patrol life, a noise and the finding of a body (AshfallWeaponTestLife.cpp).
 * With -AshfallTestInventory it picks up, rearranges and loots (AshfallWeaponTestInventory.cpp).
 * With -AshfallTestHands it records close-ups of the hands, the camera views and the stop-aiming-then-run case.
 */
UCLASS(NotBlueprintable, Transient)
class AAshfallWeaponTestDriver : public AActor
{
	GENERATED_BODY()

public:
	AAshfallWeaponTestDriver();
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(Transient) TObjectPtr<UAshfallWeaponComponent> Weapon;

private:
	struct FStep
	{
		float Time;
		TFunction<void()> Run;
	};

	void Build();
	void BuildMotion();
	void BuildHands();
	void BuildCombat();
	void BuildAI();
	void BuildHunt();
	void BuildLife();
	void BuildInventory();
	/** Puts the player behind level geometry, out of sight of both. */
	void PlaceHidden(ACharacter* First, ACharacter* Second);
	ACharacter* FindEnemy(const TCHAR* Name) const;
	void ReportEnemies() const;
	void PlaceNear(ACharacter* Enemy, float Distance);
	void Film(float Time, const FString& Name, int32 Frames, float Interval);
	/** Puts the character back to the start, so long walks do not end in a wall. */
	void Home(float Time);
	void At(float Time, TFunction<void()> Run);
	void Key(float Time, FKey Key, bool bDown);
	void Tap(float Time, FKey Key);
	void View(float Time, float Yaw, float Distance = 190.f);
	void GameView(float Time);
	void Shot(float Time, const FString& Name, bool bOnNextBullet = false);
	void Capture(const FString& Name);
	void Report(const FString& Name) const;

	TArray<FStep> Steps;
	int32 Next = 0;
	float Time = 0.f;
	float Warmup = 0.f;
	bool bStarted = false;
	float ViewYaw = 0.f;
	float ViewDistance = 0.f;      // 0 = normal game camera
	FString WaitingForBullet;
	FString Directory;
	FTransform Start;

	/** Free camera follows this character instead of the player, if set. */
	TWeakObjectPtr<ACharacter> Subject;
	/** The player's view is kept on this bone, if set. */
	TWeakObjectPtr<ACharacter> LockOn;
	FName LockBone;
	float ViewLift = 0.f;

	UPROPERTY(Transient) TObjectPtr<ACameraActor> Camera;
	UPROPERTY(Transient) TObjectPtr<AAshfallShootingTarget> Target;
};
