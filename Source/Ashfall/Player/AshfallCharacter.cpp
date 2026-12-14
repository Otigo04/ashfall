#include "Player/AshfallCharacter.h"
#include "Building/AshfallBuildingComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Core/AshfallCollision.h"
#include "Core/AshfallLog.h"
#include "Core/AshfallNoise.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "Combat/AshfallDownedComponent.h"
#include "Combat/AshfallFirearmComponent.h"
#include "Combat/AshfallHealthComponent.h"
#include "Combat/AshfallMeleeComponent.h"
#include "Inventory/AshfallInventoryComponent.h"
#include "Inventory/AshfallLootContainer.h"
#include "Player/AshfallInteractable.h"
#include "Player/AshfallMovementComponent.h"
#include "Player/AshfallPlayerController.h"
#include "Player/AshfallPlayerState.h"
#include "Player/AshfallShoulderViewComponent.h"
#include "Survival/AshfallSurvivalStatsComponent.h"
#include "GameplayTagContainer.h"
#include "TimerManager.h"

AAshfallCharacter::AAshfallCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UAshfallMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	// No tick: movement ticks itself, head look runs after animation, everything else uses timers or OnRep.
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicateMovement(true);

	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -88.f), FRotator(0.f, -90.f, 0.f));

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->MaxWalkSpeed = WalkSpeed;
	Movement->JumpZVelocity = JumpVelocity;
	Movement->BrakingDecelerationWalking = 1400.f;
	Movement->NavAgentProps.bCanCrouch = true;

	ShoulderView = CreateDefaultSubobject<UAshfallShoulderViewComponent>(TEXT("ShoulderView"));

	Health = CreateDefaultSubobject<UAshfallHealthComponent>(TEXT("Health"));
	Health->bUsesFriendlyFireRules = true;   // team mates hurt each other for a share of the damage
	Firearm = CreateDefaultSubobject<UAshfallFirearmComponent>(TEXT("Firearm"));
	Melee = CreateDefaultSubobject<UAshfallMeleeComponent>(TEXT("Melee"));
	Building = CreateDefaultSubobject<UAshfallBuildingComponent>(TEXT("Building"));
	Downed = CreateDefaultSubobject<UAshfallDownedComponent>(TEXT("Downed"));
	SurvivalStats = CreateDefaultSubobject<UAshfallSurvivalStatsComponent>(TEXT("SurvivalStats"));
	Inventory = CreateDefaultSubobject<UAshfallInventoryComponent>(TEXT("Inventory"));

	Flashlight = CreateDefaultSubobject<USpotLightComponent>(TEXT("Flashlight"));
	Flashlight->SetupAttachment(GetRootComponent());
	Flashlight->SetVisibility(false);
	Flashlight->bAffectsWorld = false;
	ApplyFlashlightTuning();
}

void AAshfallCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAshfallCharacter, bFlashlightOn);
	// The owner reads its own view locally, so the yaw is only sent to the other players.
	DOREPLIFETIME_CONDITION(AAshfallCharacter, ReplicatedAimYaw, COND_SkipOwner);
}

void AAshfallCharacter::BeginPlay()
{
	Super::BeginPlay();

	ApplyFlashlightTuning();
	ApplyFlashlightState();
	ApplySpeed(false);
	if (Inventory)
	{
		// server: all changes; owning client: when a change arrives (its own movement prediction needs the load too)
		Inventory->OnChanged.AddUniqueDynamic(this, &AAshfallCharacter::HandleInventoryChanged);
	}
	if (Health && HasAuthority())
	{
		Health->OnDeath.AddUniqueDynamic(this, &AAshfallCharacter::HandleDeath);
	}
	if (SurvivalStats)
	{
		// the server drops sprint when stamina runs dry; the owner follows through replication
		SurvivalStats->OnExhaustedChanged.AddUniqueDynamic(this, &AAshfallCharacter::HandleExhaustedChanged);
		SurvivalStats->OnCapacityChanged.AddUniqueDynamic(this, &AAshfallCharacter::HandleExhaustedChanged);   // the speed depends on it too
	}
	RebuildHeadBones();
	if (USkeletalMeshComponent* MeshComponent = GetMesh())
	{
		BoneFinalizedHandle = MeshComponent->RegisterOnBoneTransformsFinalizedDelegate(
			FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(this, &AAshfallCharacter::OnBoneTransformsFinalized));
	}

	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(AimReplicationTimer, this, &AAshfallCharacter::UpdateReplicatedAim,
			FMath::Max(AimReplicationIntervalSeconds, 0.02f), true);
	}
	if (IsLocallyControlled())
	{
		StartLocalTimers();
	}
	UE_LOG(LogAshfall, Log, TEXT("Character %s BeginPlay: Role=%d NetMode=%d"), *GetName(),
		static_cast<int32>(GetLocalRole()), static_cast<int32>(GetNetMode()));
}

void AAshfallCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopLocalTimers();
	GetWorldTimerManager().ClearTimer(AimReplicationTimer);
	if (USkeletalMeshComponent* MeshComponent = GetMesh())
	{
		if (BoneFinalizedHandle.IsValid())
		{
			MeshComponent->UnregisterOnBoneTransformsFinalizedDelegate(BoneFinalizedHandle);
		}
	}
	BoneFinalizedHandle.Reset();
	Super::EndPlay(EndPlayReason);
}

void AAshfallCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();
	if (IsLocallyControlled())
	{
		StartLocalTimers();
	}
}

void AAshfallCharacter::UnPossessed()
{
	StopLocalTimers();
	SetFocusedInteractable(nullptr);
	Super::UnPossessed();
}

// ---------------------------------------------------------------- sprint

void AAshfallCharacter::SetSprintInput(bool bWantsSprint)
{
	// Simple variant: the client switches at once (no wait), the server is told by RPC and decides by stamina.
	// Known limit: when stamina runs dry the client keeps sprinting until the server's state arrives (one ping),
	// then it is corrected. A saved-move flag in the movement component would remove that, see M3 doc.
	bSprintRequested = bWantsSprint;
	ApplySpeed(bWantsSprint);
	if (HasAuthority())
	{
		if (SurvivalStats)
		{
			SurvivalStats->SetSprintWanted(bWantsSprint);
		}
	}
	else
	{
		Server_SetSprinting(bWantsSprint);
	}
}

void AAshfallCharacter::Server_SetSprinting_Implementation(bool bSprint)
{
	const AAshfallPlayerState* PS = GetPlayerState<AAshfallPlayerState>();
	if (PS && !PS->IsAlive())
	{
		UE_LOG(LogAshfall, Warning, TEXT("Server: '%s' tried to sprint while not alive."), *PS->GetPlayerName());
		return;
	}
	bSprintRequested = bSprint;
	if (SurvivalStats)
	{
		SurvivalStats->SetSprintWanted(bSprint);
	}
	ApplySpeed(bSprint);
}

void AAshfallCharacter::HandleExhaustedChanged()
{
	// Dry: walk. Recovered while the key is still held: sprint again. (Also runs when the carry capacity changes.)
	ApplySpeed(bSprintRequested);
}

void AAshfallCharacter::ApplySpeed(bool bSprint)
{
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		const bool bAllowed = bSprint && (!SurvivalStats || SurvivalStats->CanSprint());
		const float Burden = SurvivalStats ? SurvivalStats->GetBurdenSpeedFactor() : 1.f;
		Movement->MaxWalkSpeed = (bAllowed ? SprintSpeed : WalkSpeed) * Burden;
		Movement->JumpZVelocity = JumpVelocity;
		if (HasAuthority())
		{
			// sprinting is loud: a timer (not the tick) reports it while it lasts
			FTimerManager& Timers = GetWorldTimerManager();
			if (bAllowed && !Timers.IsTimerActive(SprintNoiseTimer))
			{
				Timers.SetTimer(SprintNoiseTimer, this, &AAshfallCharacter::EmitSprintNoise, FMath::Max(SprintNoiseIntervalSeconds, 0.1f), true);
			}
			else if (!bAllowed)
			{
				Timers.ClearTimer(SprintNoiseTimer);
			}
		}
	}
}

void AAshfallCharacter::EmitSprintNoise()
{
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	const FVector Flat = GetVelocity() * FVector(1.f, 1.f, 0.f);
	if (Movement && Movement->IsMovingOnGround() && Flat.Size() > WalkSpeed * 1.1f && !bIsCrouched)
	{
		AshfallNoise::Report(this, GetActorLocation(), AshfallNoise::FootstepSprint(), this);
	}
}

// ---------------------------------------------------------------- flashlight

