#include "Building/AshfallBuildPiece.h"

#include "Building/AshfallBarricadeDefinition.h"
#include "Building/AshfallBarricadeSlot.h"
#include "Core/AshfallCollision.h"
#include "Core/AshfallLog.h"
#include "Building/AshfallBuildSettings.h"
#include "Building/AshfallBuildSupplies.h"
#include "Combat/AshfallHealthComponent.h"
#include "Core/AshfallNoise.h"
#include "Inventory/AshfallContainerComponent.h"
#include "Inventory/AshfallLootContainer.h"
#include "EngineUtils.h"
#include "AI/Navigation/NavCollisionBase.h"
#include "Player/AshfallPlayerController.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Net/UnrealNetwork.h"

#define LOCTEXT_NAMESPACE "AshfallBuildPiece"

namespace
{
	/** Seconds between the last blow and the removal of a broken piece (the multicast of the blow has to get out first). */
	constexpr float RemoveDelaySeconds = 1.5f;
	/** A door leaf and the opening slot it closes stand at the same spot; this is how far apart they may be to count as the same (cm). */
	constexpr float DoorSlotMatchCm = 25.f;
}

AAshfallBuildPiece::AAshfallBuildPiece()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicatingMovement(false);   // it never moves; the spawn carries the transform
	NetDormancy = DORM_DormantAll;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);   // a door leaf swings its mesh around a hinge, the actor stays where it was built

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetMobility(EComponentMobility::Movable);   // the mesh is only known at run time
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Mesh->SetCollisionObjectType(ASHFALL_OBJECT_BUILDPIECE);
	Mesh->SetCollisionResponseToChannel(ASHFALL_TRACE_INTERACT, ECR_Block);   // no looting through walls
	Mesh->SetCollisionResponseToChannel(ASHFALL_TRACE_WEAPON, ECR_Block);
	Mesh->SetCanEverAffectNavigation(true);
}

void AAshfallBuildPiece::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAshfallBuildPiece, Definition);
	DOREPLIFETIME(AAshfallBuildPiece, Storage);
	DOREPLIFETIME(AAshfallBuildPiece, bOpen);
	DOREPLIFETIME(AAshfallBuildPiece, OverhangReach);
	DOREPLIFETIME(AAshfallBuildPiece, Dismantler);
	DOREPLIFETIME(AAshfallBuildPiece, DismantleEndsAt);
	DOREPLIFETIME(AAshfallBuildPiece, DismantleSeconds);
}

void AAshfallBuildPiece::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyDefinition();
}

void AAshfallBuildPiece::BeginPlay()
{
	Super::BeginPlay();
	ApplyDefinition();
	if (HasAuthority())
	{
		Health = Definition ? Definition->MaxHealth : 0.f;
		UAshfallBreakableRegistry::Add(this);
		MakeOpenings();
		MakeStorage();
		TellSlots(true);
	}
}

void AAshfallBuildPiece::EndPlay(const EEndPlayReason::Type Reason)
{
	UAshfallBreakableRegistry::Remove(this);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CollapseTimer);
		World->GetTimerManager().ClearTimer(DismantleTimer);
		World->GetTimerManager().ClearTimer(DoorTimer);
	}
	if (HasAuthority())
	{
		TellSlots(false);
		for (const TWeakObjectPtr<AActor>& Slot : OpeningSlots)
		{
			if (Slot.IsValid())
			{
				Slot->Destroy();   // the boards of a gone wall go with it
			}
		}
		OpeningSlots.Reset();
		if (Storage)
		{
			Storage->Destroy();   // a piece that is removed some other way (level end) takes its container along
		}
	}
	Super::EndPlay(Reason);
}

// ---------------------------------------------------------------- IAshfallBreakable (server)

bool AAshfallBuildPiece::IsBreakable() const
{
	// an open door is no obstacle: zombies walk through it
	return HasAuthority() && Definition && Definition->bBreakableByZombies && !bBroken && Health > 0.f && !(Definition->bDoor && bOpen);
}

