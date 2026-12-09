#include "Combat/AshfallWeaponTestDriver.h"
#include "Combat/AshfallShootingTarget.h"
#include "Combat/AshfallWeaponComponent.h"
#include "Combat/AshfallWeaponDefinition.h"
#include "Combat/AshfallHealthComponent.h"
#include "EngineUtils.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogFITest, Log, All);

AAshfallWeaponTestDriver::AAshfallWeaponTestDriver()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void AAshfallWeaponTestDriver::At(float When, TFunction<void()> Run)
{
	Steps.Add({ When, MoveTemp(Run) });
}

void AAshfallWeaponTestDriver::Key(float When, FKey InKey, bool bDown)
{
	At(When, [this, InKey, bDown]
	{
		if (APlayerController* Controller = GetWorld()->GetFirstPlayerController())
		{
			Controller->InputKey(FInputKeyEventArgs::CreateSimulated(InKey, bDown ? IE_Pressed : IE_Released,
				bDown ? 1.f : 0.f));
		}
	});
}

void AAshfallWeaponTestDriver::Tap(float When, FKey InKey)
{
	Key(When, InKey, true);
	Key(When + 0.07f, InKey, false);
}

void AAshfallWeaponTestDriver::View(float When, float Yaw, float Distance)
{
	At(When, [this, Yaw, Distance] { ViewYaw = Yaw; ViewDistance = Distance; });
}

void AAshfallWeaponTestDriver::GameView(float When)
{
	At(When, [this] { ViewDistance = 0.f; });
}

void AAshfallWeaponTestDriver::Shot(float When, const FString& Name, bool bOnNextBullet)
{
	At(When, [this, Name, bOnNextBullet]
	{
		if (bOnNextBullet)
		{
			WaitingForBullet = Name;
		}
		else
		{
			Capture(Name);
		}
	});
}

void AAshfallWeaponTestDriver::Capture(const FString& Name)
{
	FScreenshotRequest::RequestScreenshot(Directory / (Name + TEXT(".png")), true, false);
	Report(Name);
}

void AAshfallWeaponTestDriver::Report(const FString& Name) const
{
	const ACharacter* Character = Cast<ACharacter>(Weapon->GetOwner());
	const APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	const UAshfallWeaponDefinition* Definition = Weapon->GetWeapon();
	FString Text = FString::Printf(TEXT("%-22s weapon=%s ammo=%d/%d aim=%.2f spread=%.2fdeg/%.0fpx reload=%.2f"),
		*Name, Definition ? *Definition->GetName() : TEXT("none"), Weapon->GetAmmo(), Weapon->GetReserve(),
		Weapon->GetAimAlpha(), Weapon->GetSpread(), Weapon->GetSpreadRadiusPixels(), Weapon->GetReloadTime());
	const UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance();
	Text += FString::Printf(TEXT(" anim=%s yaw=%.0f speed=%.0f hits=%d"), Anim ? *Anim->GetClass()->GetName() : TEXT("?"),
		Character->GetActorRotation().Yaw, Character->GetVelocity().Size2D(), Target ? Target->Hits : -1);
	Text += FString::Printf(TEXT(" crouched=%d falling=%d montage=%s"), Character->bIsCrouched ? 1 : 0,
		Character->GetCharacterMovement()->IsFalling() ? 1 : 0,
		Anim && Anim->GetCurrentActiveMontage() ? *Anim->GetCurrentActiveMontage()->GetName() : TEXT("-"));
	const USkeletalMeshComponent* Mesh = Weapon->GetWeaponMesh();
	if (Definition && Mesh && Controller)
	{
		const FVector Forward = Mesh->GetForwardVector();
		const FRotator Barrel = Forward.Rotation();
		const FRotator Control = Controller->GetControlRotation();
		const FTransform ActorSpace = Character->GetActorTransform();
		const FVector Muzzle = ActorSpace.InverseTransformPosition(Mesh->GetSocketLocation(TEXT("muzzle")));
		const FVector Eject = Mesh->GetComponentTransform().InverseTransformPosition(
			Mesh->GetSocketLocation(TEXT("eject")));
		const FVector Local = Mesh->GetComponentTransform().InverseTransformPosition(
			Mesh->GetSocketLocation(TEXT("muzzle")));
		const FVector LeftPalm = Mesh->GetComponentTransform().InverseTransformPosition(
			Character->GetMesh()->GetSocketTransform(TEXT("hand_l")).TransformPosition(FVector(7.521f, -2.529f, 0.f)));
		Text += FString::Printf(TEXT(" barrelErr(yaw=%.1f pitch=%.1f) up=%.2f muzzleActor=(%s) muzzleGun=(%s)")
			TEXT(" ejectGun=(%s) leftPalmGun=(%s)"),
			FMath::FindDeltaAngleDegrees(Control.Yaw, Barrel.Yaw),
			FMath::FindDeltaAngleDegrees(FRotator::NormalizeAxis(Control.Pitch), Barrel.Pitch),
			Mesh->GetUpVector().Z, *Muzzle.ToCompactString(), *Local.ToCompactString(), *Eject.ToCompactString(),
			*LeftPalm.ToCompactString());
	}
	UE_LOG(LogFITest, Display, TEXT("[AshfallTest] %s"), *Text);
}

