#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "AshfallWeaponDefinition.generated.h"

class UAnimSequence;
class USkeletalMesh;
class UStaticMesh;
class USoundBase;

UENUM(BlueprintType)
enum class EAshfallWeaponStance : uint8
{
	Pistol,
	Rifle
};

/** One key of the weapon's own movement during a reload, added on top of ReloadPose. */
USTRUCT(BlueprintType)
struct FAshfallMotionKey
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motion") float Time = 0.f;
	/** Chest space: X forward, Y right, Z up (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motion") FVector Offset = FVector::ZeroVector;
	/** Around the weapon: pitch raises the muzzle, negative roll turns the right side up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Motion") FRotator Rotation = FRotator::ZeroRotator;
};

/** Which hand mesh the support hand shows. */
enum class EAshfallHandPose : uint8 { Support, Mag, Charge, Num };

/** Everything one firearm needs: meshes, animations, sounds and tuning values (DA_Weapon_*). */
UCLASS(BlueprintType)
class ASHFALL_API UAshfallWeaponDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") EAshfallWeaponStance Stance = EAshfallWeaponStance::Pistol;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") TObjectPtr<USkeletalMesh> Mesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") TObjectPtr<UStaticMesh> MagazineMesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon") TObjectPtr<UStaticMesh> CasingMesh;

	/** Grip placement relative to the right hand bone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attach") FVector AttachLocation = FVector(-7.012f, 2.049f, 0.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attach") FVector AttachForward = FVector(-1.f, 0.f, 0.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attach") FVector AttachUp = FVector(0.f, 0.f, 1.f);

	// Animations of the weapon itself (made in Blender)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon Animation") TObjectPtr<UAnimSequence> FireAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon Animation") TObjectPtr<UAnimSequence> FireLastAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon Animation") TObjectPtr<UAnimSequence> ReloadAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon Animation") TObjectPtr<UAnimSequence> ReloadEmptyAnim;

	// Character animations (mannequin skeleton). The arms are posed in code (see "Hold Pose"),
	// these clips drive legs, hips, spine and head.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character Animation") TObjectPtr<UAnimSequence> CharRelaxedIdle;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character Animation") TObjectPtr<UAnimSequence> CharAimIdle;
	/** 8 directions, clockwise: F, FR, R, BR, B, BL, L, FL. Walk / run with the weapon down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character Animation") TArray<TObjectPtr<UAnimSequence>> RelaxedWalk;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character Animation") TArray<TObjectPtr<UAnimSequence>> RelaxedJog;
	/** Same order. Strafing while aiming or shooting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character Animation") TArray<TObjectPtr<UAnimSequence>> Walk;
	/** Ground speed the walk / jog clips were authored for; the play rate follows the real speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character Animation") float WalkClipSpeed = 300.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character Animation") float JogClipSpeed = 600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character Animation") float CrouchClipSpeed = 250.f;

	// ---- Hold poses: weapon transform relative to the base of the neck, X forward, Y right, Z up.
	/** Only used by two handed weapons; a pistol hangs in the swinging hand when it is not raised. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hold Pose") FTransform RelaxedPose;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hold Pose") FTransform RunPose;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hold Pose") FTransform AimPose;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hold Pose") FTransform ReloadPose;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hold Pose") FTransform DrawPose;

	// ---- Hands: transform of the hand bone in weapon space for each grip. Written by setup_animpolish_ue.py
	// from SourceArt/Weapons/hand_fit.json, together with the matching hand meshes SM_PC_Hands_<Style><HandSet>*.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Support Hand") FName HandSet = TEXT("Pistol");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Support Hand") FTransform SupportHand;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Support Hand") FTransform MagHand;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Support Hand") FTransform ChargeHand;
	/** Right trigger finger: knuckle and bend axis in hand_r bone space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Support Hand") FVector TriggerKnuckle = FVector(-7.f, -0.84f, 0.05f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Support Hand") FVector TriggerAxis = FVector(0.f, -0.2f, -0.98f);
	/** The support hand pulls the old magazine out (long magazines) instead of letting it drop free. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Support Hand") bool bHandPullsMagazine = false;
	/** The slide or charging handle is pulled back between these two times, as in the weapon's reload animation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Support Hand") float ChargeStartTime = 1.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Support Hand") float ChargeEndTime = 1.4f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Support Hand") float ChargePull = 4.f;
	/** Where the fresh magazine comes from, relative to the base of the neck. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Support Hand") FVector BeltPoint = FVector(14.f, -16.f, -48.f);

	/** Visual recoil per degree of kick: centimetres back, degrees of muzzle climb. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil") float KickBack = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil") float KickClimb = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character Animation") TObjectPtr<UAnimSequence> CrouchIdle;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character Animation") TObjectPtr<UAnimSequence> CrouchWalk;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character Animation") TObjectPtr<UAnimSequence> Fall;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") TArray<TObjectPtr<USoundBase>> FireSounds;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") TObjectPtr<USoundBase> DryFireSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") TObjectPtr<USoundBase> MagOutSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") TObjectPtr<USoundBase> MagInSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") TObjectPtr<USoundBase> SlideSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound") TObjectPtr<USoundBase> EquipSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ammo") int32 MagazineSize = 17;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ammo") int32 ReserveAmmo = 68;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fire") bool bAutomatic = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fire") float FireInterval = 0.14f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fire") float Damage = 34.f;
	/** Noise a shot makes (Noise.Gunshot.*); range and loudness come from the noise profile. Empty = Noise.Gunshot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fire", meta = (Categories = "Noise.Gunshot")) FGameplayTag NoiseTag;

	// Spread: half angle of the shot cone in degrees. The crosshair is drawn from exactly this value.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread") float HipSpread = 3.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread") float AimSpread = 0.9f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread") float HipBloom = 0.9f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread") float AimBloom = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread") float MaxBloom = 3.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread") float BloomRecovery = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread") float MoveSpread = 1.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spread") float AirSpread = 3.f;

	// Recoil in degrees
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil") float RecoilPitchHip = 1.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil") float RecoilPitchAim = 1.1f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil") float RecoilYaw = 0.45f;
	/** Share of the climb that settles back on its own. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil") float RecoilReturn = 0.65f;
	/** Visual kick of arms and weapon in degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil") float ArmKick = 9.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recoil") float CameraShake = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera") float AimFOV = 62.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fire") float FlashScale = 1.f;

	// Reload timeline in seconds, matched to CharReload and ReloadAnim
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") float ReloadDuration = 2.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") float MagOutTime = 0.27f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") float MagDropTime = 0.46f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") float MagInHandTime = 0.66f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") float MagHandoverTime = 0.99f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") float MagSeatTime = 1.12f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") float SlideTime = 1.45f;
	/** Weapon space offset of the magazine bone when the weapon animation takes the magazine back. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") FVector MagHandoverOffset = FVector(-1.33f, 0.f, -8.4f);
	/** Weapon space offset of the magazine bone at the moment it is let go. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") FVector MagDropOffset = FVector(-2.65f, 0.f, -16.8f);

	/** How much the weapon is in its reload pose, 0..1. */
	float ReloadWeight(float Time) const
	{
		return Time < 0.f ? 0.f
			: FMath::SmoothStep(0.f, 0.22f, Time) * (1.f - FMath::SmoothStep(ReloadDuration - 0.3f, ReloadDuration, Time));
	}

	EAshfallHandPose ReloadHandPose(float Time) const
	{
		if (Time >= ChargeStartTime - 0.1f && Time <= ChargeEndTime + 0.08f)
		{
			return EAshfallHandPose::Charge;
		}
		const float Grab = bHandPullsMagazine ? MagOutTime - 0.06f : MagOutTime + 0.08f;
		return (Time >= Grab && Time <= MagSeatTime + 0.07f) ? EAshfallHandPose::Mag : EAshfallHandPose::Support;
	}

	/** Jolts and tilts of the weapon while reloading; empty = the weapon only holds ReloadPose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Reload") TArray<FAshfallMotionKey> ReloadMotion;

	void SampleReloadMotion(float Time, FVector& Offset, FVector& PitchYawRoll) const
	{
		Offset = PitchYawRoll = FVector::ZeroVector;
		const int32 Count = ReloadMotion.Num();
		if (Time < 0.f || Count < 2 || Time <= ReloadMotion[0].Time || Time >= ReloadMotion[Count - 1].Time)
		{
			return;
		}
		int32 i = 1;
		while (ReloadMotion[i].Time < Time)
		{
			++i;
		}
		const FAshfallMotionKey& A = ReloadMotion[i - 1];
		const FAshfallMotionKey& B = ReloadMotion[i];
		const float Span = FMath::Max(B.Time - A.Time, 0.001f);
		const float Alpha = (Time - A.Time) / Span;
		auto Turn = [](const FRotator& R) { return FVector(R.Pitch, R.Yaw, R.Roll); };
		// Catmull-Rom tangents: the weapon keeps its momentum through the keys
		auto Slope = [&](int32 k, bool bTurn)
		{
			if (k <= 0 || k >= Count - 1)
			{
				return FVector::ZeroVector;
			}
			const FAshfallMotionKey& P = ReloadMotion[k - 1];
			const FAshfallMotionKey& N = ReloadMotion[k + 1];
			const FVector Delta = bTurn ? Turn(N.Rotation) - Turn(P.Rotation) : N.Offset - P.Offset;
			return Delta / FMath::Max(N.Time - P.Time, 0.001f);
		};
		Offset = FMath::CubicInterp(A.Offset, Slope(i - 1, false) * Span, B.Offset, Slope(i, false) * Span, Alpha);
		PitchYawRoll = FMath::CubicInterp(Turn(A.Rotation), Slope(i - 1, true) * Span, Turn(B.Rotation),
			Slope(i, true) * Span, Alpha);
	}
};
