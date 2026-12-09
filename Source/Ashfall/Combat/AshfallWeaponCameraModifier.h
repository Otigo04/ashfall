#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "AshfallWeaponCameraModifier.generated.h"

class UAshfallWeaponComponent;

/** Over the shoulder framing, aim zoom, shot shake and a very light lens flicker. */
UCLASS()
class ASHFALL_API UAshfallWeaponCameraModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	TWeakObjectPtr<UAshfallWeaponComponent> Weapon;

	void AddShot(float Strength);
	virtual bool ModifyCamera(float DeltaTime, struct FMinimalViewInfo& InOutPOV) override;

private:
	float Trauma = 0.f;      // 0..1, drives the jitter
	float Punch = 0.f;       // FOV and lens pulse, 0..1
	float Time = 0.f;
	FRotator Kick = FRotator::ZeroRotator;
};