void AAshfallWeaponTestDriver::Build()
{
	// pistol: hold, run, aim, single shots
	Shot(1.0f, TEXT("01_hip_idle"));
	View(1.3f, 90.f);   Shot(1.8f, TEXT("02_side_idle"));
	View(2.0f, -35.f);  Shot(2.5f, TEXT("03_front_idle"));
	GameView(2.7f);
	Key(3.0f, EKeys::W, true);   Shot(3.9f, TEXT("04_run_game"));
	View(4.0f, 90.f, 230.f);     Shot(4.35f, TEXT("05_run_side"));
	Key(4.4f, EKeys::W, false);
	GameView(4.45f);
	Key(4.6f, EKeys::S, true);   Key(5.5f, EKeys::S, false);
	Key(6.0f, EKeys::RightMouseButton, true);
	Shot(7.0f, TEXT("06_aim"));
	Shot(7.1f, TEXT("07_fire_flash"), true);
	Tap(7.15f, EKeys::LeftMouseButton);
	Shot(7.22f, TEXT("08_after_shot"));
	Tap(7.6f, EKeys::LeftMouseButton);
	Tap(7.9f, EKeys::LeftMouseButton);
	Tap(8.2f, EKeys::LeftMouseButton);
	Tap(8.5f, EKeys::LeftMouseButton);
	Shot(9.3f, TEXT("09_holes"));
	View(9.5f, 90.f, 150.f);     Shot(10.0f, TEXT("10_side_aim"));
	Shot(10.1f, TEXT("11_side_fire"), true);
	Tap(10.15f, EKeys::LeftMouseButton);
	Shot(10.2f, TEXT("12_side_kick"));
	View(10.6f, -50.f, 140.f);   Shot(11.0f, TEXT("13_front_aim"));
	Key(11.1f, EKeys::RightMouseButton, false);

	// pistol reload
	View(11.3f, -60.f, 150.f);
	Tap(11.8f, EKeys::R);
	Shot(12.15f, TEXT("14_reload_magout"));
	Shot(12.45f, TEXT("15_reload_belt"));
	Shot(12.68f, TEXT("16_reload_newmag"));
	Shot(12.78f, TEXT("16b_reload_arrive"));
	Shot(12.84f, TEXT("16c_reload_handover"));
	Shot(12.92f, TEXT("17_reload_insert"));
	Shot(13.22f, TEXT("18_reload_slide"));
	Shot(14.3f, TEXT("19_reload_done"));

	// empty the pistol: slide stays back, dry click reloads
	GameView(14.4f);
	Key(14.5f, EKeys::RightMouseButton, true);
	for (int32 Index = 0; Index < 18; ++Index)
	{
		Tap(15.0f + Index * 0.18f, EKeys::LeftMouseButton);
	}
	View(18.7f, 90.f, 100.f);    Shot(19.0f, TEXT("20_empty_slide"));
	Tap(19.1f, EKeys::LeftMouseButton);
	Shot(19.8f, TEXT("21_auto_reload"));
	Key(21.2f, EKeys::RightMouseButton, false);

	// SMG
	GameView(21.3f);
	Tap(21.5f, EKeys::Q);
	Shot(23.5f, TEXT("22_smg_hip"));
	View(23.6f, 90.f);           Shot(24.1f, TEXT("23_smg_side"));
	View(24.2f, -35.f);          Shot(24.7f, TEXT("24_smg_front"));
	GameView(24.8f);
	Key(25.0f, EKeys::W, true);  Shot(25.7f, TEXT("25_smg_run"));
	View(25.75f, 90.f, 230.f);   Shot(26.05f, TEXT("26_smg_run_side"));
	Key(26.1f, EKeys::W, false);
	GameView(26.15f);
	Key(26.2f, EKeys::S, true);  Key(26.9f, EKeys::S, false);
	Key(27.3f, EKeys::RightMouseButton, true);
	Shot(28.2f, TEXT("27_smg_aim"));
	Key(28.3f, EKeys::LeftMouseButton, true);
	Shot(28.65f, TEXT("28_smg_burst"), true);
	Key(29.1f, EKeys::LeftMouseButton, false);
	Shot(29.2f, TEXT("29_smg_after"));
	View(29.5f, 90.f, 160.f);    Shot(30.0f, TEXT("30_smg_side_aim"));
	Key(30.1f, EKeys::LeftMouseButton, true);
	Shot(30.3f, TEXT("31_smg_side_fire"), true);
	Key(30.6f, EKeys::LeftMouseButton, false);
	Key(30.8f, EKeys::RightMouseButton, false);
	View(31.0f, -60.f, 160.f);
	Tap(31.6f, EKeys::R);
	Shot(31.95f, TEXT("32_smg_magout"));
	Shot(32.20f, TEXT("33_smg_belt"));
	Shot(32.55f, TEXT("34_smg_newmag"));
	Shot(32.64f, TEXT("34b_smg_handover"));
	Shot(32.72f, TEXT("35_smg_insert"));
	Shot(33.12f, TEXT("36_smg_charge"));
	Shot(34.2f, TEXT("37_smg_done"));

	// holster
	GameView(34.3f);
	Tap(34.5f, EKeys::H);
	Shot(36.0f, TEXT("38_holstered"));
	View(36.1f, -35.f);          Shot(36.6f, TEXT("39_holstered_front"));

	// draw again and shoot into the floor to check decals and impact effects up close
	GameView(36.7f);
	Tap(36.8f, EKeys::H);
	Key(38.0f, EKeys::W, true);  Key(38.05f, EKeys::W, false);
	At(38.2f, [this]
	{
		APlayerController* Controller = GetWorld()->GetFirstPlayerController();
		Target->Destroy();
		Target = nullptr;
		Controller->SetControlRotation(FRotator(-24.f, Controller->GetControlRotation().Yaw, 0.f));
	});
	Key(38.4f, EKeys::RightMouseButton, true);
	Tap(39.0f, EKeys::LeftMouseButton);
	Tap(39.3f, EKeys::LeftMouseButton);
	Tap(39.6f, EKeys::LeftMouseButton);
	Shot(39.9f, TEXT("40_floor_impact"), true);
	Tap(39.95f, EKeys::LeftMouseButton);
	Shot(40.03f, TEXT("41_floor_dust"));
	Shot(41.2f, TEXT("42_floor_holes"));
	Key(41.3f, EKeys::RightMouseButton, false);
	Shot(43.5f, TEXT("43_hip_crosshair"));
	// hip fire, crouch, jump and dodge roll while armed (the existing character abilities must keep working)
	Key(44.0f, EKeys::LeftMouseButton, true);
	Shot(44.4f, TEXT("44_hip_fire"), true);
	Key(44.7f, EKeys::LeftMouseButton, false);
	Key(47.0f, EKeys::LeftControl, true);
	View(47.1f, 90.f, 190.f);     Shot(47.8f, TEXT("45_crouch"));
	Key(47.9f, EKeys::W, true);   Shot(48.4f, TEXT("46_crouch_walk"));
	Key(48.5f, EKeys::W, false);
	Key(48.6f, EKeys::RightMouseButton, true); Shot(49.2f, TEXT("47_crouch_aim"));
	Key(49.3f, EKeys::RightMouseButton, false);
	Key(49.5f, EKeys::LeftControl, false);
	Tap(50.6f, EKeys::SpaceBar);  Shot(50.95f, TEXT("48_jump"));
	Tap(52.2f, EKeys::C);         Shot(52.55f, TEXT("49_dodge"));
	Tap(52.65f, EKeys::LeftMouseButton);
	Shot(52.8f, TEXT("50_dodge_no_fire"));
	Shot(54.5f, TEXT("51_after_dodge"));
	// run and gun
	GameView(54.6f);
	Key(55.0f, EKeys::A, true);   Key(55.2f, EKeys::LeftMouseButton, true);
	Shot(55.8f, TEXT("52_strafe_fire"), true);
	View(55.9f, 40.f, 230.f);     Shot(56.2f, TEXT("53_strafe_fire_front"));
	Key(56.4f, EKeys::LeftMouseButton, false); Key(56.4f, EKeys::A, false);
	At(58.0f, [] { FPlatformMisc::RequestExit(false); });

	Steps.StableSort([](const FStep& A, const FStep& B) { return A.Time < B.Time; });
}