FVector AAshfallBuildPiece::GetBreakContactPoint(const FVector& From) const
{
	FVector Closest = GetActorLocation();
	Mesh->GetClosestPointOnCollision(From, Closest);
	return Closest;
}

FVector AAshfallBuildPiece::GetBreakStandPoint(const FVector& From) const
{
	const FVector Contact = GetBreakContactPoint(From);
	FVector Away = (From - Contact).GetSafeNormal2D();
	if (Away.IsNearlyZero())
	{
		Away = GetActorForwardVector();
	}
	FVector Point = Contact + Away * (Definition ? Definition->Break.StandOffsetCm : 110.f);
	Point.Z = From.Z;
	return Point;
}

void AAshfallBuildPiece::ApplyStructureDamage(float Amount, AActor* Attacker, const FVector& From)
{
	if (!IsBreakable() || Amount <= 0.f)
	{
		return;
	}
	Health -= Amount;
	const bool bEnds = Health <= 0.f;
	const FVector Contact = GetBreakContactPoint(From);
	const FVector Normal = (From - Contact).GetSafeNormal2D();
	const FVector Point = Contact + FVector(0.f, 0.f, 40.f) + Normal * 6.f;
	UE_LOG(LogAshfall, Log, TEXT("%s hits %s for %.0f, %.0f of %.0f hit points left."), *GetNameSafe(Attacker), *GetName(), Amount,
		FMath::Max(Health, 0.f), Definition->MaxHealth);
	FlushNetDormancy();   // the multicast of a dormant actor would not go out
	Multicast_Hit(Point, Normal, bEnds);
	if (bEnds)
	{
		bBroken = true;
		SwitchOff();
		TellSlots(false);
		ReleaseStorage();
		SetLifeSpan(RemoveDelaySeconds);   // the multicast gets out before the actor is gone
		UE_LOG(LogAshfall, Log, TEXT("%s is broken."), *GetName());
		RecheckSupport(GetWorld());
	}
}

void AAshfallBuildPiece::Collapse()
{
	if (!HasAuthority() || bBroken)
	{
		return;
	}
	bBroken = true;
	bCollapsePending = false;
	if (Dismantler)
	{
		ClearDismantle();   // the work is over (done or the piece fell)
	}
	SwitchOff();
	TellSlots(false);
	FlushNetDormancy();
	Multicast_Hit(Mesh->Bounds.Origin, FVector::UpVector, true);   // debris and sound, and the switch-off on the clients
	ReleaseStorage();
	SetLifeSpan(RemoveDelaySeconds);
	UE_LOG(LogAshfall, Log, TEXT("%s collapses."), *GetName());
	RecheckSupport(GetWorld());
}

// ---------------------------------------------------------------- dismantling (server) and its prompt

double AAshfallBuildPiece::ServerNow() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* State = World ? World->GetGameState() : nullptr;
	return State ? State->GetServerWorldTimeSeconds() : (World ? World->GetTimeSeconds() : 0.0);
}

FVector AAshfallBuildPiece::GetNearestPoint(const FVector& From) const
{
	FVector Closest = GetActorLocation();
	Mesh->GetClosestPointOnCollision(From, Closest);
	return Closest;
}

FText AAshfallBuildPiece::DismantleRefusal(const APawn* Who) const
{
	const UAshfallHealthComponent* WorkerHealth = Who ? Who->FindComponentByClass<UAshfallHealthComponent>() : nullptr;
	if (!Definition || bBroken || !Who || (WorkerHealth && (WorkerHealth->IsDead() || WorkerHealth->IsDowned())))
	{
		return LOCTEXT("NotNow", "You cannot do that now");
	}
	if (Dismantler && Dismantler != Who)
	{
		return LOCTEXT("Busy", "Someone else is working here");
	}
	if (Storage && (!Storage->GetContents()->GetItems().IsEmpty() || Storage->IsLocked()))
	{
		return LOCTEXT("NotEmpty", "Empty the chest first");
	}
	if (!AshfallBuildSupplies::CarriesTool(Who, Definition->ToolTag))
	{
		return LOCTEXT("NoHammer", "You need a hammer");
	}
	if (FVector::Dist(Who->GetActorLocation(), GetNearestPoint(Who->GetActorLocation())) > Definition->MaxWorkerDistanceCm)
	{
		return LOCTEXT("TooFar", "Too far away");
	}
	return FText::GetEmpty();
}

