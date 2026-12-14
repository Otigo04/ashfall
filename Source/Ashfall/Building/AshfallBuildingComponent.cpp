#include "Building/AshfallBuildingComponent.h"
#include "Building/AshfallBuildPiece.h"
#include "Building/AshfallBuildSettings.h"

#include "Combat/AshfallHealthComponent.h"
#include "Core/AshfallCollision.h"
#include "Core/AshfallLog.h"
#include "Inventory/AshfallInventoryComponent.h"
#include "Player/AshfallPlayerController.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavigationSystem.h"

#define LOCTEXT_NAMESPACE "AshfallBuilding"

namespace
{
	/** A floor is at least this level (Z of its normal) and at most this far above or below the piece's underside. */
	constexpr float MinFloorNormalZ = 0.9f;
	constexpr float FloorToleranceCm = 6.f;
	/** The space test starts this far above the underside, so the floor itself does not count. */
	constexpr float FloorGapCm = 5.f;
	/** How far above or below the feet of the builder a piece may stand. */
	constexpr float MaxHeightDifferenceCm = 150.f;
	/** The view may be traced this far past the reach, the camera sits behind the body. */
	constexpr float CameraSlackCm = 500.f;
}

UAshfallBuildingComponent::UAshfallBuildingComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;   // only while the preview is out
	SetIsReplicatedByDefault(true);
}

void UAshfallBuildingComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	StopBuildMode();
	Super::EndPlay(Reason);
}

bool UAshfallBuildingComponent::CanOwnerAct() const
{
	const AActor* Owner = GetOwner();
	const UAshfallHealthComponent* Health = Owner ? Owner->FindComponentByClass<UAshfallHealthComponent>() : nullptr;
	return Owner && !(Health && (Health->IsDead() || Health->IsDowned()));
}

const UAshfallBuildPieceDefinition* UAshfallBuildingComponent::GetSelected() const
{
	const TArray<TSoftObjectPtr<UAshfallBuildPieceDefinition>>& Pieces = UAshfallBuildSettings::Get()->Pieces;
	return Pieces.IsValidIndex(Selected) ? Pieces[Selected].LoadSynchronous() : nullptr;
}

void UAshfallBuildingComponent::StartBuildMode()
{
	const APawn* Body = Cast<APawn>(GetOwner());
	if (bBuilding || !Body || !Body->IsLocallyControlled() || !CanOwnerAct() || !GetSelected())
	{
		return;
	}
	bBuilding = true;
	SetComponentTickEnabled(true);
	UpdatePreview();
}

void UAshfallBuildingComponent::StopBuildMode()
{
	bBuilding = false;
	SetComponentTickEnabled(false);
	if (Ghost)
	{
		Ghost->Destroy();
		Ghost = nullptr;
		GhostMaterial = nullptr;
	}
}

void UAshfallBuildingComponent::Rotate()
{
	ExtraYaw = FMath::Fmod(ExtraYaw + UAshfallBuildSettings::Get()->RotateStepDegrees, 360.f);
}

void UAshfallBuildingComponent::NextPiece()
{
	const int32 Count = UAshfallBuildSettings::Get()->Pieces.Num();
	Selected = Count > 0 ? (Selected + 1) % Count : 0;
}

void UAshfallBuildingComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	const APawn* Body = Cast<APawn>(GetOwner());
	if (!bBuilding || !Body || !Body->IsLocallyControlled() || !CanOwnerAct())
	{
		StopBuildMode();
		return;
	}
	UpdatePreview();
}