void AAshfallWeaponTestDriver::Film(float When, const FString& Name, int32 Frames, float Interval)
{
	for (int32 Index = 0; Index < Frames; ++Index)
	{
		Shot(When + Index * Interval, FString::Printf(TEXT("%s_%02d"), *Name, Index));
	}
}

void AAshfallWeaponTestDriver::Home(float When)
{
	At(When, [this]
	{
		ACharacter* Character = Cast<ACharacter>(Weapon->GetOwner());
		Character->SetActorLocation(Start.GetLocation(), false, nullptr, ETeleportType::TeleportPhysics);
		Character->SetActorRotation(Start.GetRotation());
		Character->GetCharacterMovement()->StopMovementImmediately();
		GetWorld()->GetFirstPlayerController()->SetControlRotation(FRotator(-3.f, Start.Rotator().Yaw, 0.f));
	});
}

void AAshfallWeaponTestDriver::BuildMotion()
{
	// two weapons, same programme: idle, walk, run, aim, fire, reload
	const TCHAR* Prefix[2] = { TEXT("p"), TEXT("s") };
	float T = 0.5f;
	for (int32 Gun = 0; Gun < 2; ++Gun)
	{
		auto Name = [&](const TCHAR* Part) { return FString::Printf(TEXT("%s_%s"), Prefix[Gun], Part); };
		Home(T);
		View(T, 90.f, 190.f);      Shot(T + 1.0f, Name(TEXT("a_idle_side")));
		View(T + 1.1f, 35.f, 190.f); Shot(T + 1.6f, Name(TEXT("a_idle_front")));
		T += 1.7f;
		// walk
		View(T, 90.f, 220.f);
		Key(T, EKeys::W, true);    Film(T + 0.8f, Name(TEXT("b_walk")), 8, 0.1f);
		Shot(T + 1.7f, Name(TEXT("b_walkspeed")));
		Key(T + 1.8f, EKeys::W, false);
		T += 2.2f;
		// run
		Home(T);
		Key(T + 0.1f, EKeys::LeftShift, true);
		Key(T + 0.1f, EKeys::W, true);   Film(T + 0.9f, Name(TEXT("c_run")), 8, 0.07f);
		View(T + 1.5f, 30.f, 220.f);     Shot(T + 1.7f, Name(TEXT("c_runfront")));
		Key(T + 1.8f, EKeys::W, false);
		Key(T + 1.8f, EKeys::LeftShift, false);
		T += 2.4f;
		// run in the normal game camera
		Home(T);
		GameView(T);
		Key(T + 0.2f, EKeys::LeftShift, true);
		Key(T + 0.2f, EKeys::W, true);   Shot(T + 1.0f, Name(TEXT("c_rungame")));
		Key(T + 1.1f, EKeys::W, false);
		Key(T + 1.1f, EKeys::LeftShift, false);
		T += 1.6f;
		// aim and fire
		Home(T);
		View(T, 90.f, 150.f);
		Key(T + 0.1f, EKeys::RightMouseButton, true);
		Film(T + 0.15f, Name(TEXT("d_raise")), 4, 0.07f);
		Shot(T + 1.0f, Name(TEXT("d_aim_side")));
		View(T + 1.1f, -45.f, 150.f);    Shot(T + 1.6f, Name(TEXT("d_aim_front")));
		View(T + 1.7f, 90.f, 120.f);
		Key(T + 2.2f, EKeys::LeftMouseButton, true);
		Film(T + 2.2f, Name(TEXT("e_fire")), 8, 0.034f);
		Key(T + 2.5f, EKeys::LeftMouseButton, false);
		Shot(T + 3.0f, Name(TEXT("e_settled")));
		// strafe while aiming
		View(T + 3.1f, 30.f, 220.f);
		Key(T + 3.2f, EKeys::A, true);   Film(T + 3.8f, Name(TEXT("f_strafe")), 4, 0.16f);
		Key(T + 4.5f, EKeys::A, false);
		GameView(T + 4.6f);              Shot(T + 5.0f, Name(TEXT("f_aimgame")));
		Key(T + 5.1f, EKeys::RightMouseButton, false);
		T += 5.8f;
		// reload, once seen from the front left
		Home(T);
		View(T, -50.f, 140.f);
		Tap(T + 1.0f, EKeys::R);         Film(T + 1.08f, Name(TEXT("g_reload")), 16, 0.135f);
		T += 3.8f;
		// next weapon
		Home(T);
		View(T, -35.f, 190.f);
		if (Gun == 0)
		{
			Tap(T + 0.3f, EKeys::Q);     Film(T + 0.35f, Name(TEXT("h_draw")), 6, 0.09f);
			T += 1.6f;
		}
	}
	// back to empty hands: the unarmed walk and run
	GameView(T);
	Tap(T + 0.2f, EKeys::H);
	Home(T + 0.4f);
	View(T + 0.5f, 90.f, 220.f);
	Key(T + 1.0f, EKeys::W, true);   Film(T + 1.8f, TEXT("u_walk"), 4, 0.17f);
	Shot(T + 2.5f, TEXT("u_walkspeed"));
	Key(T + 2.6f, EKeys::LeftShift, true);  Film(T + 3.3f, TEXT("u_run"), 4, 0.1f);
	Shot(T + 3.7f, TEXT("u_runspeed"));
	Key(T + 3.8f, EKeys::W, false);
	Key(T + 3.8f, EKeys::LeftShift, false);
	At(T + 5.0f, [] { FPlatformMisc::RequestExit(false); });

	Steps.StableSort([](const FStep& A, const FStep& B) { return A.Time < B.Time; });
}