void AAshfallBuildPiece::ToggleDismantle(APawn* Who)
{
	if (!HasAuthority() || !IsValid(Who))
	{
		return;
	}
	if (Dismantler == Who)
	{
		StopDismantle(LOCTEXT("Stopped", "You stop working"));
		return;
	}
	const FText Reason = DismantleRefusal(Who);
	if (!Reason.IsEmpty())
	{
		AAshfallPlayerController::SendNotice(Who, Reason);
		return;
	}
	FlushNetDormancy();
	Dismantler = Who;
	DismantleSeconds = Definition->SecondsToDismantle;
	DismantleEndsAt = ServerNow() + DismantleSeconds;
	DismantleStart = Who->GetActorLocation();
	NextDismantleBlowAt = GetWorld()->GetTimeSeconds();   // the first blow falls at once
	ForceNetUpdate();
	GetWorld()->GetTimerManager().SetTimer(DismantleTimer, this, &AAshfallBuildPiece::CheckDismantle, 0.2f, true);
	UE_LOG(LogAshfall, Log, TEXT("%s starts dismantling %s (%.1f s)."), *GetNameSafe(Who), *GetName(), DismantleSeconds);
	CheckDismantle();
}

void AAshfallBuildPiece::CheckDismantle()
{
	APawn* Who = Dismantler;
	if (!IsValid(Who) || bBroken)
	{
		StopDismantle(FText::GetEmpty());
		return;
	}
	const UAshfallHealthComponent* WorkerHealth = Who->FindComponentByClass<UAshfallHealthComponent>();
	if (WorkerHealth && (WorkerHealth->IsDead() || WorkerHealth->IsDowned()))
	{
		StopDismantle(LOCTEXT("Interrupted", "The work is interrupted"));
		return;
	}
	if (FVector::Dist(Who->GetActorLocation(), DismantleStart) > Definition->MaxWorkerDriftCm
		|| FVector::Dist(Who->GetActorLocation(), GetNearestPoint(Who->GetActorLocation())) > Definition->MaxWorkerDistanceCm)
	{
		StopDismantle(LOCTEXT("MovedAway", "You moved away, the work stops"));
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now >= NextDismantleBlowAt)
	{
		NextDismantleBlowAt = Now + Definition->SecondsBetweenBlows;
		AshfallNoise::Report(this, Who->GetActorLocation(), AshfallNoise::Hammer(), Who);
	}
	if (ServerNow() < DismantleEndsAt)
	{
		return;
	}
	// done: check again, the bag may have changed during the work
	const FText Reason = DismantleRefusal(Who);
	if (!Reason.IsEmpty())
	{
		StopDismantle(Reason);
		return;
	}
	UE_LOG(LogAshfall, Log, TEXT("%s dismantled %s."), *GetNameSafe(Who), *GetName());
	AshfallBuildSupplies::Refund(Who, Definition->Cost, Definition->RefundFraction);
	Collapse();   // clears the work; whatever rested on the piece is looked at
}

void AAshfallBuildPiece::StopDismantle(const FText& Reason)
{
	if (!HasAuthority() || !Dismantler)
	{
		return;
	}
	if (!Reason.IsEmpty())
	{
		AAshfallPlayerController::SendNotice(Dismantler, Reason);
	}
	UE_LOG(LogAshfall, Log, TEXT("%s: work on %s stopped (%s)."), *GetNameSafe(Dismantler), *GetName(), *Reason.ToString());
	ClearDismantle();
}

void AAshfallBuildPiece::ClearDismantle()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DismantleTimer);
	}
	FlushNetDormancy();
	Dismantler = nullptr;
	DismantleEndsAt = 0.0;
	DismantleSeconds = 0.f;
	ForceNetUpdate();
}

