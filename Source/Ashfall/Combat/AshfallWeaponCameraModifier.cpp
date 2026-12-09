#include "Combat/AshfallWeaponCameraModifier.h"
#include "Combat/AshfallWeaponComponent.h"
#include "Combat/AshfallWeaponDefinition.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

void UAshfallWeaponCameraModifier::AddShot(float Strength)
{
	Trauma = FMath::Min(1.f, Trauma + 0.55f * Strength);
	Punch = FMath::Min(1.f, Punch + 0.8f * Strength);
	Kick.Pitch += 0.30f * Strength;
	Kick.Roll += FMath::FRandRange(-0.55f, 0.55f) * Strength;
}

bool UAshfallWeaponCameraModifier::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	const UAshfallWeaponComponent* Component = Weapon.Get();
	if (!Component || !CameraOwner || CameraOwner->GetViewTarget() != Component->GetOwner())
	{
		return false;
	}
	const ACharacter* Character = Cast<ACharacter>(Component->GetOwner());
	if (!Character)
	{
		return false;
	}

	Time += DeltaTime;
	Trauma = FMath::Max(0.f, Trauma - DeltaTime * 4.2f);
	Punch = FMath::FInterpTo(Punch, 0.f, DeltaTime, 14.f);
	Kick = FMath::RInterpTo(Kick, FRotator::ZeroRotator, DeltaTime, 13.f);

	const float Armed = Component->GetArmedAlpha();
	const float Aim = FMath::SmoothStep(0.f, 1.f, Component->GetAimAlpha());

	// the position comes from UAshfallShoulderViewComponent; the weapon only narrows the lens while aiming
	if (const UAshfallWeaponDefinition* Definition = Component->GetWeapon())
	{
		InOutPOV.FOV = FMath::Lerp(InOutPOV.FOV, Definition->AimFOV, Aim * Armed);
	}

	// motion blur smears the whole picture with every shake, so keep it low while armed
	if (Armed > 0.5f)
	{
		InOutPOV.PostProcessSettings.bOverride_MotionBlurAmount = true;
		InOutPOV.PostProcessSettings.MotionBlurAmount = 0.08f;
		InOutPOV.PostProcessBlendWeight = 1.f;
	}

	// shake: short, tight, decays within a quarter second
	const float Amount = Trauma * Trauma;
	const FRotator Jitter(
		FMath::PerlinNoise1D(Time * 31.f) * 1.15f * Amount,
		FMath::PerlinNoise1D(Time * 29.f + 17.3f) * 0.95f * Amount,
		FMath::PerlinNoise1D(Time * 37.f + 51.7f) * 1.4f * Amount);
	InOutPOV.Rotation += Jitter + Kick;
	InOutPOV.Location += FRotationMatrix(InOutPOV.Rotation).GetUnitAxis(EAxis::X) * -2.2f * Punch;
	InOutPOV.FOV += 1.1f * Punch;

	if (Punch > 0.01f)
	{
		InOutPOV.PostProcessSettings.bOverride_SceneFringeIntensity = true;
		InOutPOV.PostProcessSettings.SceneFringeIntensity = 1.0f * Punch;
		InOutPOV.PostProcessSettings.bOverride_VignetteIntensity = true;
		InOutPOV.PostProcessSettings.VignetteIntensity = 0.4f + 0.14f * Punch;
		InOutPOV.PostProcessBlendWeight = 1.f;
	}
	return false;
}