void UAshfallBuildingComponent::UpdatePreview()
{
	const APawn* Body = Cast<APawn>(GetOwner());
	const APlayerController* Player = Body ? Cast<APlayerController>(Body->GetController()) : nullptr;
	const UAshfallBuildPieceDefinition* Piece = GetSelected();
	if (!Player || !Piece || !Piece->Mesh)
	{
		return;
	}
	const UAshfallBuildSettings* Settings = UAshfallBuildSettings::Get();

	FVector ViewFrom;
	FRotator ViewAt;
	Player->GetPlayerViewPoint(ViewFrom, ViewAt);
	const FVector ViewTo = ViewFrom + ViewAt.Vector() * (Settings->MaxDistanceCm + CameraSlackCm);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallBuildAim), false, Body);
	FHitResult Aim;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Aim, ViewFrom, ViewTo, ECC_Visibility, Params);
	FVector Spot = bHit ? FVector(Aim.ImpactPoint) : ViewTo;

	// never farther than the reach, then down onto whatever floor is there
	const FVector Feet = Body->GetActorLocation() - FVector(0.f, 0.f, Body->GetSimpleCollisionHalfHeight());
	FVector Flat = Spot - Feet;
	Flat.Z = 0.f;
	Flat = Flat.GetClampedToMaxSize(Settings->MaxDistanceCm);
	Spot = FVector(Feet.X + Flat.X, Feet.Y + Flat.Y, Feet.Z);
	FHitResult Floor;
	if (GetWorld()->LineTraceSingleByChannel(Floor, Spot + FVector(0.f, 0.f, MaxHeightDifferenceCm),
		Spot - FVector(0.f, 0.f, MaxHeightDifferenceCm), ECC_Visibility, Params))
	{
		Spot.Z = Floor.ImpactPoint.Z;
	}

	// across the view, in steps, so that pieces placed one after another line up
	const float Step = Settings->RotateStepDegrees;
	const float Yaw = FRotator::NormalizeAxis(FMath::GridSnap(ViewAt.Yaw + 90.f, Step) + ExtraYaw);
	Preview = SnapToNeighbours(*Piece, FTransform(FRotator(0.f, Yaw, 0.f), Spot));
	PreviewCheck = Check(Piece, Preview);
	ShowGhost();
}

FTransform UAshfallBuildingComponent::SnapToNeighbours(const UAshfallBuildPieceDefinition& Piece, const FTransform& Wanted) const
{
	const float Reach = UAshfallBuildSettings::Get()->SnapDistanceCm;
	if (Piece.SnapPointsCm.IsEmpty() || Reach <= 0.f || !Piece.Mesh)
	{
		return Wanted;
	}
	TArray<FOverlapResult> Near;
	GetWorld()->OverlapMultiByObjectType(Near, Wanted.GetLocation(), FQuat::Identity, FCollisionObjectQueryParams(ASHFALL_OBJECT_BUILDPIECE),
		FCollisionShape::MakeSphere(Piece.Mesh->GetBounds().SphereRadius * 2.f + Reach));

	float BestSq = FMath::Square(Reach);
	FVector Shift = FVector::ZeroVector;
	for (const FOverlapResult& Result : Near)
	{
		const AAshfallBuildPiece* Other = Cast<AAshfallBuildPiece>(Result.GetActor());
		if (!Other || !Other->GetDefinition())
		{
			continue;
		}
		for (const FVector& Theirs : Other->GetDefinition()->SnapPointsCm)
		{
			const FVector Target = Other->GetActorTransform().TransformPosition(Theirs);
			for (const FVector& Mine : Piece.SnapPointsCm)
			{
				const FVector Delta = Target - Wanted.TransformPosition(Mine);
				const FVector Moved = Wanted.GetLocation() + Delta;
				// not into the piece it would join (that happens when the own point is on the far side)
				if (Delta.SizeSquared() < BestSq && FVector::Dist2D(Moved, Other->GetActorLocation()) > Piece.Mesh->GetBounds().BoxExtent.X * 0.5f)
				{
					BestSq = Delta.SizeSquared();
					Shift = Delta;
				}
			}
		}
	}
	FTransform Snapped = Wanted;
	Snapped.AddToTranslation(Shift);
	return Snapped;
}

