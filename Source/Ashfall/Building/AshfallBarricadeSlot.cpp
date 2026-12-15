#include "Building/AshfallBarricadeSlot.h"
#include "Building/AshfallBarricadeDefinition.h"
#include "Building/AshfallBreakable.h"
#include "Building/AshfallBuildSupplies.h"

#include "Combat/AshfallHealthComponent.h"
#include "Core/AshfallCollision.h"
#include "Core/AshfallLog.h"
#include "Core/AshfallNoise.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Player/AshfallPlayerController.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "AshfallBarricade"

namespace
{
	/** The server looks at a running job this often (seconds). */
	constexpr float WorkCheckSeconds = 0.2f;
}

AAshfallBarricadeSlot::AAshfallBarricadeSlot()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicatingMovement(false);
	NetDormancy = DORM_DormantAll;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	AimBox = CreateDefaultSubobject<UBoxComponent>(TEXT("AimBox"));
	AimBox->SetupAttachment(Root);
	AimBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	AimBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	AimBox->SetCollisionResponseToChannel(ASHFALL_TRACE_INTERACT, ECR_Block);
	AimBox->SetCanEverAffectNavigation(false);

	for (int32 Index = 0; Index < MaxLayers; ++Index)
	{
		UStaticMeshComponent* Layer = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Layer%d"), Index));
		Layer->SetupAttachment(Root);
		Layer->SetMobility(EComponentMobility::Movable);   // meshes come from the definition, layers appear at run time
		Layer->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Layer->SetCollisionObjectType(ASHFALL_OBJECT_BUILDPIECE);
		Layer->SetCollisionResponseToChannel(ASHFALL_TRACE_INTERACT, ECR_Block);   // aim at the boards to tear them down
		Layer->SetCollisionResponseToChannel(ASHFALL_TRACE_WEAPON, ECR_Block);
		Layer->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		Layer->SetCanEverAffectNavigation(true);
		Boards.Add(Layer);
	}
}

void AAshfallBarricadeSlot::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAshfallBarricadeSlot, Definition);
	DOREPLIFETIME(AAshfallBarricadeSlot, OpeningSizeCm);
	DOREPLIFETIME(AAshfallBarricadeSlot, LayerCount);
	DOREPLIFETIME(AAshfallBarricadeSlot, bDoorHere);
	DOREPLIFETIME(AAshfallBarricadeSlot, WorkKind);
	DOREPLIFETIME(AAshfallBarricadeSlot, Worker);
	DOREPLIFETIME(AAshfallBarricadeSlot, WorkEndsAt);
	DOREPLIFETIME(AAshfallBarricadeSlot, WorkSeconds);
}

void AAshfallBarricadeSlot::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyDefinition();
	ShowLayers();
}

void AAshfallBarricadeSlot::BeginPlay()
{
	Super::BeginPlay();
	ApplyDefinition();
	ShowLayers();
	if (HasAuthority())
	{
		LayerHealth = Definition ? Definition->HealthPerLayer : 0.f;
		UAshfallBreakableRegistry::Add(this);
	}
}

void AAshfallBarricadeSlot::EndPlay(const EEndPlayReason::Type Reason)
{
	UAshfallBreakableRegistry::Remove(this);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(WorkTimer);
	}
	Super::EndPlay(Reason);
}

void AAshfallBarricadeSlot::OnRep_LayerCount()
{
	ShowLayers();
}

void AAshfallBarricadeSlot::OnRep_Setup()
{
	ApplyDefinition();
	ShowLayers();
}

void AAshfallBarricadeSlot::InitOpening(UAshfallBarricadeDefinition* InDefinition, const FVector2D& InSizeCm)
{
	Definition = InDefinition;
	OpeningSizeCm = InSizeCm;
}

int32 AAshfallBarricadeSlot::GetMaxLayers() const
{
	return Definition ? FMath::Min(Definition->LayerMeshes.Num(), MaxLayers) : 0;
}

