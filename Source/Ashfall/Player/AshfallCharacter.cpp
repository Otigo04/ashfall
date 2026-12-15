#include "Player/AshfallCharacter.h"
#include "Building/AshfallBuildingComponent.h"
#include "Crafting/AshfallCraftingComponent.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Core/AshfallCollision.h"
#include "Core/AshfallLog.h"
#include "Core/AshfallNoise.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/OverlapResult.h"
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
	Crafting = CreateDefaultSubobject<UAshfallCraftingComponent>(TEXT("Crafting"));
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

	// Aim from the camera along what the camera really shows (not the control rotation: camera effects can differ), so it
	// matches the crosshair in the middle of the screen; the reach is measured from the body.
	SetFocusedInteractable(FindInteractionTarget(PC->PlayerCameraManager->GetCameraLocation(), PC->PlayerCameraManager->GetCameraRotation().Vector()));
}

AActor* AAshfallCharacter::FindInteractionTarget(const FVector& Start, const FVector& Direction, TArray<FString>* DebugLog) const
{
	const float CameraToBody = FVector::Dist(Start, GetActorLocation());
	const FVector End = Start + Direction * (CameraToBody + InteractionRange);

	// Everything usable within reach is a candidate; the one whose middle is closest to the view ray wins (a near miss up to
	// InteractionAimRadius still counts). So a small item is hit without pixel hunting and a big crate cannot cover what lies
	// next to it. Only solid things in the way (wall, floor) hide a candidate.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallInteractTrace), false, this);
	const FVector BodyAt = GetActorLocation();
	const FVector Eye = GetPawnViewLocation();
	const float RayLength = FVector::Dist(Start, End);
	const float RayFrom = FMath::Clamp(FVector::DotProduct(BodyAt - Start, Direction), 0.f, RayLength);   // nothing behind the body
	auto RayAt = [&](float T) { return Start + Direction * FMath::Clamp(T, RayFrom, RayLength); };

	TArray<FOverlapResult> Near;
	GetWorld()->OverlapMultiByChannel(Near, BodyAt, FQuat::Identity, ASHFALL_TRACE_INTERACT,
		FCollisionShape::MakeSphere(InteractionRange + 20.f), Params);

	struct FCandidate
	{
		AActor* Actor = nullptr;
		FVector Point = FVector::ZeroVector;   // the spot on it nearest to the ray
		float Score = TNumericLimits<float>::Max();
		bool bAimBoxOnly = false;
	};
	TArray<FCandidate> Candidates;
	for (const FOverlapResult& Result : Near)
	{
		AActor* Candidate = Result.GetActor();
		UPrimitiveComponent* Body = Result.GetComponent();
		if (!IsValid(Candidate) || !Body || !Candidate->Implements<UAshfallInteractable>())
		{
			continue;
		}
		// nearest point of the body to the ray: alternate between a point on the ray and a point on the body
		float T = FVector::DotProduct(Body->Bounds.Origin - Start, Direction);
		FVector OnRay = RayAt(T);
		FVector OnBody = Body->Bounds.GetBox().GetClosestPointTo(OnRay);
		for (int32 Round = 0; Round < 4; ++Round)
		{
			FVector Closest = OnBody;
			if (Body->GetClosestPointOnCollision(OnRay, Closest) >= 0.f)
			{
				OnBody = Closest;
			}
			else
			{
				OnBody = Body->Bounds.GetBox().GetClosestPointTo(OnRay);
			}
			T = FVector::DotProduct(OnBody - Start, Direction);
			OnRay = RayAt(T);
		}
		const float Miss = FVector::Dist(OnRay, OnBody);
		if (Miss > InteractionAimRadius || FVector::Dist(BodyAt, OnBody) > InteractionRange)
		{
			continue;
		}
		// What the player points at is the thing whose middle the crosshair is nearest to: a small item under the crosshair beats a
		// big crate whose edge the ray happens to cross. A near miss costs double, depth only breaks ties.
		const FVector Middle = Body->Bounds.Origin;
		const float MiddleOffset = FVector::Dist(Middle, RayAt(FVector::DotProduct(Middle - Start, Direction)));
		const float Score = MiddleOffset + (Miss < 1.f ? 0.f : Miss * 2.f) + 0.01f * FVector::Dist(Start, OnBody);
		FCandidate* Known = Candidates.FindByPredicate([Candidate](const FCandidate& Other) { return Other.Actor == Candidate; });
		if (!Known)
		{
			Known = &Candidates.AddDefaulted_GetRef();
			Known->Actor = Candidate;
		}
		if (Score < Known->Score)
		{
			Known->Score = Score;
			Known->Point = (Miss < 1.f) ? OnRay : OnBody;
			Known->bAimBoxOnly = Body->IsA<UBoxComponent>();
		}
	}
	Candidates.Sort([](const FCandidate& A, const FCandidate& B) { return A.Score < B.Score; });
	if (DebugLog)
	{
		for (const FCandidate& Entry : Candidates)
		{
			DebugLog->Add(FString::Printf(TEXT("candidate %s score %.1f at %s"), *GetNameSafe(Entry.Actor), Entry.Score, *Entry.Point.ToCompactString()));
		}
	}

	// sight: from the eyes to the spot; invisible aim boxes of neighbours do not hide it, solid things do
	TArray<const AActor*> AimBoxOwners;
	for (const FCandidate& Entry : Candidates)
	{
		if (Entry.bAimBoxOnly)
		{
			AimBoxOwners.Add(Entry.Actor);
		}
	}
	AActor* NewFocus = nullptr;
	for (const FCandidate& Entry : Candidates)
	{
		FCollisionQueryParams Sight = Params;
		Sight.AddIgnoredActor(Entry.Actor);
		for (const AActor* Other : AimBoxOwners)
		{
			Sight.AddIgnoredActor(Other);
		}
		const FVector Target = Entry.Point + (Eye - Entry.Point).GetSafeNormal() * 3.f;   // a hair off the surface
		FHitResult Block;
		if (!GetWorld()->LineTraceSingleByChannel(Block, Eye, Target, ASHFALL_TRACE_INTERACT, Sight))
		{
			NewFocus = Entry.Actor;
			break;
		}
		if (DebugLog)
		{
			DebugLog->Add(FString::Printf(TEXT("  %s hidden by %s (%s) at %s"), *GetNameSafe(Entry.Actor), *GetNameSafe(Block.GetActor()), *GetNameSafe(Block.GetComponent()), *Block.ImpactPoint.ToCompactString()));
		}
	}
	return NewFocus;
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

// ---------------------------------------------------------------- debug (not in shipping)

#if !UE_BUILD_SHIPPING
#include "AssetRegistry/AssetRegistryModule.h"
#include "Containers/Ticker.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Inventory/AshfallItemPickup.h"

// Ashfall.DebugAimTest: puts a few items on the floor in front of the first local player and checks that looking at each one
// (dead on, a little beside it, and just over it) picks that item. Logs one line per try; no keyboard or camera needed.
static FAutoConsoleCommandWithWorldAndArgs CmdDebugAimTest(
	TEXT("Ashfall.DebugAimTest"), TEXT("Ashfall.DebugAimTest [ItemName ...]: lays items (default Nail, WoodPlank, Hammer) in a row in front of the first local player and tries to aim at each."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		AAshfallCharacter* Body = nullptr;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It && !Body; ++It)
		{
			if (It->IsValid() && It->Get()->IsLocalController())
			{
				Body = Cast<AAshfallCharacter>(It->Get()->GetPawn());
			}
		}
		if (!Body)
		{
			UE_LOG(LogAshfall, Warning, TEXT("DebugAimTest: no local player body."));
			return;
		}
		TArray<FString> Names = Args;
		if (Names.IsEmpty())
		{
			Names = { TEXT("Nail"), TEXT("WoodPlank"), TEXT("Hammer") };
		}
		TArray<FAssetData> Assets;
		FAssetRegistryModule::GetRegistry().GetAssetsByClass(UAshfallItemDefinition::StaticClass()->GetClassPathName(), Assets, true);
		const FVector Forward = Body->GetActorForwardVector().GetSafeNormal2D();
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
		const FVector Row = Body->GetActorLocation() - FVector(0.f, 0.f, Body->GetSimpleCollisionHalfHeight()) + Forward * 220.f;
		const FVector Eye = Body->GetPawnViewLocation();
		const FVector Camera = Eye - Forward * 120.f + Right * 40.f + FVector(0.f, 0.f, 20.f);   // about where the shoulder camera sits
		TArray<AAshfallItemPickup*> Laid;
		for (int32 Index = 0; Index < Names.Num(); ++Index)
		{
			for (const FAssetData& Asset : Assets)
			{
				if (Asset.AssetName.ToString().Contains(Names[Index], ESearchCase::IgnoreCase))
				{
					FAshfallItemStack Stack;
					Stack.Item = Cast<UAshfallItemDefinition>(Asset.GetAsset());
					Stack.Count = 1;
					Laid.Add(AAshfallItemPickup::SpawnAt(World, Stack, Row + Right * (35.f * (Index - (Names.Num() - 1) * 0.5f)), 0.f));
					break;
				}
			}
		}
		int32 Tries = 0, Right_ = 0;
		for (AAshfallItemPickup* Pickup : Laid)
		{
			if (!Pickup)
			{
				continue;
			}
			const FVector Middle = Pickup->GetComponentsBoundingBox().GetCenter();
			struct FTry { const TCHAR* Name; FVector Offset; };
			const FTry Cases[] = { {TEXT("dead on"), FVector::ZeroVector}, {TEXT("10 cm beside"), Right * 10.f + FVector(0.f, 0.f, 0.f)},
				{TEXT("10 cm over"), FVector(0.f, 0.f, 10.f)}, {TEXT("20 cm over"), FVector(0.f, 0.f, 20.f)} };
			for (const FTry& Case : Cases)
			{
				const FVector Dir = (Middle + Case.Offset - Camera).GetSafeNormal();
				AActor* Found = Body->FindInteractionTarget(Camera, Dir);
				++Tries;
				Right_ += Found == Pickup ? 1 : 0;
				UE_LOG(LogAshfall, Display, TEXT("DebugAimTest: %s (%s) -> %s %s"), *GetNameSafe(Pickup), Case.Name, *GetNameSafe(Found),
					Found == Pickup ? TEXT("OK") : TEXT("MISS"));
			}
		}
		UE_LOG(LogAshfall, Display, TEXT("DebugAimTest: %d of %d aims picked the right item."), Right_, Tries);
	}));
// Ashfall.DebugAimReal [ItemName]: like DebugAimTest, but through the real thing: the real shoulder camera is turned (the control
// rotation) until its view ray goes through the middle of each item, and what the player's own focus timer picks is logged.
static FAutoConsoleCommandWithWorldAndArgs CmdDebugAimReal(
	TEXT("Ashfall.DebugAimReal"), TEXT("Ashfall.DebugAimReal [ItemName ...]: lays items in a row and aims the real camera at the first; logs what the interaction focus picks."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World->GetFirstPlayerController();
		AAshfallCharacter* Body = PC ? Cast<AAshfallCharacter>(PC->GetPawn()) : nullptr;
		if (!Body || !PC->PlayerCameraManager)
		{
			return;
		}
		TArray<FString> Names = Args;
		if (Names.IsEmpty())
		{
			Names = { TEXT("Nail"), TEXT("WoodPlank"), TEXT("Hammer") };
		}
		TArray<FAssetData> Assets;
		FAssetRegistryModule::GetRegistry().GetAssetsByClass(UAshfallItemDefinition::StaticClass()->GetClassPathName(), Assets, true);
		const FVector Forward = Body->GetActorForwardVector().GetSafeNormal2D();
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
		const FVector Row = Body->GetActorLocation() - FVector(0.f, 0.f, Body->GetSimpleCollisionHalfHeight()) + Forward * 220.f;
		TArray<TWeakObjectPtr<AAshfallItemPickup>> Laid;
		for (int32 Index = 0; Index < Names.Num(); ++Index)
		{
			for (const FAssetData& Asset : Assets)
			{
				if (Asset.AssetName.ToString().Contains(Names[Index], ESearchCase::IgnoreCase))
				{
					FAshfallItemStack Stack;
					Stack.Item = Cast<UAshfallItemDefinition>(Asset.GetAsset());
					Stack.Count = 1;
					Laid.Add(AAshfallItemPickup::SpawnAt(World, Stack, Row + Right * (35.f * (Index - (Names.Num() - 1) * 0.5f)), 0.f));
					break;
				}
			}
		}
		// turn the view toward each item in turn, a few times (the camera moves when the view turns), then read the focus
		TWeakObjectPtr<APlayerController> WeakPC = PC;
		TWeakObjectPtr<AAshfallCharacter> WeakBody = Body;
		for (int32 Target = 0; Target < Laid.Num(); ++Target)
		{
			for (int32 Step = 0; Step < 5; ++Step)
			{
				const float When = 0.5f + Target * 3.f + Step * 0.4f;
				FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakPC, WeakBody, Laid, Target, Step](float)
				{
					APlayerController* Controller = WeakPC.Get();
					AAshfallItemPickup* Wanted = Laid[Target].Get();
					if (!Controller || !Controller->PlayerCameraManager || !Wanted)
					{
						return false;
					}
					const FVector Middle = Wanted->GetComponentsBoundingBox().GetCenter();
					const FVector Camera = Controller->PlayerCameraManager->GetCameraLocation();
					if (Step < 4)
					{
						Controller->SetControlRotation((Middle - Camera).Rotation());
					}
					else if (const AAshfallCharacter* Character = WeakBody.Get())
					{
						AActor* Focus = Character->GetFocusedInteractable();
						TArray<FString> Why;
						Character->FindInteractionTarget(Camera, Controller->GetControlRotation().Vector(), &Why);
						for (const FString& Line : Why)
						{
							UE_LOG(LogAshfall, Display, TEXT("DebugAimReal:   %s"), *Line);
						}
						UE_LOG(LogAshfall, Display, TEXT("DebugAimReal: aimed at %s from camera %s, view %s -> focus %s %s"), *GetNameSafe(Wanted),
							*Camera.ToCompactString(), *Controller->GetControlRotation().ToCompactString(), *GetNameSafe(Focus), Focus == Wanted ? TEXT("OK") : TEXT("MISS"));
					}
					return false;
				}), When);
			}
		}
	}));
#endif