void AAshfallWeaponTestDriver::BuildHands()
{
	const TCHAR* Prefix[2] = { TEXT("p"), TEXT("s") };
	float T = 0.5f;
	for (int32 Gun = 0; Gun < 2; ++Gun)
	{
		auto Name = [&](const TCHAR* Part) { return FString::Printf(TEXT("%s_%s"), Prefix[Gun], Part); };
		auto Around = [&](float& At_, const TCHAR* Part, float Distance)
		{
			const TPair<const TCHAR*, float> Sides[] = { { TEXT("right"), 90.f }, { TEXT("left"), -90.f },
				{ TEXT("front"), -30.f }, { TEXT("back"), 150.f } };
			for (const auto& Side : Sides)
			{
				View(At_, Side.Value, Distance);
				Shot(At_ + 0.25f, FString::Printf(TEXT("%s_%s_%s"), Prefix[Gun], Part, Side.Key));
				At_ += 0.3f;
			}
		};
		Home(T);
		T += 0.8f;
		Around(T, TEXT("a_down"), 70.f);
		Key(T, EKeys::RightMouseButton, true);
		T += 0.6f;
		Around(T, TEXT("b_aim"), 70.f);
		// lower again, seen from the front left
		View(T, -55.f, 110.f);
		Key(T + 0.4f, EKeys::RightMouseButton, false);
		Film(T + 0.42f, Name(TEXT("c_lower")), 6, 0.05f);
		T += 1.2f;
		View(T, -55.f, 110.f);
		Key(T + 0.3f, EKeys::RightMouseButton, true);
		Film(T + 0.31f, Name(TEXT("d_raise")), 6, 0.035f);
		Key(T + 0.9f, EKeys::RightMouseButton, false);
		T += 1.6f;
		Home(T);
		View(T, -50.f, 85.f);
		Tap(T + 0.8f, EKeys::R);
		Film(T + 0.86f, Name(TEXT("e_reload")), 24, 0.092f);
		T += 3.6f;
		// walking, close
		Home(T);
		View(T, -60.f, 110.f);
		Key(T + 0.1f, EKeys::W, true);
		Film(T + 0.7f, Name(TEXT("f_walk")), 6, 0.11f);
		Key(T + 1.5f, EKeys::W, false);
		T += 2.0f;
		// aim, shoot, let go and run away: the stance has to end at once
		Home(T);
		GameView(T);
		Key(T + 0.2f, EKeys::RightMouseButton, true);
		Tap(T + 0.7f, EKeys::LeftMouseButton);
		Key(T + 0.9f, EKeys::RightMouseButton, false);
		Key(T + 0.95f, EKeys::LeftShift, true);
		Key(T + 0.95f, EKeys::W, true);
		Shot(T + 1.45f, Name(TEXT("g_run_after_aim")));
		Key(T + 1.6f, EKeys::W, false);
		Key(T + 1.6f, EKeys::LeftShift, false);
		// same without shift: walking speed right away
		Home(T + 2.0f);
		Tap(T + 2.5f, EKeys::LeftMouseButton);
		Key(T + 2.7f, EKeys::W, true);
		Shot(T + 3.8f, Name(TEXT("g_walk_after_hipfire")));
		Key(T + 3.9f, EKeys::W, false);
		T += 4.4f;
		if (Gun == 0)
		{
			Home(T);
			Tap(T + 0.3f, EKeys::Q);
			T += 1.4f;
		}
	}
	// camera: three distances, both shoulders, aiming from the left
	Home(T);
	GameView(T);
	Shot(T + 0.8f, TEXT("v_view1"));
	Tap(T + 1.0f, EKeys::V);     Shot(T + 1.9f, TEXT("v_view2"));
	Tap(T + 2.1f, EKeys::V);     Shot(T + 3.0f, TEXT("v_view0"));
	Tap(T + 3.2f, EKeys::V);     Shot(T + 4.1f, TEXT("v_view1_again"));
	Tap(T + 4.3f, EKeys::X);     Shot(T + 5.2f, TEXT("x_left"));
	Key(T + 5.4f, EKeys::RightMouseButton, true);
	Shot(T + 6.2f, TEXT("x_left_aim"));
	Key(T + 6.3f, EKeys::RightMouseButton, false);
	Tap(T + 6.5f, EKeys::H);
	Shot(T + 7.5f, TEXT("x_left_unarmed"));
	Tap(T + 7.7f, EKeys::X);     Shot(T + 8.6f, TEXT("x_right_unarmed"));
	Tap(T + 8.8f, EKeys::V);     Shot(T + 9.7f, TEXT("v_far_unarmed"));
	At(T + 10.5f, [] { FPlatformMisc::RequestExit(false); });

	Steps.StableSort([](const FStep& A, const FStep& B) { return A.Time < B.Time; });
}