void UAshfallBuildingComponent::ShowGhost()
{
	const UAshfallBuildPieceDefinition* Piece = GetSelected();
	if (!Piece || !Piece->Mesh)
	{
		return;
	}
	const UAshfallBuildSettings* Settings = UAshfallBuildSettings::Get();
	if (!Ghost)
	{
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Spawn.ObjectFlags |= RF_Transient;
		Ghost = GetWorld()->SpawnActor<AStaticMeshActor>(Preview.GetLocation(), Preview.Rotator(), Spawn);
		if (!Ghost)
		{
			return;
		}
		Ghost->SetMobility(EComponentMobility::Movable);
		Ghost->SetActorEnableCollision(false);
		UStaticMeshComponent* Mesh = Ghost->GetStaticMeshComponent();
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		if (UMaterialInterface* Material = Settings->GhostMaterial.LoadSynchronous())
		{
			GhostMaterial = UMaterialInstanceDynamic::Create(Material, Ghost);
		}
	}
	UStaticMeshComponent* Mesh = Ghost->GetStaticMeshComponent();
	if (Mesh->GetStaticMesh() != Piece->Mesh)
	{
		Mesh->SetStaticMesh(Piece->Mesh);
		for (int32 Index = 0; GhostMaterial && Index < Mesh->GetNumMaterials(); ++Index)
		{
			Mesh->SetMaterial(Index, GhostMaterial);
		}
	}
	if (GhostMaterial)
	{
		GhostMaterial->SetVectorParameterValue(TEXT("Color"),
			PreviewCheck == EAshfallBuildCheck::Ok ? Settings->GhostAllowedColor : Settings->GhostRefusedColor);
	}
	Ghost->SetActorTransform(Preview);
}

int32 UAshfallBuildingComponent::CountCarried(const UAshfallItemDefinition* Item) const
{
	const UAshfallInventoryComponent* Bag = GetOwner() ? GetOwner()->FindComponentByClass<UAshfallInventoryComponent>() : nullptr;
	int32 Count = 0;
	for (int32 Index = 0; Bag && Index < Bag->GetItems().Num(); ++Index)
	{
		const FAshfallItemStack& Stack = Bag->GetItems()[Index];
		Count += Stack.Item == Item ? Stack.Count : 0;
	}
	return Count;
}

bool UAshfallBuildingComponent::CarriesTool(const UAshfallBuildPieceDefinition& Piece) const
{
	if (!Piece.ToolTag.IsValid())
	{
		return true;
	}
	const UAshfallInventoryComponent* Bag = GetOwner() ? GetOwner()->FindComponentByClass<UAshfallInventoryComponent>() : nullptr;
	return Bag && (Bag->HasEquippedTag(Piece.ToolTag) || Bag->GetItems().ContainsByPredicate([&Piece](const FAshfallItemStack& Stack)
	{
		return Stack.IsValid() && Stack.Item->ItemTags.HasTag(Piece.ToolTag);
	}));
}

