#include "Combat/AshfallWeaponComponent.h"
#include "Combat/AshfallBodyLanguageInterface.h"
#include "AI/AshfallAlertableInterface.h"
#include "EngineUtils.h"
#include "UI/AshfallCrosshairWidget.h"
#include "Combat/AshfallShootingTarget.h"
#include "Combat/AshfallWeaponAnimInstance.h"
#include "Combat/AshfallWeaponCameraModifier.h"
#include "Combat/AshfallWeaponDefinition.h"
#include "Combat/AshfallWeaponFX.h"
#include "Combat/AshfallWeaponTestDriver.h"
#include "Player/AshfallGaitInterface.h"

#include "Animation/AnimSequence.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Perception/AISense_Hearing.h"
#include "Audio/AshfallAudioSubsystem.h"
#include "Sound/SoundBase.h"

namespace
{
	const FName HandRight(TEXT("hand_r"));
	const FName HandLeft(TEXT("hand_l"));
	const FName MuzzleBone(TEXT("muzzle"));
	const FName EjectBone(TEXT("eject"));
	template <typename T>
	T* Load(const TCHAR* Path)
	{
		return LoadObject<T>(nullptr, Path, nullptr, LOAD_NoWarn);
	}
}

UAshfallWeaponComponent::UAshfallWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UAshfallWeaponComponent::BeginPlay()
{
	Super::BeginPlay();
	Character = Cast<ACharacter>(GetOwner());
	if (!Character || !Character->GetMesh())
	{
		SetComponentTickEnabled(false);
		return;
	}

	if (Loadout.IsEmpty())
	{
		for (const TCHAR* Path : { TEXT("/Game/Ashfall/Weapons/Firearms/Pistol/DA_Weapon_Pistol.DA_Weapon_Pistol"),
			TEXT("/Game/Ashfall/Weapons/Firearms/SMG/DA_Weapon_SMG.DA_Weapon_SMG") })
		{
			if (UAshfallWeaponDefinition* Definition = Load<UAshfallWeaponDefinition>(Path))
			{
				Loadout.Add(Definition);
			}
		}
	}
	for (const UAshfallWeaponDefinition* Definition : Loadout)
	{
		FAshfallAmmo& Entry = Ammo.AddDefaulted_GetRef();
		if (Definition)
		{
			Entry.Magazine = Definition->MagazineSize;
			Entry.Reserve = Definition->ReserveAmmo;
		}
	}

	if (UAshfallHealthComponent* Health = Character->FindComponentByClass<UAshfallHealthComponent>())
	{
		Health->OnDamaged.AddUniqueDynamic(this, &UAshfallWeaponComponent::HandleOwnerDamaged);
		Health->OnDeath.AddUniqueDynamic(this, &UAshfallWeaponComponent::HandleOwnerDeath);
	}

	USkeletalMeshComponent* Body = Character->GetMesh();
	const TArray<UActorComponent*> Gaits = Character->GetComponentsByInterface(UAshfallGaitInterface::StaticClass());
	Gait = Gaits.Num() ? Gaits[0] : nullptr;
	const TArray<UActorComponent*> Languages = Character->GetComponentsByInterface(UAshfallBodyLanguageInterface::StaticClass());
	BodyLanguage = Languages.Num() ? Languages[0] : nullptr;

	WeaponMesh = NewObject<USkeletalMeshComponent>(Character, TEXT("AshfallWeaponMesh"));
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMesh->SetupAttachment(Body, HandRight);
	WeaponMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	WeaponMesh->RegisterComponent();
	WeaponMesh->SetHiddenInGame(true);
	if (!Loadout.IsEmpty() && Loadout[0])
	{
		WeaponMesh->SetSkeletalMesh(Loadout[0]->Mesh);   // the muzzle bone must exist before things attach to it
	}

	HandMagazine = NewObject<UStaticMeshComponent>(Character, TEXT("AshfallHandMagazine"));
	HandMagazine->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HandMagazine->SetupAttachment(Body, HandLeft);   // rides in the hand exactly as the hand mesh was fitted
	HandMagazine->RegisterComponent();
	HandMagazine->SetHiddenInGame(true);

	auto MakeFlash = [this](const TCHAR* Name, const TCHAR* MeshPath, float Radial)
	{
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Character, Name);
		Mesh->SetStaticMesh(Load<UStaticMesh>(MeshPath));
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->bReceivesDecals = false;
		Mesh->SetupAttachment(WeaponMesh, MuzzleBone);
		Mesh->RegisterComponent();
		Mesh->SetHiddenInGame(true);
		if (UMaterialInterface* Material = Load<UMaterialInterface>(
			TEXT("/Game/Ashfall/Weapons/Shared/M_FX_MuzzleFlash.M_FX_MuzzleFlash")))
		{
			Mesh->CreateDynamicMaterialInstance(0, Material)->SetScalarParameterValue(TEXT("Radial"), Radial);
		}
		return Mesh;
	};
	Flash = MakeFlash(TEXT("AshfallMuzzleFlash"),
		TEXT("/Game/Ashfall/Weapons/Shared/SM_FX_MuzzleFlash.SM_FX_MuzzleFlash"), 0.f);
	FlashStar = MakeFlash(TEXT("AshfallMuzzleStar"),
		TEXT("/Game/Ashfall/Weapons/Shared/SM_FX_MuzzleStar.SM_FX_MuzzleStar"), 1.f);

	FlashLight = NewObject<UPointLightComponent>(Character, TEXT("AshfallMuzzleLight"));
	FlashLight->SetupAttachment(WeaponMesh, MuzzleBone);
	FlashLight->SetMobility(EComponentMobility::Movable);
	FlashLight->SetIntensityUnits(ELightUnits::Candelas);
	FlashLight->SetIntensity(0.f);
	FlashLight->SetAttenuationRadius(650.f);
	FlashLight->SetLightColor(FLinearColor(1.f, 0.62f, 0.28f));
	FlashLight->SetCastShadows(false);
	FlashLight->RegisterComponent();
	FlashLight->SetVisibility(false);

	FActorSpawnParameters Params;
	Params.Owner = Character;
	FX = GetWorld()->SpawnActor<AAshfallWeaponFX>(Params);

	// draw the flash once at pin size, otherwise the very first shot has none while its pipeline state compiles
	for (UStaticMeshComponent* Mesh : { Flash.Get(), FlashStar.Get() })
	{
		Mesh->SetRelativeScale3D(FVector(0.001f));
		Mesh->SetHiddenInGame(false);
	}
	FlashTime = -1.f;

	FindHands();
	if (bStartArmed && !Loadout.IsEmpty())
	{
		Equip(0);
	}