void AAshfallBarricadeSlot::ApplyDefinition()
{
	const FVector2D Size = OpeningSizeCm;
	AimBox->SetBoxExtent(FVector(AimDepthCm, Size.X * 0.5f, Size.Y * 0.5f));
	AimBox->SetRelativeLocation(FVector(0.f, 0.f, Size.Y * 0.5f));
	for (int32 Index = 0; Index < Boards.Num(); ++Index)
	{
		UStaticMesh* Mesh = Definition && Definition->LayerMeshes.IsValidIndex(Index) ? Definition->LayerMeshes[Index].Get() : nullptr;
		if (Boards[Index]->GetStaticMesh() != Mesh)
		{
			Boards[Index]->SetStaticMesh(Mesh);
		}
	}
}

void AAshfallBarricadeSlot::ShowLayers()
{
	// in the editor all layers show, so that the fit can be seen; in the game only the boarded ones
	const bool bGame = GetWorld() && GetWorld()->IsGameWorld();
	const int32 Boarded = FMath::Min(LayerCount, GetMaxLayers());
	for (int32 Index = 0; Index < Boards.Num(); ++Index)
	{
		const bool bHasMesh = Boards[Index]->GetStaticMesh() != nullptr;
		const bool bOn = bHasMesh && (bGame ? Index < Boarded : true);
		Boards[Index]->SetVisibility(bOn);
		Boards[Index]->SetCollisionEnabled(bOn && bGame ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}
}

void AAshfallBarricadeSlot::SetLayerCount(int32 NewCount)
{
	if (!HasAuthority())
	{
		return;
	}
	FlushNetDormancy();
	LayerCount = FMath::Clamp(NewCount, 0, GetMaxLayers());
	LayerHealth = Definition ? Definition->HealthPerLayer : 0.f;   // the outer layer is a different one now
	ShowLayers();
	ForceNetUpdate();
}

void AAshfallBarricadeSlot::RestoreLayers(int32 NewCount, float NewLayerHealth)
{
	CancelWork(FText::GetEmpty());
	SetLayerCount(NewCount);
	if (LayerCount > 0 && Definition)
	{
		LayerHealth = FMath::Clamp(NewLayerHealth, 1.f, Definition->HealthPerLayer);
	}
}

void AAshfallBarricadeSlot::DebugSetLayers(int32 NewCount)
{
	CancelWork(FText::GetEmpty());
	SetLayerCount(NewCount);
}

double AAshfallBarricadeSlot::ServerNow() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* State = World ? World->GetGameState() : nullptr;
	return State ? State->GetServerWorldTimeSeconds() : (World ? World->GetTimeSeconds() : 0.0);
}

float AAshfallBarricadeSlot::WorkProgress() const
{
	return WorkSeconds > 0.f ? FMath::Clamp(1.f - static_cast<float>(WorkEndsAt - ServerNow()) / WorkSeconds, 0.f, 1.f) : 0.f;
}

const APawn* AAshfallBarricadeSlot::LocalViewer() const
{
	const APlayerController* Player = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return Player ? Player->GetPawn() : nullptr;
}

// ---------------------------------------------------------------- IAshfallInteractable

void AAshfallBarricadeSlot::SetDoorHere(bool bHere)
{
	if (!HasAuthority() || bDoorHere == bHere)
	{
		return;
	}
	if (bHere && WorkKind != EAshfallBarricadeWork::None)
	{
		CancelWork(FText::GetEmpty());
	}
	FlushNetDormancy();
	bDoorHere = bHere;
	OnRep_Door();
	ForceNetUpdate();
}