EAshfallBuildCheck UAshfallBuildingComponent::Check(const UAshfallBuildPieceDefinition* Piece, const FTransform& Where, float LagCm) const
{
	const UAshfallBuildSettings* Settings = UAshfallBuildSettings::Get();
	const APawn* Body = Cast<APawn>(GetOwner());
	const bool bListed = Piece && Settings->Pieces.ContainsByPredicate([Piece](const TSoftObjectPtr<UAshfallBuildPieceDefinition>& Entry)
	{
		return Entry.Get() == Piece || Entry.ToSoftObjectPath() == FSoftObjectPath(Piece);
	});
	if (!bListed || !Piece->Mesh || !Body || !CanOwnerAct())
	{
		return EAshfallBuildCheck::NotAllowed;
	}
	if (!CarriesTool(*Piece))
	{
		return EAshfallBuildCheck::NoTool;
	}
	for (const FAshfallBuildCost& Cost : Piece->Cost)
	{
		if (Cost.Item && CountCarried(Cost.Item) < Cost.Count)
		{
			return EAshfallBuildCheck::NoMaterial;
		}
	}

	const FVector At = Where.GetLocation();
	const float FeetZ = Body->GetActorLocation().Z - Body->GetSimpleCollisionHalfHeight();
	// snapping may move the piece a little past where the player aimed
	if (FVector::Dist2D(At, Body->GetActorLocation()) > Settings->MaxDistanceCm + Settings->SnapDistanceCm + LagCm
		|| FMath::Abs(At.Z - FeetZ) > MaxHeightDifferenceCm)
	{
		return EAshfallBuildCheck::TooFar;
	}

	const FBoxSphereBounds Bounds = Piece->Mesh->GetBounds();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallBuildCheck), false);

	// floor under the middle and under both ends
	TArray<FVector> Feet = { FVector::ZeroVector };
	Feet.Append(Piece->SnapPointsCm);
	for (const FVector& Point : Feet)
	{
		const FVector Under = Where.TransformPosition(FVector(Point.X * 0.9f, Point.Y * 0.9f, 0.f));
		FHitResult Floor;
		if (!GetWorld()->LineTraceSingleByChannel(Floor, Under + FVector(0.f, 0.f, FloorToleranceCm + FloorGapCm),
				Under - FVector(0.f, 0.f, FloorToleranceCm), ECC_Visibility, Params)
			|| Floor.ImpactNormal.Z < MinFloorNormalZ)
		{
			return EAshfallBuildCheck::NoFloor;
		}
	}

	// room for it: nothing a body would bump into (walls, crates, other pieces, people)
	FVector Extent = Bounds.BoxExtent;
	Extent.X = FMath::Max(Extent.X - Settings->OverlapToleranceCm, 1.f);
	Extent.Y = FMath::Max(Extent.Y - Settings->OverlapToleranceCm, 1.f);
	Extent.Z = FMath::Max(Extent.Z - FloorGapCm * 0.5f, 1.f);
	const FVector Middle = Where.TransformPosition(Bounds.Origin + FVector(0.f, 0.f, FloorGapCm * 0.5f));
	TArray<FOverlapResult> InTheWay;
	if (GetWorld()->OverlapMultiByChannel(InTheWay, Middle, Where.GetRotation(), ECC_Pawn, FCollisionShape::MakeBox(Extent), Params)
		&& InTheWay.ContainsByPredicate([](const FOverlapResult& Result) { return Result.bBlockingHit; }))
	{
		UE_LOG(LogAshfall, Verbose, TEXT("Build spot %s is taken by %s."), *Middle.ToCompactString(),
			*GetNameSafe(InTheWay.FindByPredicate([](const FOverlapResult& Result) { return Result.bBlockingHit; })->GetActor()));
		return EAshfallBuildCheck::Blocked;
	}

	// not through walls: the builder sees the upper edge of where it goes
	Params.AddIgnoredActor(Body);
	const FVector Top = Where.TransformPosition(FVector(0.f, 0.f, Bounds.Origin.Z + Bounds.BoxExtent.Z + FloorGapCm));
	if (GetWorld()->LineTraceTestByChannel(Body->GetPawnViewLocation(), Top, ECC_Visibility, Params))
	{
		return EAshfallBuildCheck::NoSight;
	}
	return EAshfallBuildCheck::Ok;
}

FText UAshfallBuildingComponent::Describe(EAshfallBuildCheck Check)
{
	switch (Check)
	{
	case EAshfallBuildCheck::NotAllowed: return LOCTEXT("NotAllowed", "You cannot build that now");
	case EAshfallBuildCheck::NoTool: return LOCTEXT("NoTool", "You need a hammer");
	case EAshfallBuildCheck::NoMaterial: return LOCTEXT("NoMaterial", "Not enough material");
	case EAshfallBuildCheck::TooFar: return LOCTEXT("TooFar", "Too far away");
	case EAshfallBuildCheck::NoFloor: return LOCTEXT("NoFloor", "No solid floor");
	case EAshfallBuildCheck::Blocked: return LOCTEXT("Blocked", "Something is in the way");
	case EAshfallBuildCheck::NoSight: return LOCTEXT("NoSight", "You cannot see that spot");
	default: return FText::GetEmpty();
	}
}