bool AAshfallCharacter::HasFlashlightEquipped() const
{
	static const FGameplayTag FlashlightTag = FGameplayTag::RequestGameplayTag(TEXT("Item.Tool.Flashlight"), false);
	return Inventory && FlashlightTag.IsValid() && Inventory->HasEquippedTag(FlashlightTag);
}

void AAshfallCharacter::RequestToggleFlashlight()
{
	// the owner has its equipment replicated, so it can say no without asking the server
	if (!bFlashlightOn && !HasFlashlightEquipped())
	{
		return;
	}
	Server_SetFlashlight(!bFlashlightOn);
}

bool AAshfallCharacter::IsDowned() const
{
	return Downed && Downed->IsDowned();
}

FText AAshfallCharacter::GetInteractionPrompt_Implementation() const
{
	return IsDowned() ? NSLOCTEXT("Ashfall", "HoldRevive", "Hold to revive") : FText::GetEmpty();
}

void AAshfallCharacter::HandleDeath(const FAshfallDamageInfo& /*Info*/)
{
	if (!HasAuthority())
	{
		return;
	}
	if (AAshfallPlayerState* PS = GetPlayerState<AAshfallPlayerState>())
	{
		PS->SetLifeState(EAshfallLifeState::Dead);   // everybody sees it; the server and clients now treat the player as dead
	}
	if (Firearm)
	{
		Firearm->ForceHolster();
	}
	if (Melee)
	{
		Melee->CancelSwing();
	}
	if (Inventory)
	{
		AAshfallLootContainer::SpawnDeathBag(GetWorld(), GetActorLocation(), Inventory);
	}
	GetCharacterMovement()->DisableMovement();
	if (AAshfallPlayerController* PC = Cast<AAshfallPlayerController>(GetController()))
	{
		PC->Client_CloseInventoryScreen();
	}
}

void AAshfallCharacter::HandleInventoryChanged()
{
	// a heavier or lighter load changes the speed (server, and the owner who predicts its own movement)
	ApplySpeed(bSprintRequested);

	// server: the light goes out when the flashlight is put away
	if (HasAuthority() && bFlashlightOn && !HasFlashlightEquipped())
	{
		bFlashlightOn = false;
		ApplyFlashlightState();
		ForceNetUpdate();
	}
}

void AAshfallCharacter::Server_SetFlashlight_Implementation(bool bOn)
{
	const AAshfallPlayerState* PS = GetPlayerState<AAshfallPlayerState>();
	if (PS && !PS->IsAlive())
	{
		UE_LOG(LogAshfall, Warning, TEXT("Server: '%s' tried to switch the flashlight while not alive."), *PS->GetPlayerName());
		return;
	}
	if (bFlashlightOn == bOn)
	{
		return;
	}
	if (bOn && !HasFlashlightEquipped())
	{
		UE_LOG(LogAshfall, Warning, TEXT("Server: flashlight switched on without a flashlight in hand. Ignored."));
		return;
	}
	bFlashlightOn = bOn;
	ApplyFlashlightState();   // the host (and a dedicated server) never gets the OnRep
	ForceNetUpdate();
}

void AAshfallCharacter::OnRep_FlashlightOn()
{
	ApplyFlashlightState();
}

void AAshfallCharacter::ApplyFlashlightState()
{
	if (IsValid(Flashlight))
	{
		Flashlight->SetVisibility(bFlashlightOn);
		Flashlight->bAffectsWorld = bFlashlightOn;
		Flashlight->MarkRenderStateDirty();
	}
	OnFlashlightChanged.Broadcast(bFlashlightOn);
}

void AAshfallCharacter::ApplyFlashlightTuning()
{
	if (!IsValid(Flashlight))
	{
		return;
	}
	Flashlight->SetRelativeLocation(FlashlightOffset);
	Flashlight->SetIntensity(FlashlightIntensity);
	Flashlight->SetAttenuationRadius(FlashlightAttenuationRadius);
	Flashlight->SetInnerConeAngle(FlashlightInnerConeDegrees);
	Flashlight->SetOuterConeAngle(FlashlightOuterConeDegrees);
	Flashlight->SetLightColor(FlashlightColor);
	Flashlight->SetCastShadows(bFlashlightCastShadows);
	Flashlight->MaxDrawDistance = FlashlightMaxDrawDistance;
	Flashlight->MaxDistanceFadeRange = FlashlightMaxDistanceFadeRange;
}