#if !UE_BUILD_SHIPPING
	// scripted self test with screenshots: -AshfallWeaponTest -AshfallTestDir=<folder>
	if (FParse::Param(FCommandLine::Get(), TEXT("AshfallWeaponTest")) && Character->IsPlayerControlled())
	{
		AAshfallWeaponTestDriver* Driver = GetWorld()->SpawnActor<AAshfallWeaponTestDriver>(Params);
		Driver->Weapon = this;
	}
#endif
}

void UAshfallWeaponComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Widget)
	{
		Widget->RemoveFromParent();
	}
	if (FX)
	{
		FX->Destroy();
	}
	Super::EndPlay(Reason);
}

bool UAshfallWeaponComponent::IsLocalPlayer() const
{
	return Character && Character->IsPlayerControlled() && Character->IsLocallyControlled();
}

void UAshfallWeaponComponent::PlayCue(USoundBase* Sound, float Volume, float Pitch, EAshfallSoundCategory Category) const
{
	if (!Sound || !Character)
	{
		return;
	}
	// from the gun itself, so every shot and click can be located by ear
	const FVector Location = WeaponMesh && !WeaponMesh->bHiddenInGame
		? WeaponMesh->GetSocketLocation(Category == EAshfallSoundCategory::Gunshot ? MuzzleBone : NAME_None)
		: Character->GetActorLocation();
	UAshfallAudioSubsystem::Play(this, Sound, Location, Category, Volume, Pitch);
}

// ---------------------------------------------------------------------------------------------- damage and death
void UAshfallWeaponComponent::HandleOwnerDamaged(const FAshfallDamageInfo& Info)
{
	const FVector Local = Character->GetActorTransform().InverseTransformVectorNoScale(Info.Direction);
	const float Strength = FlinchStrength * FMath::Clamp(Info.Amount / 30.f, 0.4f, 1.6f) * 30.f;
	// a hit from the front throws the chest back, a hit from the side turns it
	FlinchVelocity += FVector2D(Local.X < 0.f ? 1.f : -0.7f, Local.Y + FMath::FRandRange(-0.4f, 0.4f)) * Strength;
	Bloom += 1.2f;
}

void UAshfallWeaponComponent::HandleOwnerDeath(const FAshfallDamageInfo& Info)
{
	bDead = true;
	ReleaseFire();
	ReleaseAim();
	bFireQueued = false;
	DropWeapon();
	if (Widget)
	{
		Widget->SetVisibility(ESlateVisibility::Collapsed);
	}
	SetArmedInput(false);
	SetComponentTickEnabled(false);
}

void UAshfallWeaponComponent::DropWeapon()
{
	if (!Character || Slot == INDEX_NONE || Dropped)
	{
		return;
	}
	CancelReload();
	Flash->SetHiddenInGame(true);
	FlashStar->SetHiddenInGame(true);
	FlashLight->SetVisibility(false);

	// the gun mesh has no physics asset, so it rides on a small simulated box
	const FBoxSphereBounds Bounds = WeaponMesh->CalcBounds(FTransform::Identity);
	Dropped = NewObject<UBoxComponent>(Character);
	Dropped->SetBoxExtent(Bounds.BoxExtent.ComponentMax(FVector(2.f)));
	Dropped->SetWorldTransform(FTransform(WeaponMesh->GetComponentQuat(),
		WeaponMesh->GetComponentTransform().TransformPosition(Bounds.Origin)));
	Dropped->SetCollisionProfileName(TEXT("PhysicsActor"));
	Dropped->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Dropped->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Dropped->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	Dropped->RegisterComponent();
	Dropped->SetSimulatePhysics(true);
	WeaponMesh->AttachToComponent(Dropped, FAttachmentTransformRules::KeepWorldTransform);
	Dropped->SetPhysicsLinearVelocity(Character->GetVelocity() + FVector(0.f, 0.f, 120.f) + FMath::VRand() * 80.f);
	Dropped->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 260.f);
	SetGripHands(nullptr);
	OnDropped.Broadcast(Loadout[Slot], Ammo[Slot].Magazine, Dropped, WeaponMesh);
	Slot = INDEX_NONE;
}

// ---------------------------------------------------------------------------------------------- slots and ammunition
UActorComponent* UAshfallWeaponComponent::AmmoSource() const
{
	if (!CachedAmmoSource.IsValid() && GetOwner())
	{
		for (UActorComponent* Candidate : GetOwner()->GetComponentsByInterface(UAshfallAmmoSourceInterface::StaticClass()))
		{
			if (IAshfallAmmoSourceInterface::Execute_SuppliesWeapons(Candidate))
			{
				CachedAmmoSource = Candidate;
				break;
			}
		}
	}
	return CachedAmmoSource.Get();
}

void UAshfallWeaponComponent::SetSlotWeapon_Implementation(int32 Index, UAshfallWeaponDefinition* Weapon, int32 Loaded, FName Caliber)
{
	if (Index < 0 || bDead)
	{
		return;
	}
	while (Loadout.Num() <= Index) { Loadout.Add(nullptr); }
	if (Ammo.Num() < Loadout.Num()) { Ammo.SetNum(Loadout.Num()); }
	if (Calibers.Num() < Loadout.Num()) { Calibers.SetNum(Loadout.Num()); }

	const bool bInHand = Slot == Index;
	const bool bSame = Loadout[Index] == Weapon;
	if (bInHand && !bSame)
	{
		Holster();
	}
	Loadout[Index] = Weapon;
	Ammo[Index].Magazine = Loaded;
	Calibers[Index] = Caliber;
	if (bInHand && !bSame && Weapon)
	{
		Equip(Index);
	}
}

int32 UAshfallWeaponComponent::GetSlotLoaded_Implementation(int32 Index) const
{
	return Ammo.IsValidIndex(Index) ? Ammo[Index].Magazine : 0;
}

void UAshfallWeaponComponent::EquipAny(int32 Preferred)
{
	if (Loadout.IsValidIndex(Preferred) && Loadout[Preferred])
	{
		Equip(Preferred);
		return;
	}
	for (int32 i = 0; i < Loadout.Num(); ++i)
	{
		if (Loadout[i])
		{
			Equip(i);
			return;
		}
	}
}

// ---------------------------------------------------------------------------------------------- local player setup
void UAshfallWeaponComponent::SetupLocalPlayer()
{
	APlayerController* Controller = Cast<APlayerController>(Character->GetController());
	if (!Controller || !Controller->IsLocalController() || !Controller->PlayerCameraManager || !Character->InputComponent)
	{
		return;
	}
	BindInput(Controller);

	Widget = CreateWidget<UAshfallCrosshairWidget>(Controller, UAshfallCrosshairWidget::StaticClass());
	if (Widget)
	{
		Widget->Weapon = this;
		Widget->SetVisibility(ESlateVisibility::HitTestInvisible);
		Widget->AddToViewport(20);
	}
	Camera = Cast<UAshfallWeaponCameraModifier>(
		Controller->PlayerCameraManager->AddNewCameraModifier(UAshfallWeaponCameraModifier::StaticClass()));
	if (Camera)
	{
		Camera->Weapon = this;
	}
	bLocalReady = true;
}

void UAshfallWeaponComponent::BindInput(APlayerController* Controller)
{
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(Character->InputComponent);
	if (!Input)
	{
		return;
	}
	auto Action = [this](const TCHAR* Name)
	{
		UInputAction* Result = NewObject<UInputAction>(this, Name);
		Result->ValueType = EInputActionValueType::Boolean;
		return Result;
	};
	FireAction = Action(TEXT("IA_WeaponFire"));
	AimAction = Action(TEXT("IA_WeaponAim"));
	ReloadAction = Action(TEXT("IA_WeaponReload"));
	SwitchAction = Action(TEXT("IA_WeaponSwitch"));
	HolsterAction = Action(TEXT("IA_WeaponHolster"));

	SlotContext = NewObject<UInputMappingContext>(this);
	SlotContext->MapKey(SwitchAction, EKeys::Q);
	SlotContext->MapKey(HolsterAction, EKeys::H);
	SlotContext->MapKey(SwitchAction, EKeys::Gamepad_FaceButton_Top);
	SlotContext->MapKey(HolsterAction, EKeys::Gamepad_DPad_Down);

	// higher priority than IMC_Combat, so the mouse buttons stop punching / blocking while a gun is out
	ArmedContext = NewObject<UInputMappingContext>(this);
	ArmedContext->MapKey(FireAction, EKeys::LeftMouseButton);
	ArmedContext->MapKey(AimAction, EKeys::RightMouseButton);
	ArmedContext->MapKey(ReloadAction, EKeys::R);
	ArmedContext->MapKey(FireAction, EKeys::Gamepad_RightTrigger);
	ArmedContext->MapKey(AimAction, EKeys::Gamepad_LeftTrigger);
	ArmedContext->MapKey(ReloadAction, EKeys::Gamepad_FaceButton_Left);

	Input->BindAction(FireAction, ETriggerEvent::Started, this, &UAshfallWeaponComponent::InputFireStarted);
	Input->BindAction(FireAction, ETriggerEvent::Completed, this, &UAshfallWeaponComponent::ReleaseFire);
	Input->BindAction(FireAction, ETriggerEvent::Canceled, this, &UAshfallWeaponComponent::ReleaseFire);
	Input->BindAction(AimAction, ETriggerEvent::Started, this, &UAshfallWeaponComponent::InputAimStarted);
	Input->BindAction(AimAction, ETriggerEvent::Completed, this, &UAshfallWeaponComponent::ReleaseAim);
	Input->BindAction(AimAction, ETriggerEvent::Canceled, this, &UAshfallWeaponComponent::ReleaseAim);
	Input->BindAction(ReloadAction, ETriggerEvent::Started, this, &UAshfallWeaponComponent::Reload);
	Input->BindAction(SwitchAction, ETriggerEvent::Started, this, &UAshfallWeaponComponent::SwitchWeapon);
	Input->BindAction(HolsterAction, ETriggerEvent::Started, this, &UAshfallWeaponComponent::ToggleHolster);

	if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Controller->GetLocalPlayer()))
	{
		Subsystem->AddMappingContext(SlotContext, 5);
	}
	SetArmedInput(Slot != INDEX_NONE);
}

void UAshfallWeaponComponent::SetArmedInput(bool bArmed)
{
	const APlayerController* Controller = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	if (!Controller || !ArmedContext)
	{
		return;
	}
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Controller->GetLocalPlayer()))
	{
		if (bArmed && !Subsystem->HasMappingContext(ArmedContext))
		{
			Subsystem->AddMappingContext(ArmedContext, 10);
		}
		else if (!bArmed)
		{
			Subsystem->RemoveMappingContext(ArmedContext);
		}
	}
}

// ---------------------------------------------------------------------------------------------- equip
UAshfallWeaponDefinition* UAshfallWeaponComponent::GetWeapon() const
{
	return Loadout.IsValidIndex(Slot) ? Loadout[Slot].Get() : nullptr;
}

int32 UAshfallWeaponComponent::GetAmmo() const
{
	return Ammo.IsValidIndex(Slot) ? Ammo[Slot].Magazine : 0;
}

int32 UAshfallWeaponComponent::GetReserve() const
{
	if (!Ammo.IsValidIndex(Slot))
	{
		return 0;
	}
	UActorComponent* Source = !bInfiniteReserve && Calibers.IsValidIndex(Slot) && !Calibers[Slot].IsNone() ? AmmoSource() : nullptr;
	return Source ? IAshfallAmmoSourceInterface::Execute_CountAmmo(Source, Calibers[Slot]) : Ammo[Slot].Reserve;
}

void UAshfallWeaponComponent::Equip(int32 NewSlot)
{
	if (!Character || bDead || NewSlot == Slot || !Loadout.IsValidIndex(NewSlot) || !Loadout[NewSlot])
	{
		return;
	}
	CancelReload();
	LastSlot = NewSlot;
	const UAshfallWeaponDefinition* Definition = Loadout[NewSlot];
	USkeletalMeshComponent* Body = Character->GetMesh();
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();

	if (Slot == INDEX_NONE)
	{
		UnarmedAnimClass = Body->GetAnimClass();
		bSavedOrient = Movement->bOrientRotationToMovement;
		SavedTurnRate = Movement->RotationRate.Yaw;
		Body->SetAnimInstanceClass(UAshfallWeaponAnimInstance::StaticClass());
	}
	Slot = NewSlot;
	SetGripHands(Definition);
	const FTransform InHand = Definition->MagHand.Inverse();
	HandMagazine->SetRelativeLocationAndRotation(InHand.GetLocation(), InHand.GetRotation());

	WeaponMesh->SetSkeletalMesh(Definition->Mesh);
	const FQuat Rotation = FRotationMatrix::MakeFromXZ(Definition->AttachForward, Definition->AttachUp).ToQuat();
	WeaponMesh->SetRelativeLocationAndRotation(Definition->AttachLocation, Rotation);
	WeaponMesh->SetHiddenInGame(false);
	WeaponMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	if (Ammo[Slot].Magazine == 0 && Definition->FireLastAnim && Definition->Stance == EAshfallWeaponStance::Pistol)
	{
		WeaponMesh->SetAnimation(Definition->FireLastAnim);
		WeaponMesh->SetPosition(Definition->FireLastAnim->GetPlayLength(), false);
	}
	else if (Definition->FireAnim)
	{
		WeaponMesh->SetAnimation(Definition->FireAnim);
		WeaponMesh->SetPosition(Definition->FireAnim->GetPlayLength(), false);
	}
	HandMagazine->SetStaticMesh(Definition->MagazineMesh);

	EquipTime = 0.f;
	Bloom = 0.f;
	bFireQueued = false;
	PlayCue(Definition->EquipSound, 0.7f);
	SetArmedInput(true);
}

void UAshfallWeaponComponent::SwitchWeapon()
{
	if (Slot == INDEX_NONE)
	{
		EquipAny(LastSlot);
		return;
	}
	for (int32 i = 1; i < Loadout.Num(); ++i)
	{
		const int32 Next = (Slot + i) % Loadout.Num();
		if (Loadout[Next])
		{
			Equip(Next);
			return;
		}
	}
}

void UAshfallWeaponComponent::ToggleHolster()
{
	if (Slot == INDEX_NONE)
	{
		EquipAny(LastSlot);
	}
	else
	{
		Holster();
	}
}

void UAshfallWeaponComponent::Holster()
{
	if (!Character || Slot == INDEX_NONE)
	{
		return;
	}
	CancelReload();
	PlayCue(GetWeapon()->EquipSound, 0.5f, 0.85f);
	Slot = INDEX_NONE;
	bFireHeld = bFireQueued = bAimHeld = false;
	RaiseHold = RaisedAlpha = 0.f;
	PendingRecoil = FVector2D::ZeroVector;
	RecoilToReturn = 0.f;

	WeaponMesh->SetHiddenInGame(true);
	Flash->SetHiddenInGame(true);
	FlashStar->SetHiddenInGame(true);
	FlashLight->SetVisibility(false);
	if (UnarmedAnimClass)
	{
		Character->GetMesh()->SetAnimInstanceClass(UnarmedAnimClass);
	}
	SetGripHands(nullptr);
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	Movement->bOrientRotationToMovement = bSavedOrient;
	Movement->bUseControllerDesiredRotation = false;
	Movement->RotationRate.Yaw = SavedTurnRate;
	SetMoveLimit(TEXT("Weapon.Aim"), 0.f);
	SetMoveLimit(TEXT("Weapon.Fire"), 0.f);
	SetArmedInput(false);
}

void UAshfallWeaponComponent::FindHands()
{
	TArray<UStaticMeshComponent*> Parts;
	Character->GetComponents(Parts);
	for (UStaticMeshComponent* Part : Parts)
	{
		UStaticMesh* Mesh = Part->GetStaticMesh();
		FString Style = Mesh ? Mesh->GetName() : FString();
		if (!Style.RemoveFromStart(TEXT("SM_PC_Hands_")))
		{
			continue;
		}
		const bool bRight = Style.EndsWith(TEXT("_Hand_R"));
		if (!Style.RemoveFromEnd(bRight ? TEXT("_Hand_R") : TEXT("_Hand_L")) || (Style != TEXT("Bare") && Style != TEXT("Gloves")))
		{
			continue;
		}
		FAshfallHandPart& Hand = Hands.AddDefaulted_GetRef();
		Hand.Part = Part;
		Hand.Open = Mesh;
		Hand.Style = Style;
		Hand.bRight = bRight;
	}
}

void UAshfallWeaponComponent::SetGripHands(const UAshfallWeaponDefinition* Definition)
{
	if (TriggerFinger)
	{
		TriggerFinger->DestroyComponent();
		TriggerFinger = nullptr;
	}
	for (FAshfallHandPart& Hand : Hands)
	{
		Hand.Poses.Reset();
		if (!Definition)
		{
			Hand.Part->SetStaticMesh(Hand.Open);
			continue;
		}
		auto Mesh = [&](const TCHAR* Variant)
		{
			const FString Name = FString::Printf(TEXT("SM_PC_Hands_%s%s%s_Hand_%s"), *Hand.Style,
				*Definition->HandSet.ToString(), Variant, Hand.bRight ? TEXT("R") : TEXT("L"));
			return Load<UStaticMesh>(*FString::Printf(
				TEXT("/Game/Ashfall/Characters/Player/PlayerCharacter/Meshes/%s.%s"), *Name, *Name));
		};
		if (!Hand.bRight)
		{
			Hand.Poses = { Mesh(TEXT("Support")), Mesh(TEXT("Mag")), Mesh(TEXT("Charge")) };
			continue;
		}
		Hand.Poses = { Mesh(TEXT("Trigger")) };
		Hand.Part->SetStaticMesh(Hand.Poses[0] ? Hand.Poses[0].Get() : Hand.Open.Get());
		if (UStaticMesh* Finger = Mesh(TEXT("Finger")); Finger && !TriggerFinger)
		{
			TriggerFinger = NewObject<UStaticMeshComponent>(Character);
			TriggerFinger->SetStaticMesh(Finger);
			TriggerFinger->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			TriggerFinger->SetupAttachment(Hand.Part);
			TriggerFinger->RegisterComponent();
		}
	}
	TickHands();
}

void UAshfallWeaponComponent::TickHands()
{
	const UAshfallWeaponDefinition* Definition = GetWeapon();
	if (!Definition)
	{
		return;
	}
	// a lowered pistol leaves the left hand free; otherwise it takes the shape of what it is holding
	const bool bSignalling = BodyLanguage && !IsReloading()
		&& IAshfallBodyLanguageInterface::Execute_GetBodyLanguage(BodyLanguage).GestureWeight > 0.4f;
	const bool bHolding = !bSignalling && (Definition->Stance == EAshfallWeaponStance::Rifle ? EquipTime > 0.25f
		: FMath::Max(FMath::SmoothStep(0.f, 1.f, RaisedAlpha), Definition->ReloadWeight(ReloadTime)) > 0.5f);
	const EAshfallHandPose Pose = IsReloading() ? Definition->ReloadHandPose(ReloadTime) : EAshfallHandPose::Support;
	for (const FAshfallHandPart& Hand : Hands)
	{
		if (Hand.bRight || !Hand.Poses.IsValidIndex(static_cast<int32>(Pose)))
		{
			continue;
		}
		UStaticMesh* Wanted = bHolding && Hand.Poses[static_cast<int32>(Pose)]
			? Hand.Poses[static_cast<int32>(Pose)].Get() : Hand.Open.Get();
		if (Hand.Part->GetStaticMesh() != Wanted)
		{
			Hand.Part->SetStaticMesh(Wanted);
		}
	}
}

void UAshfallWeaponComponent::TickTrigger(float DeltaTime)
{
	const UAshfallWeaponDefinition* Definition = GetWeapon();
	if (!TriggerFinger || !Definition)
	{
		return;
	}
	const bool bPulled = !IsReloading() && (bFireHeld || ShotAge < 0.1f);
	TriggerAngle = FMath::FInterpTo(TriggerAngle, bPulled ? TriggerPullDegrees : 0.f, DeltaTime, 30.f);
	// bend around the knuckle, not around the wrist
	const FQuat Bend(Definition->TriggerAxis.GetSafeNormal(), FMath::DegreesToRadians(TriggerAngle));
	TriggerFinger->SetRelativeLocationAndRotation(
		Definition->TriggerKnuckle - Bend.RotateVector(Definition->TriggerKnuckle), Bend);
}

void UAshfallWeaponComponent::SetMoveLimit(FName Source, float MaxSpeed)
{
	if (!Gait)
	{
		return;
	}
	if (MaxSpeed > 0.f)
	{
		IAshfallGaitInterface::Execute_SetSpeedLimit(Gait, Source, MaxSpeed);
	}
	else
	{
		IAshfallGaitInterface::Execute_ClearSpeedLimit(Gait, Source);
	}
}

// ---------------------------------------------------------------------------------------------- input
void UAshfallWeaponComponent::PressFire()
{
	if (Slot == INDEX_NONE)
	{
		return;
	}
	bFireHeld = true;
	bFireQueued = true;   // keeps the stance up until the shot is out
}

void UAshfallWeaponComponent::ReleaseFire()
{
	bFireHeld = bFireFromKey = false;
}

void UAshfallWeaponComponent::PressAim()
{
	bAimHeld = true;
}

void UAshfallWeaponComponent::ReleaseAim()
{
	bAimHeld = bAimFromKey = false;
}

void UAshfallWeaponComponent::InputAimStarted()
{
	bAimFromKey = true;
	PressAim();
}

void UAshfallWeaponComponent::InputFireStarted()
{
	bFireFromKey = true;
	PressFire();
}

void UAshfallWeaponComponent::ReleaseLostKeys()
{
	// a release can get lost when mapping contexts change or a menu takes focus; never stay stuck aiming
	const APlayerController* Controller = Cast<APlayerController>(Character->GetController());
	if (!Controller)
	{
		return;
	}
	if (bAimFromKey && !Controller->IsInputKeyDown(EKeys::RightMouseButton)
		&& !Controller->IsInputKeyDown(EKeys::Gamepad_LeftTrigger))
	{
		ReleaseAim();
	}
	if (bFireFromKey && !Controller->IsInputKeyDown(EKeys::LeftMouseButton)
		&& !Controller->IsInputKeyDown(EKeys::Gamepad_RightTrigger))
	{
		ReleaseFire();
	}
}

bool UAshfallWeaponComponent::WantsToRun() const
{
	return Gait && IAshfallGaitInterface::Execute_IsRunRequested(Gait);
}

bool UAshfallWeaponComponent::IsBusy() const
{
	const UAnimInstance* Instance = Character->GetMesh()->GetAnimInstance();
	return Instance && Instance->IsAnyMontagePlaying();   // dodge roll, hit reaction, death
}

void UAshfallWeaponComponent::Reload()
{
	const UAshfallWeaponDefinition* Definition = GetWeapon();
	if (!Definition || IsReloading() || EquipTime < 0.35f || IsBusy())
	{
		return;
	}
	const FAshfallAmmo& Entry = Ammo[Slot];
	// one round can stay in the chamber on top of a full magazine
	const int32 Full = Definition->MagazineSize + (Entry.Magazine > 0 ? 1 : 0);
	if ((GetReserve() <= 0 && !bInfiniteReserve) || Entry.Magazine >= Full)
	{
		return;
	}
	bReloadEmpty = Entry.Magazine == 0;
	ReloadTime = 0.f;
	LastReloadTime = 0.f;
	bFireQueued = false;
	if (UAnimSequence* Anim = bReloadEmpty ? Definition->ReloadEmptyAnim : Definition->ReloadAnim)
	{
		WeaponMesh->PlayAnimation(Anim, false);
	}
}

void UAshfallWeaponComponent::CancelReload()
{
	ReloadTime = -1.f;
	if (HandMagazine)
	{
		HandMagazine->SetHiddenInGame(true);
	}
}

// ---------------------------------------------------------------------------------------------- shooting
float UAshfallWeaponComponent::GetSpread() const
{
	const UAshfallWeaponDefinition* Definition = GetWeapon();
	if (!Definition || !Character)
	{
		return 0.f;
	}
	float Spread = FMath::Lerp(Definition->HipSpread, Definition->AimSpread, AimAlpha) + Bloom;
	const float Moving = FMath::Clamp(Character->GetVelocity().Size2D() / 500.f, 0.f, 1.f);
	Spread += Definition->MoveSpread * Moving * FMath::Lerp(1.f, 0.45f, AimAlpha);
	if (Character->GetCharacterMovement()->IsFalling())
	{
		Spread += Definition->AirSpread;
	}
	if (Character->bIsCrouched)
	{
		Spread *= 0.75f;
	}
	return Spread * SpreadScale;
}

float UAshfallWeaponComponent::GetSpreadRadiusPixels() const
{
	const APlayerController* Controller = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	if (!Controller)
	{
		return 0.f;
	}
	FVector Location;
	FRotator Rotation;
	Controller->GetPlayerViewPoint(Location, Rotation);
	const FRotationMatrix View(Rotation);
	// project the rim of the shot cone, so the crosshair is right for every FOV and aspect ratio
	const FVector Forward = Location + View.GetUnitAxis(EAxis::X) * 1000.f;
	const FVector Rim = Forward + View.GetUnitAxis(EAxis::Y) * 1000.f * FMath::Tan(FMath::DegreesToRadians(GetSpread()));
	FVector2D Center, Edge;
	if (!Controller->ProjectWorldLocationToScreen(Forward, Center) || !Controller->ProjectWorldLocationToScreen(Rim, Edge))
	{
		return 0.f;
	}
	const float Scale = UWidgetLayoutLibrary::GetViewportScale(this);
	return FVector2D::Distance(Center, Edge) / FMath::Max(Scale, 0.01f);
}

bool UAshfallWeaponComponent::TraceShot(FHitResult& Hit, const FVector& From, const FVector& To) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallWeaponShot), true, Character);
	const bool bPrecise = GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Params);
	Params.bTraceComplex = false;
	FHitResult Body;
	if (GetWorld()->LineTraceSingleByChannel(Body, From, bPrecise ? Hit.ImpactPoint : To, ECC_Visibility, Params)
		&& Body.GetActor() && Body.GetActor()->FindComponentByClass<UAshfallHealthComponent>())
	{
		Hit = Body;
		return true;
	}
	return bPrecise;
}

bool UAshfallWeaponComponent::GetAimRay_Implementation(FVector& Origin, FVector& Direction) const
{
	const AController* Controller = Character ? Character->GetController() : nullptr;
	if (!Controller || Slot == INDEX_NONE)
	{
		return false;
	}
	FRotator Rotation;
	Controller->GetPlayerViewPoint(Origin, Rotation);
	Direction = Rotation.Vector();
	return bAimHeld || ShotAge < 1.f;
}

void UAshfallWeaponComponent::ReportNearMisses(const FVector& From, const FVector& To, const AActor* Hit) const
{
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		AController* Brain = It->GetController();
		if (*It == Character || *It == Hit || !Brain || !Brain->Implements<UAshfallAlertableInterface>()
			|| UAshfallHealthComponent::AreAllies(Character, *It) || !UAshfallHealthComponent::IsAliveActor(*It))
		{
			continue;
		}
		const FVector Middle = It->GetActorLocation() + FVector(0.f, 0.f, 20.f);
		const FVector Closest = FMath::ClosestPointOnSegment(Middle, From, To);
		if (FVector::DistSquared(Closest, Middle) < FMath::Square(170.f))
		{
			IAshfallAlertableInterface::Execute_NoticeShotNearby(Brain, Character, Closest);
		}
	}
}

void UAshfallWeaponComponent::FireShot()
{
	const UAshfallWeaponDefinition* Definition = GetWeapon();
	AController* Controller = Character->GetController();
	if (!Definition || !Controller)
	{
		return;
	}
	FAshfallAmmo& Entry = Ammo[Slot];
	if (Entry.Magazine <= 0)
	{
		PlayCue(Definition->DryFireSound);
		bFireQueued = false;
		bFireHeld = false;
		Cooldown = 0.25f;
		Reload();
		return;
	}
	--Entry.Magazine;

	// ---- where does the bullet go: random point inside the cone that the crosshair shows
	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FRotationMatrix View(ViewRotation);
	const float Radius = FMath::Tan(FMath::DegreesToRadians(GetSpread())) * FMath::Sqrt(FMath::FRand());
	const float Angle = FMath::FRandRange(0.f, 2.f * PI);
	const FVector Direction = (View.GetUnitAxis(EAxis::X) + View.GetUnitAxis(EAxis::Y) * FMath::Cos(Angle) * Radius
		+ View.GetUnitAxis(EAxis::Z) * FMath::Sin(Angle) * Radius).GetSafeNormal();

	// start level with the character so nothing between camera and hero gets hit
	const float Skip = FMath::Max(0.f, FVector::DotProduct(Character->GetActorLocation() - ViewLocation, Direction));
	const FVector Start = ViewLocation + Direction * Skip;
	const FVector End = ViewLocation + Direction * 20000.f;
	FHitResult Hit;
	bool bHit = TraceShot(Hit, Start, End);
	FVector Target = bHit ? Hit.ImpactPoint : End;

	// the barrel can be blocked even if the camera sees past the corner
	const FVector Muzzle = WeaponMesh->GetSocketLocation(MuzzleBone);
	const FVector Chest = Character->GetActorLocation() + FVector(0.f, 0.f, 45.f);
	FHitResult Block;
	if (TraceShot(Block, Chest, Muzzle) || TraceShot(Block, Muzzle, Target + Direction * 4.f))
	{
		if (!bHit || FVector::DistSquared(Block.ImpactPoint, Target) > 25.f)
		{
			Hit = Block;
			Target = Block.ImpactPoint;
		}
		bHit = true;
	}

	if (bHit)
	{
		AActor* Victim = Hit.GetActor();
		UPrimitiveComponent* Component = Hit.GetComponent();
		const UAshfallHealthComponent* Health = Victim ? Victim->FindComponentByClass<UAshfallHealthComponent>() : nullptr;
		const bool bWasAlive = Health && !Health->IsDead() && !UAshfallHealthComponent::AreAllies(Character, Victim);
		const bool bLiving = bWasAlive || (Victim && !Health && (Victim->IsA<AAshfallShootingTarget>()
			|| Victim->GetClass()->GetName().Contains(TEXT("Dummy"))
			|| Victim->GetClass()->GetName().Contains(TEXT("Target"))));
		if (Victim)
		{
			UGameplayStatics::ApplyPointDamage(Victim, Definition->Damage * DamageScale, Direction, Hit, Controller,
				Character, nullptr);
		}
		if (Component && Component->IsSimulatingPhysics(Hit.BoneName))
		{
			Component->AddImpulseAtLocation(Direction * Definition->Damage * 60.f, Hit.ImpactPoint, Hit.BoneName);
		}
		if (bLiving && IsLocalPlayer())
		{
			HitMarker = 0.18f;
			if (bWasAlive && Health->IsDead())
			{
				KillMarker = 0.5f;
			}
			UAshfallAudioSubsystem::Play(this, Load<USoundBase>(TEXT("/Game/Ashfall/Audio/SFX/Weapons/SW_HitMarker.SW_HitMarker")),
				Hit.ImpactPoint, EAshfallSoundCategory::Feedback);
		}
		// flesh is handled by the victim's own blood component
		if (FX && !Health)
		{
			FX->Impact(Hit, Victim && !Victim->IsA<APawn>());
		}
	}
	UAISense_Hearing::ReportNoiseEvent(this, Character->GetActorLocation(), 1.f, Character, ShotNoiseRange);
	ReportNearMisses(Muzzle, Target, bHit ? Hit.GetActor() : nullptr);

	ShotEffects(Entry.Magazine == 0);
	if (FX)
	{
		FX->Tracer(Muzzle, Target);
	}

	// ---- recoil
	const float Pitch = FMath::Lerp(Definition->RecoilPitchHip, Definition->RecoilPitchAim, AimAlpha)
		* FMath::FRandRange(0.85f, 1.15f);
	PendingRecoil.X += FMath::FRandRange(-Definition->RecoilYaw, Definition->RecoilYaw);
	PendingRecoil.Y += Pitch;
	RecoilToReturn += Pitch * Definition->RecoilReturn;
	KickVelocity += Definition->ArmKick * 34.f;
	KickSide = FMath::FRandRange(-1.f, 1.f);
	Bloom = FMath::Min(Definition->MaxBloom, Bloom + FMath::Lerp(Definition->HipBloom, Definition->AimBloom, AimAlpha));
	ShotAge = 0.f;
	RaiseHold = StanceHoldAfterShot;
	Cooldown += Definition->FireInterval;
	if (Camera)
	{
		Camera->AddShot(Definition->CameraShake);
	}
}

void UAshfallWeaponComponent::ShotEffects(bool bLast)
{
	const UAshfallWeaponDefinition* Definition = GetWeapon();
	if (UAnimSequence* Anim = (bLast && Definition->FireLastAnim) ? Definition->FireLastAnim : Definition->FireAnim)
	{
		WeaponMesh->PlayAnimation(Anim, false);
	}
	if (Definition->FireSounds.Num())
	{
		PlayCue(Definition->FireSounds[FMath::RandHelper(Definition->FireSounds.Num())], 1.f,
			FMath::FRandRange(0.96f, 1.04f), EAshfallSoundCategory::Gunshot);
	}

	FlashTime = 0.f;
	const float Size = Definition->FlashScale * FMath::FRandRange(0.8f, 1.2f);
	const FRotator Weapon = WeaponMesh->GetComponentRotation();
	for (UStaticMeshComponent* Mesh : { Flash.Get(), FlashStar.Get() })
	{
		// orientation follows the weapon, not the muzzle bone axes
		Mesh->SetWorldRotation(FRotationMatrix(Weapon).ToQuat()
			* FQuat(FVector::ForwardVector, FMath::FRandRange(0.f, 2.f * PI)));
		Mesh->SetWorldScale3D(FVector(Size * FMath::FRandRange(0.85f, 1.25f), Size, Size));
		Mesh->SetHiddenInGame(false);
		if (UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0)))
		{
			Material->SetScalarParameterValue(TEXT("Seed"), FMath::FRandRange(0.f, 100.f));
		}
	}
	FlashLight->SetVisibility(true);

	if (!FX)
	{
		return;
	}
	const FVector Muzzle = WeaponMesh->GetSocketLocation(MuzzleBone);
	const FVector Forward = WeaponMesh->GetForwardVector();
	const FVector Right = WeaponMesh->GetRightVector();
	const FVector Up = WeaponMesh->GetUpVector();
	const FVector Carried = Character->GetVelocity();

	for (int32 i = 0; i < 2; ++i)
	{
		FX->Smoke(Muzzle + Forward * (6.f + i * 8.f), Carried + Forward * FMath::FRandRange(40.f, 130.f)
			+ FMath::VRand() * 18.f, 2.5f, FMath::FRandRange(12.f, 20.f), FMath::FRandRange(0.3f, 0.7f), 0.12f);
	}
	const FTransform Eject(WeaponMesh->GetComponentRotation(), WeaponMesh->GetSocketLocation(EjectBone));
	FX->Casing(Definition->CasingMesh, Eject, Carried + Right * FMath::FRandRange(150.f, 240.f)
		+ Up * FMath::FRandRange(100.f, 190.f) - Forward * FMath::FRandRange(10.f, 70.f));
	FX->Smoke(Eject.GetLocation(), Carried + Right * 25.f + Up * 15.f, 2.f, 9.f, 0.45f, 0.16f);
}

// ---------------------------------------------------------------------------------------------- tick
FTransform UAshfallWeaponComponent::MagazineTransform(const FVector& WeaponOffset) const
{
	// magazine meshes share the weapon origin, so the weapon transform is the "seated" position
	FTransform Result = WeaponMesh->GetComponentTransform();
	Result.SetLocation(Result.TransformPosition(WeaponOffset));
	return Result;
}

void UAshfallWeaponComponent::TickReload(float DeltaTime)
{
	const UAshfallWeaponDefinition* Definition = GetWeapon();
	if (!Definition || ReloadTime < 0.f)
	{
		return;
	}
	if (IsBusy())
	{
		CancelReload();
		return;
	}
	LastReloadTime = ReloadTime;
	ReloadTime += DeltaTime;
	auto Passed = [this](float Time) { return LastReloadTime < Time && ReloadTime >= Time; };

	if (Passed(Definition->MagOutTime))
	{
		PlayCue(Definition->MagOutSound);
	}
	if (Passed(Definition->MagDropTime) && FX)
	{
		const FTransform Drop = MagazineTransform(Definition->MagDropOffset);
		FX->Magazine(Definition->MagazineMesh, Drop,
			Character->GetVelocity() - WeaponMesh->GetUpVector() * 120.f + FMath::VRand() * 15.f);
	}
	if (Passed(Definition->MagSeatTime - 0.02f))
	{
		PlayCue(Definition->MagInSound);
		FAshfallAmmo& Entry = Ammo[Slot];
		const int32 Full = Definition->MagazineSize + (bReloadEmpty ? 0 : 1);
		UActorComponent* Source = !bInfiniteReserve && Calibers.IsValidIndex(Slot) && !Calibers[Slot].IsNone() ? AmmoSource() : nullptr;
		if (Source)
		{
			Entry.Magazine += IAshfallAmmoSourceInterface::Execute_TakeAmmo(Source, Calibers[Slot], Full - Entry.Magazine);
		}
		else
		{
			const int32 Moved = bInfiniteReserve ? Full - Entry.Magazine : FMath::Min(Full - Entry.Magazine, Entry.Reserve);
			Entry.Magazine += Moved;
			Entry.Reserve -= bInfiniteReserve ? 0 : Moved;
		}
		if (Camera)
		{
			Camera->AddShot(0.12f);
		}
	}
	if (Passed(Definition->SlideTime))
	{
		PlayCue(Definition->SlideSound);
	}

	// the fresh magazine rides in the support hand until the weapon's own magazine takes over
	HandMagazine->SetHiddenInGame(ReloadTime < Definition->MagInHandTime || ReloadTime >= Definition->MagHandoverTime);

	if (ReloadTime >= Definition->ReloadDuration)
	{
		CancelReload();
	}
}

void UAshfallWeaponComponent::TickRecoil(float DeltaTime)
{
	APlayerController* Controller = Cast<APlayerController>(Character->GetController());
	if (!Controller)
	{
		PendingRecoil = FVector2D::ZeroVector;
		RecoilToReturn = 0.f;
		return;
	}
	FRotator Control = Controller->GetControlRotation();
	float Pitch = FRotator::NormalizeAxis(Control.Pitch);

	// if the player pulls down against the climb, do not pull down a second time
	const float PlayerDelta = FMath::FindDeltaAngleDegrees(LastControlPitch, Pitch);
	if (PlayerDelta < 0.f)
	{
		RecoilToReturn = FMath::Max(0.f, RecoilToReturn + PlayerDelta);
	}

	const float Share = FMath::Min(1.f, DeltaTime * 28.f);
	const FVector2D Step = PendingRecoil * Share;
	PendingRecoil -= Step;
	Pitch += Step.Y;
	Control.Yaw += Step.X;

	if (ShotAge > 0.12f && RecoilToReturn > 0.f)
	{
		const float Return = FMath::Min(RecoilToReturn, RecoilToReturn * DeltaTime * 8.f + DeltaTime * 1.5f);
		RecoilToReturn -= Return;
		Pitch -= Return;
	}
	Pitch = FMath::Clamp(Pitch, -80.f, 80.f);
	Control.Pitch = Pitch;
	if (!Step.IsNearlyZero() || ShotAge < 1.f)
	{
		Controller->SetControlRotation(Control);
	}
	LastControlPitch = Pitch;
}