FString UAshfallBuildingComponent::DescribePreview() const
{
	return FString::Printf(TEXT("at %s yaw %.0f: %s"), *Preview.GetLocation().ToCompactString(), Preview.Rotator().Yaw,
		PreviewCheck == EAshfallBuildCheck::Ok ? TEXT("ok") : *Describe(PreviewCheck).ToString());
}

void UAshfallBuildingComponent::RequestPlace()
{
	if (!bBuilding)
	{
		return;
	}
	if (PreviewCheck != EAshfallBuildCheck::Ok)
	{
		AAshfallPlayerController::SendNotice(GetOwner(), Describe(PreviewCheck));
		return;
	}
	Server_Place(const_cast<UAshfallBuildPieceDefinition*>(GetSelected()), Preview.GetLocation(), static_cast<float>(Preview.Rotator().Yaw));
}

void UAshfallBuildingComponent::Server_Place_Implementation(UAshfallBuildPieceDefinition* Piece, FVector_NetQuantize10 Location, float Yaw)
{
	const UAshfallBuildSettings* Settings = UAshfallBuildSettings::Get();
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastBuildTime < Settings->SecondsBetweenBuilds || Location.ContainsNaN() || !FMath::IsFinite(Yaw))
	{
		return;
	}
	const FTransform Where(FRotator(0.f, FRotator::NormalizeAxis(Yaw), 0.f), Location);
	if (const EAshfallBuildCheck Result = Check(Piece, Where, Settings->LagToleranceCm); Result != EAshfallBuildCheck::Ok)
	{
		UE_LOG(LogAshfall, Log, TEXT("%s: build refused (%s)."), *GetNameSafe(GetOwner()), *Describe(Result).ToString());
		AAshfallPlayerController::SendNotice(GetOwner(), Describe(Result));
		return;
	}
	if (AAshfallBuildPiece::Spawn(GetWorld(), Piece, Where))
	{
		LastBuildTime = Now;
		TakeCost(*Piece);
		UE_LOG(LogAshfall, Log, TEXT("%s: built %s at %s, yaw %.0f."), *GetNameSafe(GetOwner()), *Piece->GetName(),
			*Where.GetLocation().ToCompactString(), Where.Rotator().Yaw);
	}
}

void UAshfallBuildingComponent::TakeCost(const UAshfallBuildPieceDefinition& Piece)
{
	UAshfallInventoryComponent* Bag = GetOwner()->FindComponentByClass<UAshfallInventoryComponent>();
	if (!Bag)
	{
		return;
	}
	for (const FAshfallBuildCost& Cost : Piece.Cost)
	{
		int32 Owed = Cost.Count;
		// Consume removes empty stacks, so walk backwards
		for (int32 Index = Bag->GetItems().Num() - 1; Index >= 0 && Owed > 0; --Index)
		{
			const FAshfallItemStack& Stack = Bag->GetItems()[Index];
			if (Stack.Item == Cost.Item)
			{
				const int32 Take = FMath::Min(Owed, Stack.Count);
				if (Bag->Consume(Stack.Id, Take))
				{
					Owed -= Take;
				}
			}
		}
	}
}

// ---------------------------------------------------------------- debug (console)

#if !UE_BUILD_SHIPPING
namespace
{
	UAshfallBuildingComponent* BuildingOfPlayer(UWorld* World, int32 Index)
	{
		int32 Seen = 0;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Player = It->Get();
			const APawn* Body = Player ? Player->GetPawn() : nullptr;
			if (Body && Seen++ == Index)
			{
				return Body->FindComponentByClass<UAshfallBuildingComponent>();
			}
		}
		return nullptr;
	}
}

static FAutoConsoleCommandWithWorldAndArgs CmdDebugBuild(
	TEXT("Ashfall.DebugBuild"), TEXT("Ashfall.DebugBuild <PlayerIndex> <X> <Y> <Yaw>: the player builds the first piece there (server only, all rules apply)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 4)
		{
			return;
		}
		UAshfallBuildingComponent* Building = BuildingOfPlayer(World, FCString::Atoi(*Args[0]));
		const APawn* Body = Building ? Cast<APawn>(Building->GetOwner()) : nullptr;
		const UAshfallBuildPieceDefinition* Piece = Building ? Building->GetSelected() : nullptr;
		if (!Body || !Piece)
		{
			UE_LOG(LogAshfall, Warning, TEXT("DebugBuild: no player or no piece."));
			return;
		}
		const FVector At(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), Body->GetActorLocation().Z - Body->GetSimpleCollisionHalfHeight());
		const float Yaw = FCString::Atof(*Args[3]);
		const EAshfallBuildCheck Result = Building->Check(Piece, FTransform(FRotator(0.f, Yaw, 0.f), At));
		UE_LOG(LogAshfall, Display, TEXT("DebugBuild: check %s"), Result == EAshfallBuildCheck::Ok ? TEXT("ok") : *UAshfallBuildingComponent::Describe(Result).ToString());
		Building->Server_Place(const_cast<UAshfallBuildPieceDefinition*>(Piece), At, Yaw);
	}));

static FAutoConsoleCommandWithWorld CmdDebugBuildMode(
	TEXT("Ashfall.DebugBuildMode"), TEXT("Switches build mode of the local player on or off."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (UAshfallBuildingComponent* Building = World ? BuildingOfPlayer(World, 0) : nullptr)
		{
			Building->ToggleBuildMode();
		}
	}));

static FAutoConsoleCommandWithWorld CmdDebugBuildPlace(
	TEXT("Ashfall.DebugBuildPlace"), TEXT("The local player builds what the preview shows (the same path as the mouse button)."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (UAshfallBuildingComponent* Building = World ? BuildingOfPlayer(World, 0) : nullptr)
		{
			Building->RequestPlace();
		}
	}));

static FAutoConsoleCommandWithWorld CmdDebugBuildCount(
	TEXT("Ashfall.DebugBuildCount"), TEXT("Logs the built pieces this machine knows, and what the local player carries for the first piece."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (!World)
		{
			return;
		}
		int32 Count = 0;
		for (TActorIterator<AAshfallBuildPiece> It(World); It; ++It)
		{
			++Count;
			UE_LOG(LogAshfall, Display, TEXT("BuildCount: %s at %s yaw %.0f"), *GetNameSafe(It->GetDefinition()),
				*It->GetActorLocation().ToCompactString(), It->GetActorRotation().Yaw);
			if (const UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(It->GetRootComponent()))
			{
				UE_LOG(LogAshfall, Verbose, TEXT("BuildCount:   collision %d, object %d, pawn %d, visibility %d, bounds %s"),
					static_cast<int32>(Body->GetCollisionEnabled()), static_cast<int32>(Body->GetCollisionObjectType()),
					static_cast<int32>(Body->GetCollisionResponseToChannel(ECC_Pawn)),
					static_cast<int32>(Body->GetCollisionResponseToChannel(ECC_Visibility)), *Body->Bounds.BoxExtent.ToCompactString());
			}
			if (const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
			{
				FNavLocation Spot;
				UE_LOG(LogAshfall, Verbose, TEXT("BuildCount:   walkable where it stands: %s"),
					Navigation->ProjectPointToNavigation(It->GetActorLocation(), Spot, FVector(5.f, 5.f, 60.f)) ? TEXT("yes") : TEXT("no"));
			}
		}
		UE_LOG(LogAshfall, Display, TEXT("BuildCount: %d pieces"), Count);
		const UAshfallBuildingComponent* Building = BuildingOfPlayer(World, 0);
		if (Building && Building->IsBuilding())
		{
			UE_LOG(LogAshfall, Display, TEXT("BuildCount: preview %s"), *Building->DescribePreview());
		}
		if (const UAshfallBuildPieceDefinition* Piece = Building ? Building->GetSelected() : nullptr)
		{
			for (const FAshfallBuildCost& Cost : Piece->Cost)
			{
				UE_LOG(LogAshfall, Display, TEXT("BuildCount: carries %d of %s (needs %d)"), Building->CountCarried(Cost.Item),
					*GetNameSafe(Cost.Item), Cost.Count);
			}
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