// ---------------------------------------------------------------- interaction focus (local only)

void AAshfallCharacter::StartLocalTimers()
{
	if (SurvivalStats)
	{
		SurvivalStats->StartLocalHUD();
	}
	if (!GetWorldTimerManager().IsTimerActive(InteractionTimer))
	{
		GetWorldTimerManager().SetTimer(InteractionTimer, this, &AAshfallCharacter::UpdateInteractionFocus,
			FMath::Max(InteractionTraceIntervalSeconds, 0.02f), true);
	}
}

void AAshfallCharacter::StopLocalTimers()
{
	if (SurvivalStats)
	{
		SurvivalStats->StopLocalHUD();
	}
	GetWorldTimerManager().ClearTimer(InteractionTimer);
}

void AAshfallCharacter::UpdateInteractionFocus()
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (!IsLocallyControlled() || !PC || !PC->PlayerCameraManager)
	{
		SetFocusedInteractable(nullptr);
		return;
	}

	// Trace from the camera along the view, so it matches the crosshair; then check the reach from the body.
	const FVector Start = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Direction = PC->GetControlRotation().Vector();
	const float CameraToBody = FVector::Dist(Start, GetActorLocation());
	const FVector End = Start + Direction * (CameraToBody + InteractionRange);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallInteractTrace), false, this);
	FHitResult Hit;
	AActor* NewFocus = nullptr;
	auto Accept = [this](const FHitResult& Result) -> AActor*
	{
		AActor* HitActor = Result.GetActor();
		const FVector Point = Result.bStartPenetrating ? HitActor->GetActorLocation() : FVector(Result.ImpactPoint);
		return IsValid(HitActor) && HitActor->Implements<UAshfallInteractable>()
			&& FVector::Dist(GetActorLocation(), Point) <= InteractionRange ? HitActor : nullptr;
	};
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ASHFALL_TRACE_INTERACT, Params))
	{
		NewFocus = Accept(Hit);
	}
	if (!NewFocus && InteractionAimRadius > 0.f
		&& GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ASHFALL_TRACE_INTERACT,
			FCollisionShape::MakeSphere(InteractionAimRadius), Params))
	{
		NewFocus = Accept(Hit);
	}
	SetFocusedInteractable(NewFocus);
}

void AAshfallCharacter::SetFocusedInteractable(AActor* NewFocus)
{
	if (FocusedInteractable.Get() == NewFocus)
	{
		return;
	}
	FocusedInteractable = NewFocus;
	OnFocusedInteractableChanged.Broadcast(NewFocus);
}

// ---------------------------------------------------------------- head look

FRotator AAshfallCharacter::GetAimRotation() const
{
	if (Controller)
	{
		return Controller->GetControlRotation();   // local player and the server's copy of every player
	}
	// copy on another machine: pitch comes from the engine, yaw from our compressed property
	return FRotator(FRotator::NormalizeAxis(GetBaseAimRotation().Pitch), FRotator::DecompressAxisFromShort(ReplicatedAimYaw), 0.f);
}

void AAshfallCharacter::UpdateReplicatedAim()
{
	if (!Controller)
	{
		return;
	}
	const uint16 Compressed = FRotator::CompressAxisToShort(Controller->GetControlRotation().Yaw);
	const float Difference = FMath::Abs(FRotator::NormalizeAxis(
		FRotator::DecompressAxisFromShort(Compressed) - FRotator::DecompressAxisFromShort(ReplicatedAimYaw)));
	if (Difference > AimReplicationThresholdDegrees)
	{
		ReplicatedAimYaw = Compressed;   // replicates only on change, no per-frame traffic
	}
}

void AAshfallCharacter::RebuildHeadBones()
{
	NeckBoneIndex = HeadBoneIndex = INDEX_NONE;
	NeckSubtree.Reset();
	HeadSubtree.Reset();

	const USkeletalMeshComponent* MeshComponent = GetMesh();
	const USkeletalMesh* Asset = MeshComponent ? MeshComponent->GetSkeletalMeshAsset() : nullptr;
	if (!Asset)
	{
		return;
	}
	NeckBoneIndex = MeshComponent->GetBoneIndex(NeckBoneName);
	HeadBoneIndex = MeshComponent->GetBoneIndex(HeadBoneName);
	if (NeckBoneIndex == INDEX_NONE || HeadBoneIndex == INDEX_NONE)
	{
		NeckBoneIndex = HeadBoneIndex = INDEX_NONE;
		UE_LOG(LogAshfall, Verbose, TEXT("Character %s: mesh has no '%s'/'%s' bone, head look disabled."),
			*GetName(), *NeckBoneName.ToString(), *HeadBoneName.ToString());
		return;
	}

	// Bone indices are ordered parent before child, so one pass collects every descendant.
	const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
	auto Collect = [&Skeleton](int32 Root, TArray<int32>& Out)
	{
		TSet<int32> Members;
		Members.Add(Root);
		for (int32 Index = Root + 1; Index < Skeleton.GetNum(); ++Index)
		{
			if (Members.Contains(Skeleton.GetParentIndex(Index)))
			{
				Members.Add(Index);
				Out.Add(Index);
			}
		}
	};
	Collect(NeckBoneIndex, NeckSubtree);
	Collect(HeadBoneIndex, HeadSubtree);
}

void AAshfallCharacter::OnBoneTransformsFinalized()
{
	USkeletalMeshComponent* MeshComponent = GetMesh();
	if (!MeshComponent || NeckBoneIndex == INDEX_NONE || !GetWorld())
	{
		return;
	}

	const FRotator Aim = GetAimRotation();
	const float YawToView = FRotator::NormalizeAxis(Aim.Yaw - GetActorRotation().Yaw);
	const float TargetYaw = FMath::Clamp(YawToView, -HeadMaxYawDegrees, HeadMaxYawDegrees);
	const float TargetPitch = FMath::Clamp(FRotator::NormalizeAxis(Aim.Pitch), -HeadMaxPitchDegrees, HeadMaxPitchDegrees);

	const float DeltaTime = GetWorld()->GetDeltaSeconds();
	SmoothHeadYaw = FMath::FInterpTo(SmoothHeadYaw, TargetYaw, DeltaTime, HeadTurnInterpSpeed);
	SmoothHeadPitch = FMath::FInterpTo(SmoothHeadPitch, TargetPitch, DeltaTime, HeadTurnInterpSpeed);

	// After the animation is finalized this is the pose that gets drawn; the head bones are turned here.
	TArray<FTransform>& ComponentSpace = const_cast<TArray<FTransform>&>(MeshComponent->GetComponentSpaceTransforms());
	if (ComponentSpace.IsValidIndex(NeckBoneIndex) && ComponentSpace.IsValidIndex(HeadBoneIndex))
	{
		RotateBoneSubtree(ComponentSpace, NeckBoneIndex, NeckSubtree, SmoothHeadYaw * NeckShare, SmoothHeadPitch * NeckShare);
		RotateBoneSubtree(ComponentSpace, HeadBoneIndex, HeadSubtree, SmoothHeadYaw * (1.f - NeckShare), SmoothHeadPitch * (1.f - NeckShare));
	}

	// The flashlight points where the player looks, on every machine.
	if (bFlashlightOn && IsValid(Flashlight))
	{
		Flashlight->SetWorldRotation(Aim);
	}
}

void AAshfallCharacter::RotateBoneSubtree(TArray<FTransform>& ComponentSpace, int32 BoneIndex,
	const TArray<int32>& Subtree, float Yaw, float Pitch) const
{
	if (FMath::IsNearlyZero(Yaw, 0.01f) && FMath::IsNearlyZero(Pitch, 0.01f))
	{
		return;
	}
	// The turn is meant in character space (yaw about up, pitch about right); the mesh sits rotated inside the
	// capsule, so express it in the mesh's component space: Qc = Rel^-1 * Q * Rel.
	const FQuat Rel = GetMesh()->GetRelativeRotation().Quaternion();
	const FQuat Local = FRotator(Pitch, Yaw, 0.f).Quaternion();
	const FQuat Delta = Rel.Inverse() * Local * Rel;

	const FVector Pivot = ComponentSpace[BoneIndex].GetLocation();
	auto Rotate = [&](int32 Index)
	{
		FTransform& Bone = ComponentSpace[Index];
		Bone.SetLocation(Pivot + Delta.RotateVector(Bone.GetLocation() - Pivot));
		Bone.SetRotation((Delta * Bone.GetRotation()).GetNormalized());
	};
	Rotate(BoneIndex);
	for (const int32 Index : Subtree)
	{
		if (ComponentSpace.IsValidIndex(Index))
		{
			Rotate(Index);
		}
	}
}