void AAshfallWeaponTestDriver::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ACharacter* Character = Weapon ? Cast<ACharacter>(Weapon->GetOwner()) : nullptr;
	APlayerController* Controller = GetWorld()->GetFirstPlayerController();
	if (!Character || !Controller)
	{
		return;
	}

	if (!bStarted)
	{
		Warmup += DeltaSeconds;
		bool bCompiling = false;
#if WITH_EDITOR
		bCompiling = GShaderCompilingManager && GShaderCompilingManager->IsCompiling();
#endif
		if (Warmup < 8.f || (bCompiling && Warmup < 240.f))
		{
			return;
		}
		bStarted = true;
		if (!FParse::Value(FCommandLine::Get(), TEXT("AshfallTestDir="), Directory))
		{
			Directory = FPaths::ProjectSavedDir() / TEXT("WeaponTest");
		}

		// free distance around the start, then put a steel target straight ahead
		const FVector Eye = Character->GetActorLocation() + FVector(0.f, 0.f, 20.f);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallWeaponTest), false, Character);
		for (int32 Yaw = 0; Yaw < 360; Yaw += 45)
		{
			FHitResult Hit;
			const FVector End = Eye + FRotator(0.f, Yaw, 0.f).Vector() * 6000.f;
			const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Eye, End, ECC_Visibility, Params);
			UE_LOG(LogFITest, Display, TEXT("[AshfallTest] free yaw=%d dist=%.0f %s"), Yaw, bHit ? Hit.Distance : 6000.f,
				bHit && Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("-"));
		}
		float Yaw = Character->GetActorRotation().Yaw;
		FParse::Value(FCommandLine::Get(), TEXT("AshfallTestYaw="), Yaw);
		const FVector Forward = FRotator(0.f, Yaw, 0.f).Vector();
		Character->SetActorRotation(FRotator(0.f, Yaw, 0.f));
		Controller->SetControlRotation(FRotator(-3.f, Yaw, 0.f));
		FVector Spot = Character->GetActorLocation() + Forward * 650.f;
		FHitResult Floor;
		if (GetWorld()->LineTraceSingleByChannel(Floor, Spot, Spot - FVector(0.f, 0.f, 500.f), ECC_Visibility, Params))
		{
			Spot = Floor.ImpactPoint;
		}
		Target = GetWorld()->SpawnActor<AAshfallShootingTarget>(Spot, FRotator(0.f, Yaw + 180.f, 0.f));
		if (Target)
		{
			Target->Health = 100000.f;
		}
		UE_LOG(LogFITest, Display, TEXT("[AshfallTest] start after %.1fs at %s"), Warmup,
			*Character->GetActorLocation().ToString());
		Start = Character->GetActorTransform();
		const bool bMotion = FParse::Param(FCommandLine::Get(), TEXT("AshfallTestMotion"));
		const bool bHands = FParse::Param(FCommandLine::Get(), TEXT("AshfallTestHands"));
		const bool bCombat = FParse::Param(FCommandLine::Get(), TEXT("AshfallTestCombat"));
		const bool bAI = FParse::Param(FCommandLine::Get(), TEXT("AshfallTestAI"));
		const bool bHunt = FParse::Param(FCommandLine::Get(), TEXT("AshfallTestHunt"));
		const bool bLife = FParse::Param(FCommandLine::Get(), TEXT("AshfallTestLife"));
		const bool bInventory = FParse::Param(FCommandLine::Get(), TEXT("AshfallTestInventory"));
		if (!bCombat && !bAI && !bHunt && !bLife && !bInventory)
		{
			// the other scripts measure the player alone
			for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
			{
				const UAshfallHealthComponent* Health = It->FindComponentByClass<UAshfallHealthComponent>();
				if (Health && Health->Team != 0)
				{
					It->Destroy();
				}
			}
		}
		if (bMotion || bHands || bCombat || bAI || bHunt || bLife || bInventory)
		{
			if (Target)
			{
				Target->Destroy();   // it stands in the running lane
				Target = nullptr;
			}
			if (bCombat)
			{
				BuildCombat();
			}
			else if (bInventory)
			{
				BuildInventory();
			}
			else if (bLife)
			{
				BuildLife();
			}
			else if (bHunt)
			{
				BuildHunt();
			}
			else if (bAI)
			{
				BuildAI();
			}
			else if (bHands)
			{
				BuildHands();
			}
			else
			{
				BuildMotion();
			}
		}
		else
		{
			Build();
		}
		return;
	}

	// aim at the target plate while the test is not moving the camera itself
	if (Target && Weapon->IsAiming() && Weapon->GetShotAge() > 0.5f)
	{
		FVector Eye;
		FRotator Rotation;
		Controller->GetPlayerViewPoint(Eye, Rotation);
		if (ViewDistance <= 0.f)
		{
			const FVector Plate = Target->GetActorLocation() + FVector(0.f, 0.f, 134.f);
			Controller->SetControlRotation((Plate - Eye).Rotation());
		}
	}

	if (LockOn.IsValid() && ViewDistance <= 0.f)
	{
		FVector Eye;
		FRotator Rotation;
		Controller->GetPlayerViewPoint(Eye, Rotation);
		Controller->SetControlRotation((LockOn->GetMesh()->GetSocketLocation(LockBone) - Eye).Rotation());
	}

	Time += DeltaSeconds;
	if (ViewDistance > 0.f)
	{
		if (!Camera)
		{
			Camera = GetWorld()->SpawnActor<ACameraActor>();
			Camera->GetCameraComponent()->SetFieldOfView(55.f);
			Camera->GetCameraComponent()->bConstrainAspectRatio = false;
			// test only: fill light so that hands and weapon can be judged in dark scenes
			UPointLightComponent* Fill = NewObject<UPointLightComponent>(Camera);
			Fill->SetMobility(EComponentMobility::Movable);
			Fill->SetupAttachment(Camera->GetRootComponent());
			Fill->SetIntensityUnits(ELightUnits::Candelas);
			Fill->SetIntensity(6.f);
			Fill->SetAttenuationRadius(500.f);
			Fill->SetCastShadows(false);
			Fill->RegisterComponent();
		}
		FVector Focus = Character->GetActorLocation() + FVector(0.f, 0.f, 38.f);
		if (Weapon->GetWeapon())
		{
			// close views look at the hands, wide views at the whole figure
			const float Share = ViewDistance < 100.f ? 1.f : ViewDistance < 180.f ? 0.8f : 0.35f;
			Focus = FMath::Lerp(Focus, Weapon->GetWeaponMesh()->GetComponentLocation(), Share);
		}
		float Facing = Character->GetActorRotation().Yaw;
		if (Subject.IsValid())
		{
			// follow the pelvis: a ragdoll leaves its capsule behind
			Focus = Subject->GetMesh()->GetSocketLocation(TEXT("pelvis")) + FVector(0.f, 0.f, 15.f + ViewLift * 0.15f);
			if (ViewDistance < 100.f)
			{
				Focus = Subject->GetMesh()->GetSocketLocation(TEXT("head"));
			}
			Facing = Subject->GetActorRotation().Yaw;
		}
		const FVector Offset = FRotator(0.f, Facing + ViewYaw, 0.f).Vector() * ViewDistance * 1.35f;
		FVector Position = Focus + FVector(Offset.X, Offset.Y, ViewDistance * 0.15f + (ViewDistance < 100.f ? 0.f : ViewLift));
		if (Subject.IsValid())
		{
			FHitResult Wall;
			if (GetWorld()->LineTraceSingleByObjectType(Wall, Focus, Position, FCollisionObjectQueryParams(ECC_WorldStatic)))
			{
				Position = Wall.ImpactPoint + (Focus - Position).GetSafeNormal() * 12.f;
			}
		}
		Camera->SetActorLocationAndRotation(Position, (Focus - Position).Rotation());
		if (Controller->GetViewTarget() != Camera)
		{
			Controller->SetViewTarget(Camera);
		}
	}
	else if (Controller->GetViewTarget() != Character)
	{
		Controller->SetViewTarget(Character);
	}

	if (!WaitingForBullet.IsEmpty() && Weapon->GetShotAge() < KINDA_SMALL_NUMBER)
	{
		Capture(WaitingForBullet);
		WaitingForBullet.Empty();
	}
	while (Next < Steps.Num() && Steps[Next].Time <= Time)
	{
		Steps[Next].Run();
		++Next;
	}
}