void UAshfallWeaponComponent::TickMovement()
{
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	// aiming and shooting turn the hero to the camera; otherwise he runs freely
	bStance = bAimHeld || bFireHeld || bFireQueued || RaiseHold > 0.f;
	Movement->bOrientRotationToMovement = !bStance;
	Movement->bUseControllerDesiredRotation = bStance;
	Movement->RotationRate.Yaw = bStance ? 900.f : 500.f;
	SetMoveLimit(TEXT("Weapon.Aim"), bAimHeld ? AimMoveSpeed : 0.f);
	SetMoveLimit(TEXT("Weapon.Fire"), bStance ? FireMoveSpeed : 0.f);
}

void UAshfallWeaponComponent::TickAnimation(float DeltaTime)
{
	UAshfallWeaponAnimInstance* Instance = Cast<UAshfallWeaponAnimInstance>(Character->GetMesh()->GetAnimInstance());
	if (!Instance)
	{
		return;
	}
	const UAshfallWeaponDefinition* Definition = GetWeapon();
	FAshfallWeaponAnimState& State = Instance->State;
	State.Weapon = Loadout.IsValidIndex(Slot) ? Loadout[Slot] : nullptr;
	State.RaisedAlpha = RaisedAlpha;
	// control rotation, not GetBaseAimRotation: that one includes camera shake
	State.AimPitch = FRotator::NormalizeAxis(Character->GetControlRotation().Pitch);
	State.ReloadTime = ReloadTime;
	State.EquipTime = EquipTime;
	State.Kick = FMath::Max(0.f, Kick);
	State.KickSide = KickSide;
	State.Flinch = Flinch;
	State.Body = BodyLanguage ? IAshfallBodyLanguageInterface::Execute_GetBodyLanguage(BodyLanguage) : FAshfallBodyLanguage();
	if (Definition && Definition->MagazineMesh)
	{
		State.MagazineCenter = Definition->MagazineMesh->GetBounds().Origin;
		State.MagazineHalfHeight = Definition->MagazineMesh->GetBounds().BoxExtent.Z;
	}
	// the weapon lags a little behind quick turns of the view and settles again
	const FRotator View = Character->GetControlRotation();
	const FRotator Turn = (View - LastView).GetNormalized();
	LastView = View;
	const FVector2D Lag(FMath::Clamp(-Turn.Yaw / FMath::Max(DeltaTime, 0.001f) * 0.025f, -5.f, 5.f),
		FMath::Clamp(-Turn.Pitch / FMath::Max(DeltaTime, 0.001f) * 0.025f, -4.f, 4.f));
	Sway = FMath::Vector2DInterpTo(Sway, ShotAge < 0.2f ? FVector2D::ZeroVector : Lag, DeltaTime, 9.f);
	State.Sway = Sway;
	const FVector Velocity = Character->GetVelocity();
	State.Speed = Velocity.Size2D();
	if (State.Speed > 5.f)
	{
		const FVector Local = Character->GetActorTransform().InverseTransformVectorNoScale(Velocity);
		State.Direction = FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X));
	}
	State.bCrouched = Character->bIsCrouched;
	State.bFalling = Character->GetCharacterMovement()->IsFalling();
}

void UAshfallWeaponComponent::TickFlash(float DeltaTime)
{
	FlashTime += DeltaTime;
	if (FlashTime > 0.045f && FlashTime - DeltaTime > 0.f)
	{
		Flash->SetHiddenInGame(true);
		FlashStar->SetHiddenInGame(true);
	}
	const float Light = FlashTime < 0.f ? 0.f : FMath::Max(0.f, 1.f - FlashTime / 0.08f);
	FlashLight->SetIntensity(70.f * Light);
	FlashLight->SetVisibility(Light > 0.f);
}

void UAshfallWeaponComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!Character)
	{
		return;
	}
	if (!bLocalReady)
	{
		SetupLocalPlayer();
	}

	const bool bArmed = Slot != INDEX_NONE;
	ArmedAlpha = FMath::FInterpTo(ArmedAlpha, bArmed ? 1.f : 0.f, DeltaTime, 7.f);
	AimAlpha = FMath::FInterpConstantTo(AimAlpha, bArmed && bAimHeld ? 1.f : 0.f, DeltaTime, 6.f);
	HitMarker = FMath::Max(0.f, HitMarker - DeltaTime);
	ShotAge += DeltaTime;
	TickFlash(DeltaTime);

	// visual recoil is a stiff damped spring
	const float Step = FMath::Min(DeltaTime, 1.f / 60.f);
	KickVelocity += (-Kick * 420.f - KickVelocity * 27.f) * Step;
	Kick += KickVelocity * Step;
	FlinchVelocity += (-Flinch * 170.f - FlinchVelocity * 17.f) * Step;
	Flinch += FlinchVelocity * Step;
	KillMarker = FMath::Max(0.f, KillMarker - DeltaTime);

	if (!bArmed)
	{
		return;
	}
	const UAshfallWeaponDefinition* Definition = GetWeapon();
	EquipTime += DeltaTime;
	RaiseHold = FMath::Max(0.f, RaiseHold - DeltaTime);
	Bloom = FMath::FInterpConstantTo(Bloom, 0.f, DeltaTime, ShotAge > 0.1f ? Definition->BloomRecovery : 0.f);

	// the last moments of a reload already blend back into the aim, so the weapon never dips in between
	const bool bReloadBlocks = IsReloading() && ReloadTime < Definition->ReloadDuration - 0.3f;
	ReleaseLostKeys();
	if (!bAimHeld && !bFireHeld && ShotAge > 0.12f && WantsToRun())
	{
		RaiseHold = 0.f;   // running wins over a lingering weapon-up stance
	}
	const bool bRaise = (bAimHeld || bFireHeld || bFireQueued || RaiseHold > 0.f) && !bReloadBlocks && !IsBusy();
	RaisedAlpha = FMath::FInterpConstantTo(RaisedAlpha, bRaise ? 1.f : 0.f, DeltaTime, bRaise ? 7.f : 5.f);

	Cooldown = FMath::Max(Cooldown - DeltaTime, bFireHeld ? -DeltaTime : 0.f);
	const bool bWants = bFireQueued || (bFireHeld && Definition->bAutomatic);
	if (bWants && Cooldown <= 0.f && !IsReloading() && EquipTime > 0.35f && RaisedAlpha > 0.85f && !IsBusy())
	{
		bFireQueued = false;
		FireShot();
	}

	TickReload(DeltaTime);
	TickRecoil(DeltaTime);
	TickMovement();
	TickAnimation(DeltaTime);
	TickHands();
	TickTrigger(DeltaTime);
}