void AAshfallBarricadeSlot::OnRep_Door()
{
	// the door is what one aims at now, not the opening
	AimBox->SetCollisionEnabled(bDoorHere ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
}

FText AAshfallBarricadeSlot::GetInteractionPrompt_Implementation() const
{
	if (!Definition || GetMaxLayers() == 0 || bDoorHere)
	{
		return FText::GetEmpty();
	}
	const FText Name = Definition->DisplayName;
	if (WorkKind != EAshfallBarricadeWork::None)
	{
		const int32 Percent = FMath::RoundToInt(WorkProgress() * 100.f);
		const bool bMine = Worker && Worker == LocalViewer();
		const FText Doing = WorkKind == EAshfallBarricadeWork::BoardingUp ? LOCTEXT("BoardingUp", "Boarding up") : LOCTEXT("TearingDown", "Tearing down");
		return bMine ? FText::Format(LOCTEXT("WorkMine", "{0} {1}% (E: stop)"), Doing, Percent)
			: FText::Format(LOCTEXT("WorkOther", "{0}: someone is {1}"), Name, Doing.ToLower());
	}
	const int32 Max = GetMaxLayers();
	if (LayerCount >= Max)
	{
		return FText::Format(LOCTEXT("PromptFull", "{0}: fully boarded up {1}/{1}  (G: tear down)"), Name, Max);
	}
	if (LayerCount > 0)
	{
		return FText::Format(LOCTEXT("PromptSome", "Board up {0} ({1}/{2})  (G: tear down)"), Name, LayerCount, Max);
	}
	return FText::Format(LOCTEXT("PromptNone", "Board up {0} (0/{1})"), Name, Max);
}

bool AAshfallBarricadeSlot::CanInteract_Implementation(const APawn* Interactor) const
{
	if (!Definition || !IsValid(Interactor) || bDoorHere)
	{
		return false;
	}
	if (WorkKind != EAshfallBarricadeWork::None)
	{
		return Worker == Interactor;   // the worker presses E again to stop
	}
	return LayerCount < GetMaxLayers();
}

void AAshfallBarricadeSlot::Interact_Implementation(APawn* Interactor)
{
	if (!HasAuthority() || !IsValid(Interactor))
	{
		return;
	}
	if (WorkKind != EAshfallBarricadeWork::None)
	{
		if (Worker == Interactor)
		{
			CancelWork(LOCTEXT("Stopped", "You stop working"));
		}
		return;
	}
	BeginWork(Interactor, EAshfallBarricadeWork::BoardingUp);
}

FGameplayTag AAshfallBarricadeSlot::GetInteractionTag_Implementation() const
{
	return FGameplayTag::RequestGameplayTag(FName(TEXT("Interaction.Barricade")), false);
}

void AAshfallBarricadeSlot::TearDown(APawn* Who)
{
	if (HasAuthority() && IsValid(Who) && WorkKind == EAshfallBarricadeWork::None)
	{
		BeginWork(Who, EAshfallBarricadeWork::TearingDown);
	}
}

// ---------------------------------------------------------------- IAshfallBreakable (server)

bool AAshfallBarricadeSlot::IsBreakable() const
{
	if (!HasAuthority() || !Definition || LayerCount <= 0)
	{
		return false;
	}
	// every layer built: the barricade holds, zombies give up on it (the player can still tear it down)
	return !(Definition->bFullBarricadeHoldsAgainstZombies && LayerCount >= GetMaxLayers());
}

FVector AAshfallBarricadeSlot::GetBreakContactPoint(const FVector& From) const
{
	// the nearest point on the opening's centre line, at its floor
	const FVector Origin = GetActorLocation();
	const float HalfWidth = OpeningSizeCm.X * 0.5f;
	const float Along = FMath::Clamp(static_cast<float>(FVector::DotProduct(From - Origin, GetActorRightVector())), -HalfWidth, HalfWidth);
	return Origin + GetActorRightVector() * Along;
}

FVector AAshfallBarricadeSlot::GetBreakStandPoint(const FVector& From) const
{
	const float Side = FVector::DotProduct(From - GetActorLocation(), GetActorForwardVector()) >= 0.f ? 1.f : -1.f;
	const float Offset = Definition ? Definition->Break.StandOffsetCm : 110.f;
	FVector Point = GetBreakContactPoint(From) + GetActorForwardVector() * Side * Offset;
	Point.Z = From.Z;
	return Point;
}

void AAshfallBarricadeSlot::ApplyStructureDamage(float Amount, AActor* Attacker, const FVector& From)
{
	if (!IsBreakable() || Amount <= 0.f)
	{
		return;
	}
	LayerHealth -= Amount;
	const bool bBroke = LayerHealth <= 0.f;
	const float Side = FVector::DotProduct(From - GetActorLocation(), GetActorForwardVector()) >= 0.f ? 1.f : -1.f;
	const FVector Normal = GetActorForwardVector() * Side;
	const FVector Point = GetBreakContactPoint(From) + FVector(0.f, 0.f, FMath::Min(OpeningSizeCm.Y * 0.5f, 110.f)) + Normal * 8.f;
	UE_LOG(LogAshfall, Log, TEXT("%s hits %s for %.0f, outer layer has %.0f of %.0f left (layers %d)."), *GetNameSafe(Attacker), *GetName(),
		Amount, FMath::Max(LayerHealth, 0.f), Definition->HealthPerLayer, LayerCount);
	FlushNetDormancy();   // the multicast of a dormant actor would not go out
	Multicast_Hit(Point, Normal, bBroke);
	if (bBroke)
	{
		SetLayerCount(LayerCount - 1);
		UE_LOG(LogAshfall, Log, TEXT("%s: a layer is broken, %d of %d left."), *GetName(), LayerCount, GetMaxLayers());
	}
}

void AAshfallBarricadeSlot::Multicast_Hit_Implementation(FVector_NetQuantize Point, FVector_NetQuantizeNormal Normal, bool bBroke)
{
	if (Definition)
	{
		AshfallBreak::PlayFeedback(this, Definition->Break, Point, Normal, bBroke);
	}
}

// ---------------------------------------------------------------- the work (server)

FText AAshfallBarricadeSlot::RefuseReason(const APawn* Who, EAshfallBarricadeWork Kind) const
{
	if (!Definition || GetMaxLayers() == 0)
	{
		return LOCTEXT("NotHere", "This cannot be boarded up");
	}
	const UAshfallHealthComponent* Health = Who ? Who->FindComponentByClass<UAshfallHealthComponent>() : nullptr;
	if (!Who || (Health && (Health->IsDead() || Health->IsDowned())))
	{
		return LOCTEXT("NotNow", "You cannot do that now");
	}
	if (bDoorHere)
	{
		return LOCTEXT("DoorInTheWay", "A door is in the way");
	}
	if (Worker && Worker != Who)
	{
		return LOCTEXT("Busy", "Someone else is working here");
	}
	if (Kind == EAshfallBarricadeWork::BoardingUp && LayerCount >= GetMaxLayers())
	{
		return LOCTEXT("Full", "Already fully boarded up");
	}
	if (Kind == EAshfallBarricadeWork::TearingDown && LayerCount <= 0)
	{
		return LOCTEXT("Empty", "There is nothing to tear down");
	}
	if (!AshfallBuildSupplies::CarriesTool(Who, Definition->ToolTag))
	{
		return LOCTEXT("NoHammer", "You need a hammer");
	}
	if (Kind == EAshfallBarricadeWork::BoardingUp)
	{
		if (const FAshfallBuildCost* Missing = AshfallBuildSupplies::FindMissing(Who, Definition->CostPerLayer))
		{
			return FText::Format(LOCTEXT("NoMaterial", "Not enough material: {0} x {1}"), Missing->Count,
				Missing->Item ? Missing->Item->DisplayName : FText::GetEmpty());
		}
	}
	return FText::GetEmpty();
}

void AAshfallBarricadeSlot::BeginWork(APawn* Who, EAshfallBarricadeWork Kind)
{
	const FText Reason = RefuseReason(Who, Kind);
	if (!Reason.IsEmpty())
	{
		AAshfallPlayerController::SendNotice(Who, Reason);
		return;
	}

	FlushNetDormancy();
	WorkKind = Kind;
	Worker = Who;
	WorkSeconds = Kind == EAshfallBarricadeWork::BoardingUp ? Definition->SecondsToBoardUp : Definition->SecondsToTearDown;
	WorkEndsAt = ServerNow() + WorkSeconds;
	WorkStartLocation = Who->GetActorLocation();
	NextBlowAt = GetWorld()->GetTimeSeconds();   // the first blow falls at once
	ForceNetUpdate();

	GetWorld()->GetTimerManager().SetTimer(WorkTimer, this, &AAshfallBarricadeSlot::CheckWork, WorkCheckSeconds, true);
	UE_LOG(LogAshfall, Log, TEXT("%s: %s %s (layers %d of %d, %.1f s)."), *GetNameSafe(Who),
		Kind == EAshfallBarricadeWork::BoardingUp ? TEXT("starts boarding up") : TEXT("starts tearing down"), *GetName(), LayerCount,
		GetMaxLayers(), WorkSeconds);
	CheckWork();
}

void AAshfallBarricadeSlot::CheckWork()
{
	if (WorkKind == EAshfallBarricadeWork::None)
	{
		ClearWork();
		return;
	}
	const APawn* Who = Worker;
	const UAshfallHealthComponent* Health = Who ? Who->FindComponentByClass<UAshfallHealthComponent>() : nullptr;
	if (!IsValid(Who) || (Health && (Health->IsDead() || Health->IsDowned())))
	{
		CancelWork(LOCTEXT("Interrupted", "The work is interrupted"));
		return;
	}
	if (FVector::Dist(Who->GetActorLocation(), WorkStartLocation) > Definition->MaxWorkerDriftCm
		|| FVector::Dist(Who->GetActorLocation(), GetActorLocation()) > Definition->MaxWorkerDistanceCm)
	{
		CancelWork(LOCTEXT("MovedAway", "You moved away, the work stops"));
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (Now >= NextBlowAt)
	{
		NextBlowAt = Now + Definition->SecondsBetweenBlows;
		const FGameplayTag Kind = Definition->NoiseKind.IsValid() ? Definition->NoiseKind : AshfallNoise::Hammer();
		AshfallNoise::Report(this, Who->GetActorLocation(), Kind, const_cast<APawn*>(Who));
	}
	if (ServerNow() >= WorkEndsAt)
	{
		FinishWork();
	}
}

void AAshfallBarricadeSlot::FinishWork()
{
	APawn* Who = Worker;
	const EAshfallBarricadeWork Kind = WorkKind;
	// check again, the bag may have changed during the work
	const FText Reason = RefuseReason(Who, Kind);
	if (!Reason.IsEmpty())
	{
		CancelWork(Reason);
		return;
	}
	if (Kind == EAshfallBarricadeWork::BoardingUp)
	{
		AshfallBuildSupplies::Take(Who, Definition->CostPerLayer);
		SetLayerCount(LayerCount + 1);
	}
	else
	{
		AshfallBuildSupplies::Refund(Who, Definition->CostPerLayer, Definition->RefundFraction);
		SetLayerCount(LayerCount - 1);
	}
	UE_LOG(LogAshfall, Log, TEXT("%s: %s done, %s has %d of %d layers."), *GetNameSafe(Who),
		Kind == EAshfallBarricadeWork::BoardingUp ? TEXT("boarding up") : TEXT("tearing down"), *GetName(), LayerCount, GetMaxLayers());
	ClearWork();
}

void AAshfallBarricadeSlot::CancelWork(const FText& Reason)
{
	if (!HasAuthority() || WorkKind == EAshfallBarricadeWork::None)
	{
		return;
	}
	if (!Reason.IsEmpty())
	{
		AAshfallPlayerController::SendNotice(Worker, Reason);
	}
	UE_LOG(LogAshfall, Log, TEXT("%s: work on %s stopped (%s)."), *GetNameSafe(Worker), *GetName(), *Reason.ToString());
	ClearWork();
}

void AAshfallBarricadeSlot::ClearWork()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(WorkTimer);
	}
	FlushNetDormancy();
	WorkKind = EAshfallBarricadeWork::None;
	Worker = nullptr;
	WorkSeconds = 0.f;
	WorkEndsAt = 0.0;
	ForceNetUpdate();
}