bool AAshfallBuildPiece::IsStationNear(const UWorld* World, const FGameplayTag& Station, const FVector& Where, float RadiusCm)
{
	if (!World || !Station.IsValid())
	{
		return false;
	}
	for (TActorIterator<AAshfallBuildPiece> It(World); It; ++It)
	{
		if (It->IsStanding() && It->GetStationTag() == Station && FVector::Dist(It->GetNearestPoint(Where), Where) <= RadiusCm)
		{
			return true;
		}
	}
	return false;
}

void AAshfallBuildPiece::MakeStorage()
{
	if (!Definition || !Definition->bStorage || Storage)
	{
		return;
	}
	const FTransform Where(GetActorRotation(), GetActorLocation());
	if (AAshfallLootContainer* Chest = GetWorld()->SpawnActorDeferred<AAshfallLootContainer>(AAshfallLootContainer::StaticClass(), Where, this, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		Chest->InitStorage(Definition->DisplayName, Definition->StorageGrid);
		Chest->FinishSpawning(Where);
		Storage = Chest;
	}
}

void AAshfallBuildPiece::ReleaseStorage()
{
	if (!HasAuthority() || !Storage)
	{
		return;
	}
	AAshfallLootContainer* Chest = Storage;
	Storage = nullptr;
	Chest->ForceRelease();
	AAshfallLootContainer::SpawnDeathBag(GetWorld(), GetActorLocation(), Chest->GetContents());   // what was inside lies where the chest stood
	Chest->Destroy();
}

bool AAshfallBuildPiece::CanInteract_Implementation(const APawn* Interactor) const
{
	if (bBroken || Dismantler || !IsValid(Interactor))
	{
		return false;
	}
	if (IsDoor() || GetStationTag().IsValid())
	{
		return true;
	}
	return Storage && Storage->CanInteract_Implementation(Interactor);
}

void AAshfallBuildPiece::Interact_Implementation(APawn* Interactor)
{
	if (!HasAuthority() || bBroken || Dismantler)
	{
		return;
	}
	if (IsDoor())
	{
		ToggleDoor(Interactor);
	}
	else if (GetStationTag().IsValid())
	{
		if (AAshfallPlayerController* Controller = Cast<AAshfallPlayerController>(Interactor ? Interactor->GetController() : nullptr))
		{
			Controller->Client_OpenCrafting(GetStationTag());
		}
	}
	else if (Storage)
	{
		Storage->Interact_Implementation(Interactor);
	}
}

FString AAshfallBuildPiece::DescribeNav() const
{
	const UStaticMesh* Shape = Mesh->GetStaticMesh();
	const UNavCollisionBase* Nav = Shape ? Shape->GetNavCollision() : nullptr;
	return FString::Printf(TEXT("nav relevant %s, can affect %s, collision %d, navcollision %s, bounds extent %s"), Mesh->IsNavigationRelevant() ? TEXT("yes") : TEXT("no"),
		Mesh->CanEverAffectNavigation() ? TEXT("yes") : TEXT("no"), static_cast<int32>(Mesh->GetCollisionEnabled()), Nav ? TEXT("yes") : TEXT("none"),
		*Mesh->Bounds.BoxExtent.ToCompactString());
}

// ---------------------------------------------------------------- door leaf

bool AAshfallBuildPiece::ToggleDoor(APawn* Who)
{
	if (!HasAuthority() || !IsDoor() || bBroken || GetWorld()->GetTimeSeconds() < NextDoorToggleAt)
	{
		return false;
	}
	FlushNetDormancy();
	bOpen = !bOpen;
	NextDoorToggleAt = GetWorld()->GetTimeSeconds() + Definition->DoorSwingSeconds;
	StartDoorSwing();
	ForceNetUpdate();
	AshfallNoise::Report(this, GetActorLocation(), AshfallNoise::Door(), Who);
	UE_LOG(LogAshfall, Log, TEXT("%s: %s %s."), *GetNameSafe(Who), bOpen ? TEXT("opens") : TEXT("shuts"), *GetName());
	return true;
}

void AAshfallBuildPiece::OnRep_Open()
{
	StartDoorSwing();
}

void AAshfallBuildPiece::StartDoorSwing()
{
	if (!Definition || !Definition->bDoor || !GetWorld())
	{
		return;
	}
	GetWorld()->GetTimerManager().SetTimer(DoorTimer, this, &AAshfallBuildPiece::StepDoorSwing, 1.f / 30.f, true);
}

void AAshfallBuildPiece::StepDoorSwing()
{
	const float Target = bOpen ? 1.f : 0.f;
	const float Swing = FMath::Max(Definition ? Definition->DoorSwingSeconds : 0.4f, 0.05f);
	DoorAlpha = FMath::FInterpConstantTo(DoorAlpha, Target, 1.f / 30.f, 1.f / Swing);
	PoseDoor();
	if (DoorAlpha == Target)
	{
		GetWorld()->GetTimerManager().ClearTimer(DoorTimer);
	}
}

void AAshfallBuildPiece::PoseDoor()
{
	if (!Definition || !Definition->bDoor)
	{
		return;
	}
	// the leaf turns around the vertical line through the hinge
	const FRotator Turn(0.f, Definition->DoorOpenAngleDegrees * DoorAlpha, 0.f);
	const FVector Hinge = Definition->DoorHingeCm;
	Mesh->SetRelativeLocationAndRotation(Hinge - Turn.RotateVector(Hinge), Turn);
}

void AAshfallBuildPiece::TellSlots(bool bHere)
{
	if (!HasAuthority() || !IsDoor() || !GetWorld() || GetWorld()->bIsTearingDown)
	{
		return;
	}
	for (TActorIterator<AAshfallBarricadeSlot> It(GetWorld()); It; ++It)
	{
		// the opening this leaf closes: the slot's origin is the middle of the doorway's underside, where the leaf stands too
		if (FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < DoorSlotMatchCm && FMath::Abs(It->GetActorLocation().Z - GetActorLocation().Z) < DoorSlotMatchCm)
		{
			It->SetDoorHere(bHere);
		}
	}
}

FText AAshfallBuildPiece::GetInteractionPrompt_Implementation() const
{
	if (!Definition || bBroken)
	{
		return FText::GetEmpty();
	}
	if (IsDoor() && !Dismantler)
	{
		return FText::Format(bOpen ? LOCTEXT("DoorShut", "Shut {0}  (G: dismantle)") : LOCTEXT("DoorOpen", "Open {0}  (G: dismantle)"), Definition->DisplayName);
	}
	if (GetStationTag().IsValid() && !Dismantler)
	{
		return FText::Format(LOCTEXT("StationUse", "Use {0}  (G: dismantle)"), Definition->DisplayName);
	}
	if (Storage && !Dismantler)
	{
		return FText::Format(Storage->IsLocked() ? LOCTEXT("ChestBusy", "{0} (in use)  (G: dismantle)") : LOCTEXT("ChestOpen", "Open {0}  (G: dismantle)"),
			Definition->DisplayName);
	}
	if (Dismantler)
	{
		const APlayerController* Local = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		if (Local && Local->GetPawn() == Dismantler)
		{
			const float Progress = DismantleSeconds > 0.f ? FMath::Clamp(1.f - static_cast<float>(DismantleEndsAt - ServerNow()) / DismantleSeconds, 0.f, 1.f) : 0.f;
			return FText::Format(LOCTEXT("PromptMine", "Dismantling {0}% (G: stop)"), FMath::RoundToInt(Progress * 100.f));
		}
		return FText::Format(LOCTEXT("PromptOther", "{0}: someone is dismantling it"), Definition->DisplayName);
	}
	return FText::Format(LOCTEXT("Prompt", "{0}  (G: dismantle)"), Definition->DisplayName);
}

FGameplayTag AAshfallBuildPiece::GetInteractionTag_Implementation() const
{
	return FGameplayTag::RequestGameplayTag(FName(TEXT("Interaction.BuildPiece")), false);
}

void AAshfallBuildPiece::ScheduleCollapse()
{
	if (bCollapsePending || bBroken || !GetWorld())
	{
		return;
	}
	bCollapsePending = true;
	const UAshfallBuildSettings* Settings = UAshfallBuildSettings::Get();
	const float Delay = Settings->CollapseDelaySeconds + FMath::FRand() * Settings->CollapseStaggerSeconds;
	GetWorld()->GetTimerManager().SetTimer(CollapseTimer, this, &AAshfallBuildPiece::Collapse, FMath::Max(Delay, 0.01f), false);
	UE_LOG(LogAshfall, Log, TEXT("%s has lost its support, falls in %.1f s."), *GetName(), Delay);
}

void AAshfallBuildPiece::RecheckSupport(UWorld* World)
{
	if (!World || World->GetNetMode() == NM_Client)
	{
		return;
	}
	TArray<AAshfallBuildPiece*> Standing;
	for (TActorIterator<AAshfallBuildPiece> It(World); It; ++It)
	{
		if (!It->bBroken && !It->IsActorBeingDestroyed())
		{
			Standing.Add(*It);
		}
	}
	// What is held up: a piece on the ground has reach 0. A piece that rests on a held piece takes its reach; one that only
	// hangs off the side edge of a held piece (a roof tile next to a roof tile) takes its reach + 1. Reach above the limit
	// does not hold (a roof cannot hang out for ever from one wall). Relax until nothing changes.
	const int32 Limit = UAshfallBuildSettings::Get()->MaxOverhangSteps;
	const int32 None = MAX_int32;
	TMap<const AAshfallBuildPiece*, int32> Reach;
	for (const AAshfallBuildPiece* Piece : Standing)
	{
		Reach.Add(Piece, Piece->bOnGround ? 0 : None);
	}
	for (bool bMore = true; bMore;)
	{
		bMore = false;
		for (const AAshfallBuildPiece* Piece : Standing)
		{
			int32& Mine = Reach[Piece];
			for (int32 Index = 0; Index < Piece->SupportedBy.Num(); ++Index)
			{
				const AAshfallBuildPiece* Below = Piece->SupportedBy[Index].Get();
				const int32* BelowReach = Below ? Reach.Find(Below) : nullptr;
				if (!BelowReach || *BelowReach == None)
				{
					continue;
				}
				const int32 Candidate = *BelowReach + (Piece->SupportSteps.IsValidIndex(Index) ? Piece->SupportSteps[Index] : 0);
				if (Candidate <= Limit && Candidate < Mine)
				{
					Mine = Candidate;
					bMore = true;
				}
			}
		}
	}
	for (AAshfallBuildPiece* Piece : Standing)
	{
		const int32 Mine = Reach[Piece];
		if (Mine == None)
		{
			Piece->ScheduleCollapse();
		}
		else if (Piece->OverhangReach != Mine)
		{
			Piece->OverhangReach = static_cast<uint8>(FMath::Clamp(Mine, 0, 255));
			Piece->FlushNetDormancy();
		}
	}
}

void AAshfallBuildPiece::Multicast_Hit_Implementation(FVector_NetQuantize Point, FVector_NetQuantizeNormal Normal, bool bBroke)
{
	if (Definition)
	{
		AshfallBreak::PlayFeedback(this, Definition->Break, Point, Normal, bBroke);
	}
	if (bBroke)
	{
		SwitchOff();
	}
}

void AAshfallBuildPiece::SwitchOff()
{
	Mesh->SetVisibility(false);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);   // the way is open at once, also for the navmesh
}