// ---------------------------------------------------------------- debug (console)

#if !UE_BUILD_SHIPPING
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"

// Ashfall.DebugBarricade [Layers]: lists every slot with its layers and, with a number, sets all slots to that many layers
// (server only, no cost). Logs whether the opening can still be walked through, so the navmesh cut can be checked.
static FAutoConsoleCommandWithWorldAndArgs CmdDebugBarricade(
	TEXT("Ashfall.DebugBarricade"), TEXT("Ashfall.DebugBarricade [Layers]: lists the barricade slots; with a number sets all of them (server only)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World)
		{
			return;
		}
		const bool bSet = Args.Num() > 0 && World->GetNetMode() != NM_Client;
		const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		int32 Count = 0;
		for (TActorIterator<AAshfallBarricadeSlot> It(World); It; ++It)
		{
			++Count;
			if (bSet)
			{
				It->DebugSetLayers(FCString::Atoi(*Args[0]));
			}
			FNavLocation Spot;
			const bool bWalkable = Navigation && Navigation->ProjectPointToNavigation(It->GetActorLocation() + FVector(0.f, 0.f, 20.f), Spot, FVector(10.f, 10.f, 60.f));
			UE_LOG(LogAshfall, Display, TEXT("Barricade %s at %s yaw %.0f: layers %d of %d, work %d, walkable in the opening: %s"), *It->GetName(),
				*It->GetActorLocation().ToCompactString(), It->GetActorRotation().Yaw, It->GetLayerCount(), It->GetMaxLayers(), static_cast<int32>(It->GetWorkKind()),
				bWalkable ? TEXT("yes") : TEXT("no"));
		}
		UE_LOG(LogAshfall, Display, TEXT("Barricade: %d slots"), Count);
	}));