void AAshfallBuildPiece::OnRep_Definition()
{
	ApplyDefinition();
}

void AAshfallBuildPiece::ApplyDefinition()
{
	if (!Definition || !Definition->Mesh)
	{
		return;
	}
	DoorAlpha = bOpen ? 1.f : 0.f;   // a late joiner sees the door as it is
	PoseDoor();
	Mesh->SetStaticMesh(Definition->Mesh);
	Mesh->SetCollisionResponseToChannel(ECC_Camera, Definition->bBlocksCamera ? ECR_Block : ECR_Ignore);
}

void AAshfallBuildPiece::MakeOpenings()
{
	if (!Definition)
	{
		return;
	}
	for (const FAshfallPieceOpening& Opening : Definition->Openings)
	{
		if (!Opening.Barricade)
		{
			continue;
		}
		// the slot's +X is the side the boards sit on: the inner face of this piece
		const FTransform Where(FRotator(0.f, GetActorRotation().Yaw + InwardAngleDegrees, 0.f), GetActorTransform().TransformPosition(Opening.LocationCm));
		if (AAshfallBarricadeSlot* Slot = GetWorld()->SpawnActorDeferred<AAshfallBarricadeSlot>(AAshfallBarricadeSlot::StaticClass(), Where, this, nullptr,
				ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Slot->InitOpening(Opening.Barricade, Opening.SizeCm);
			Slot->FinishSpawning(Where);
			OpeningSlots.Add(Slot);
		}
	}
}

AAshfallBuildPiece* AAshfallBuildPiece::Spawn(UWorld* World, UAshfallBuildPieceDefinition* Definition, const FTransform& Transform, float InwardAngleDegrees,
	const TArray<AAshfallBuildPiece*>& SupportedBy, bool bOnGround, const TArray<int32>& SupportSteps)
{
	if (!World || World->GetNetMode() == NM_Client || !Definition)
	{
		return nullptr;
	}
	AAshfallBuildPiece* Piece = World->SpawnActorDeferred<AAshfallBuildPiece>(StaticClass(), Transform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Piece)
	{
		Piece->Definition = Definition;
		Piece->bBuiltInGame = true;
		Piece->InwardAngleDegrees = InwardAngleDegrees;
		Piece->bOnGround = bOnGround;
		for (AAshfallBuildPiece* Below : SupportedBy)
		{
			Piece->SupportedBy.Add(Below);
		}
		Piece->SupportSteps = SupportSteps;
		Piece->FinishSpawning(Transform);
		RecheckSupport(World);   // sets its reach (and would drop it at once if it cannot hold)
	}
	return Piece;
}

AAshfallBuildPiece* AAshfallBuildPiece::SpawnRestored(UWorld* World, UAshfallBuildPieceDefinition* Definition, const FTransform& Transform, float InwardAngleDegrees, bool bOnGround)
{
	if (!World || World->GetNetMode() == NM_Client || !Definition)
	{
		return nullptr;
	}
	AAshfallBuildPiece* Piece = World->SpawnActorDeferred<AAshfallBuildPiece>(StaticClass(), Transform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Piece)
	{
		Piece->Definition = Definition;
		Piece->bBuiltInGame = true;
		Piece->InwardAngleDegrees = InwardAngleDegrees;
		Piece->bOnGround = bOnGround;
		Piece->FinishSpawning(Transform);
	}
	return Piece;
}

void AAshfallBuildPiece::RestoreSupports(const TArray<AAshfallBuildPiece*>& Below, const TArray<int32>& Steps)
{
	SupportedBy.Reset();
	for (AAshfallBuildPiece* Piece : Below)
	{
		SupportedBy.Add(Piece);
	}
	SupportSteps = Steps;
}

void AAshfallBuildPiece::RestoreState(float NewHealth, bool bNewOpen)
{
	if (!HasAuthority() || bBroken)
	{
		return;
	}
	Health = FMath::Clamp(NewHealth, 1.f, Definition ? Definition->MaxHealth : NewHealth);
	if (IsDoor() && bOpen != bNewOpen)
	{
		FlushNetDormancy();
		bOpen = bNewOpen;
		DoorAlpha = bOpen ? 1.f : 0.f;
		PoseDoor();
		ForceNetUpdate();
	}
}

#undef LOCTEXT_NAMESPACE