// Ashfall.DebugBarricadePath <X1> <Y1> <X2> <Y2>: is there a way over the navmesh from one point to the other? Logs whether both
// points are on the navmesh, and whether the path is complete, and its length (server only).
static FAutoConsoleCommandWithWorldAndArgs CmdDebugBarricadePath(
	TEXT("Ashfall.DebugBarricadePath"), TEXT("Ashfall.DebugBarricadePath <X1> <Y1> <X2> <Y2>: navmesh path between two points on the floor."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UNavigationSystemV1* Navigation = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
		if (!Navigation || World->GetNetMode() == NM_Client || Args.Num() < 4)
		{
			return;
		}
		const FVector From(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), 20.f);
		const FVector To(FCString::Atof(*Args[2]), FCString::Atof(*Args[3]), 20.f);
		FNavLocation A, B;
		const bool bA = Navigation->ProjectPointToNavigation(From, A, FVector(60.f, 60.f, 200.f));
		const bool bB = Navigation->ProjectPointToNavigation(To, B, FVector(60.f, 60.f, 200.f));
		if (!bA || !bB)
		{
			UE_LOG(LogAshfall, Display, TEXT("BarricadePath: from on navmesh %s, to on navmesh %s"), bA ? TEXT("yes") : TEXT("no"), bB ? TEXT("yes") : TEXT("no"));
			return;
		}
		const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, A.Location, B.Location);
		UE_LOG(LogAshfall, Display, TEXT("BarricadePath: path %s, %s, length %.0f cm (straight %.0f cm)"), Path && Path->IsValid() ? TEXT("valid") : TEXT("none"),
			Path && Path->IsPartial() ? TEXT("PARTIAL") : TEXT("complete"), Path ? Path->GetPathLength() : 0.f, FVector::Dist(A.Location, B.Location));
	}));

// Ashfall.DebugBoard <Up|Down> [PlayerIndex]: the player works on the slot nearest to them, through the same
// path as the E and G keys (server only, all rules apply: hammer, material, distance).
static FAutoConsoleCommandWithWorldAndArgs CmdDebugBoard(
	TEXT("Ashfall.DebugBoard"), TEXT("Ashfall.DebugBoard <Up|Down> [PlayerIndex]: the player boards up or tears down the nearest opening (server only)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 1)
		{
			return;
		}
		const int32 Index = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
		int32 Seen = 0;
		APawn* Body = nullptr;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			APawn* Candidate = It->Get() ? It->Get()->GetPawn() : nullptr;
			if (Candidate && Seen++ == Index)
			{
				Body = Candidate;
				break;
			}
		}
		AAshfallBarricadeSlot* Nearest = nullptr;
		for (TActorIterator<AAshfallBarricadeSlot> It(World); Body && It; ++It)
		{
			if (!Nearest || FVector::DistSquared(It->GetActorLocation(), Body->GetActorLocation()) < FVector::DistSquared(Nearest->GetActorLocation(), Body->GetActorLocation()))
			{
				Nearest = *It;
			}
		}
		if (!Body || !Nearest)
		{
			UE_LOG(LogAshfall, Warning, TEXT("DebugBoard: no player or no slot."));
			return;
		}
		UE_LOG(LogAshfall, Display, TEXT("DebugBoard: %s works on %s (%.0f cm away), layers %d"), *Body->GetName(), *Nearest->GetName(),
			FVector::Dist(Body->GetActorLocation(), Nearest->GetActorLocation()), Nearest->GetLayerCount());
		if (Args[0].Equals(TEXT("Down"), ESearchCase::IgnoreCase))
		{
			Nearest->TearDown(Body);
		}
		else if (IAshfallInteractable::Execute_CanInteract(Nearest, Body))
		{
			IAshfallInteractable::Execute_Interact(Nearest, Body);
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE

