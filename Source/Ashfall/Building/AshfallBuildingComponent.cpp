#include "Building/AshfallBuildingComponent.h"
#include "Inventory/AshfallItemPickup.h"
#include "Inventory/AshfallContainerComponent.h"
#include "Inventory/AshfallLootContainer.h"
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

void UAshfallBuildingComponent::ListPieces(TArray<const UAshfallBuildPieceDefinition*>& Out)
{
	for (const TSoftObjectPtr<UAshfallBuildPieceDefinition>& Entry : UAshfallBuildSettings::Get()->Pieces)
	{
		Out.Add(Entry.LoadSynchronous());   // keeps the index of the settings list, also for a broken entry (null)
	}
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

bool UAshfallBuildingComponent::FindSocketSnap(const UAshfallBuildPieceDefinition& Piece, const FTransform& Wanted, float MaxCm, FTransform& OutSnapped, float* OutAttachAngle,
	FVector* OutSocketAt) const
{
	if (Piece.Attaches.IsEmpty() || !Piece.Mesh)
	{
		return false;
	}
	TArray<FOverlapResult> Near;
	GetWorld()->OverlapMultiByObjectType(Near, Wanted.GetLocation(), FQuat::Identity, FCollisionObjectQueryParams(ASHFALL_OBJECT_BUILDPIECE),
		FCollisionShape::MakeSphere(MaxCm + Piece.Mesh->GetBounds().SphereRadius * 2.f));

	bool bFound = false;
	float BestCost = MAX_flt;
	for (const FOverlapResult& Result : Near)
	{
		const AAshfallBuildPiece* Other = Cast<AAshfallBuildPiece>(Result.GetActor());
		if (!Other || !Other->GetDefinition())
		{
			continue;
		}
		const FTransform OtherAt = Other->GetActorTransform();
		for (const FAshfallBuildSocket& Offer : Other->GetDefinition()->Offers)
		{
			const FVector OfferAt = OtherAt.TransformPosition(Offer.LocationCm);
			const float OfferAngle = OtherAt.Rotator().Yaw + Offer.AngleDegrees;
			for (const FAshfallBuildSocket& Mine : Piece.Attaches)
			{
				if (Mine.Kind != Offer.Kind)
				{
					continue;
				}
				// the two sockets face each other
				const float Yaw = FRotator::NormalizeAxis(OfferAngle + 180.f - Mine.AngleDegrees);
				const FTransform Turned(FRotator(0.f, Yaw, 0.f));
				const FVector Spot = OfferAt - Turned.TransformVector(Mine.LocationCm);
				const float Away = FVector::Dist2D(Spot, Wanted.GetLocation());
				// of two ways to join at the same spot (a wall has two sides) the one closer to the wanted turn wins
				const float Cost = Away + 0.01f * FMath::Abs(FRotator::NormalizeAxis(Yaw - Wanted.Rotator().Yaw));
				if (Away <= MaxCm && Cost < BestCost)
				{
					BestCost = Cost;
					OutSnapped = FTransform(FRotator(0.f, Yaw, 0.f), Spot);
					if (OutAttachAngle)
					{
						*OutAttachAngle = Mine.AngleDegrees;   // this side of the piece faces the floor it stands on, the inside
					}
					if (OutSocketAt)
					{
						*OutSocketAt = OfferAt;
					}
					bFound = true;
				}
			}
		}
	}
	return bFound;
}

FTransform UAshfallBuildingComponent::SnapToNeighbours(const UAshfallBuildPieceDefinition& Piece, const FTransform& Wanted) const
{
	if (!Piece.Attaches.IsEmpty())
	{
		FTransform Joined;
		if (FindSocketSnap(Piece, Wanted, UAshfallBuildSettings::Get()->SocketSnapDistanceCm, Joined))
		{
			return Joined;
		}
		if (Piece.bMustAttach)
		{
			return Wanted;
		}
	}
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
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallBuildCheck), false);
	// joined to a standing piece: one of its sockets sits on an offered socket of the same kind, facing it
	bool bAttached = false;
	FTransform Joined;
	FVector SocketAt = FVector::ZeroVector;
	if (FindSocketSnap(*Piece, Where, Settings->AttachToleranceCm, Joined, nullptr, &SocketAt))
	{
		bAttached = FVector::Dist(Joined.GetLocation(), At) <= Settings->AttachToleranceCm
			&& FMath::Abs(FRotator::NormalizeAxis(Joined.Rotator().Yaw - Where.Rotator().Yaw)) <= Settings->AttachYawToleranceDegrees;
	}
	if (Piece->bMustAttach && !bAttached)
	{
		return EAshfallBuildCheck::NoSupport;
	}

	const float FeetZ = Body->GetActorLocation().Z - Body->GetSimpleCollisionHalfHeight();
	// snapping may move the piece a little past where the player aimed
	if (FVector::Dist2D(At, Body->GetActorLocation()) > Settings->MaxDistanceCm + Settings->SnapDistanceCm + LagCm
		|| FMath::Abs(At.Z - FeetZ) > (bAttached ? Settings->MaxAttachHeightCm : MaxHeightDifferenceCm))
	{
		return EAshfallBuildCheck::TooFar;
	}

	// a piece that only hangs off other pieces must not reach too far past the last one that rests on something
	if (bAttached && Piece->bMustAttach)
	{
		TArray<AAshfallBuildPiece*> Partners;
		TArray<int32> Steps;
		GatherSupports(*Piece, Where, Partners, nullptr, &Steps);
		int32 Best = MAX_int32;
		for (int32 Index = 0; Index < Partners.Num(); ++Index)
		{
			Best = FMath::Min(Best, Partners[Index]->GetOverhangReach() + (Steps.IsValidIndex(Index) ? Steps[Index] : 0));
		}
		if (Best != MAX_int32 && Best > Settings->MaxOverhangSteps)
		{
			return EAshfallBuildCheck::Overhang;
		}
	}

	const FBoxSphereBounds Bounds = Piece->Mesh->GetBounds();

	// otherwise it stands on the ground: solid floor under the middle and under the ends
	if (!bAttached && !GroundUnder(*Piece, Where))
	{
		return EAshfallBuildCheck::NoFloor;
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

	// nothing is built over loose items (they would be buried and cannot be aimed at any more): pick them up first
	TArray<FOverlapResult> Loose;
	if (GetWorld()->OverlapMultiByChannel(Loose, Middle, Where.GetRotation(), ASHFALL_TRACE_INTERACT, FCollisionShape::MakeBox(Extent), Params)
		&& Loose.ContainsByPredicate([](const FOverlapResult& Result) { return Cast<AAshfallItemPickup>(Result.GetActor()) != nullptr; }))
	{
		return EAshfallBuildCheck::Blocked;
	}

	// not through walls: the builder sees the upper edge of where it goes
	Params.AddIgnoredActor(Body);
	// a joined piece is judged by the spots it joins (the top of a wall, not the far side of a roof): one in sight is enough
	TArray<FVector> Joints;
	if (bAttached)
	{
		TArray<AAshfallBuildPiece*> Partners;
		GatherSupports(*Piece, Where, Partners, &Joints);
		if (Joints.IsEmpty())
		{
			Joints.Add(SocketAt);
		}
	}
	else
	{
		Joints.Add(Where.TransformPosition(FVector(0.f, 0.f, Bounds.Origin.Z + Bounds.BoxExtent.Z + FloorGapCm)) - FVector(0.f, 0.f, 8.f));
	}
	for (const FVector& Joint : Joints)
	{
		if (!GetWorld()->LineTraceTestByChannel(Body->GetPawnViewLocation(), Joint + FVector(0.f, 0.f, 8.f), ECC_Visibility, Params))
		{
			return EAshfallBuildCheck::Ok;
		}
	}
	return EAshfallBuildCheck::NoSight;
}

bool UAshfallBuildingComponent::GroundUnder(const UAshfallBuildPieceDefinition& Piece, const FTransform& Where, TArray<AAshfallBuildPiece*>* OutPieces, bool* OutTerrain) const
{
	if (OutTerrain)
	{
		*OutTerrain = false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallBuildGround), false);
	TArray<FVector> Feet = { FVector::ZeroVector };
	Feet.Append(Piece.GroundPointsCm.IsEmpty() ? Piece.SnapPointsCm : Piece.GroundPointsCm);
	for (const FVector& Point : Feet)
	{
		const FVector Under = Where.TransformPosition(FVector(Point.X * 0.9f, Point.Y * 0.9f, 0.f));
		FHitResult Floor;
		if (!GetWorld()->LineTraceSingleByChannel(Floor, Under + FVector(0.f, 0.f, Piece.GroundToleranceCm + FloorGapCm),
				Under - FVector(0.f, 0.f, Piece.GroundToleranceCm), ECC_Visibility, Params)
			|| Floor.ImpactNormal.Z < MinFloorNormalZ)
		{
			return false;
		}
		if (AAshfallBuildPiece* Below = Cast<AAshfallBuildPiece>(Floor.GetActor()))
		{
			if (OutPieces)
			{
				OutPieces->AddUnique(Below);   // it stands on another piece: that one holds it up
			}
		}
		else if (OutTerrain)
		{
			*OutTerrain = true;
		}
	}
	return true;
}

void UAshfallBuildingComponent::GatherSupports(const UAshfallBuildPieceDefinition& Piece, const FTransform& Where, TArray<AAshfallBuildPiece*>& Out, TArray<FVector>* OutJoints, TArray<int32>* OutSteps) const
{
	const UAshfallBuildSettings* Settings = UAshfallBuildSettings::Get();
	if (Piece.Attaches.IsEmpty() || !Piece.Mesh)
	{
		return;
	}
	TArray<FOverlapResult> Near;
	GetWorld()->OverlapMultiByObjectType(Near, Where.GetLocation(), FQuat::Identity, FCollisionObjectQueryParams(ASHFALL_OBJECT_BUILDPIECE),
		FCollisionShape::MakeSphere(Piece.Mesh->GetBounds().SphereRadius * 2.f + Settings->AttachToleranceCm));
	for (const FOverlapResult& Result : Near)
	{
		AAshfallBuildPiece* Other = Cast<AAshfallBuildPiece>(Result.GetActor());
		if (!Other || !Other->GetDefinition() || !Other->IsStanding())
		{
			continue;
		}
		const FTransform OtherAt = Other->GetActorTransform();
		for (const FAshfallBuildSocket& Offer : Other->GetDefinition()->Offers)
		{
			const FVector OfferAt = OtherAt.TransformPosition(Offer.LocationCm);
			const float OfferAngle = OtherAt.Rotator().Yaw + Offer.AngleDegrees;
			for (const FAshfallBuildSocket& Mine : Piece.Attaches)
			{
				if (Mine.Kind == Offer.Kind
					&& FVector::Dist(Where.TransformPosition(Mine.LocationCm), OfferAt) <= Settings->AttachToleranceCm
					&& FMath::Abs(FRotator::NormalizeAxis(Where.Rotator().Yaw + Mine.AngleDegrees - (OfferAngle + 180.f))) <= Settings->AttachYawToleranceDegrees)
				{
					const int32 Index = Out.AddUnique(Other);
					if (OutSteps)
					{
						const bool bNewPartner = OutSteps->Num() <= Index;
						const int32 Step = Offer.Kind == EAshfallSocketKind::RoofEdge ? 1 : 0;
						OutSteps->SetNumZeroed(Out.Num());
						(*OutSteps)[Index] = bNewPartner ? Step : FMath::Min((*OutSteps)[Index], Step);
					}
					if (OutJoints)
					{
						OutJoints->Add(OfferAt);
					}
				}
			}
		}
	}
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
	case EAshfallBuildCheck::NoSupport: return LOCTEXT("NoSupport", "It has to join a floor or a wall");
	case EAshfallBuildCheck::NoSight: return LOCTEXT("NoSight", "You cannot see that spot");
	case EAshfallBuildCheck::Overhang: return LOCTEXT("Overhang", "It would not hold: too far from a wall");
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
	float InwardAngle = 0.f;
	FTransform Joined;
	FindSocketSnap(*Piece, Where, Settings->AttachToleranceCm, Joined, &InwardAngle);
	TArray<AAshfallBuildPiece*> Supports;
	TArray<int32> Steps;
	GatherSupports(*Piece, Where, Supports, nullptr, &Steps);
	// on the ground itself: pieces with ground points (floor) or snap points (fence) that touch it; walls and roofs never
	bool bOnTerrain = false;
	const bool bOnGround = (!Piece->GroundPointsCm.IsEmpty() || !Piece->SnapPointsCm.IsEmpty()) && GroundUnder(*Piece, Where, &Supports, &bOnTerrain) && bOnTerrain;
	if (AAshfallBuildPiece::Spawn(GetWorld(), Piece, Where, InwardAngle, Supports, bOnGround, Steps))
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
	TEXT("Ashfall.DebugBuild"), TEXT("Ashfall.DebugBuild <PlayerIndex> <X> <Y> <Yaw> [PieceIndex] [ZOffsetCm] [snap]: the player builds a piece there (server only, all rules apply). With snap the spot is pulled onto a socket first, like the preview does."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 4)
		{
			return;
		}
		UAshfallBuildingComponent* Building = BuildingOfPlayer(World, FCString::Atoi(*Args[0]));
		const APawn* Body = Building ? Cast<APawn>(Building->GetOwner()) : nullptr;
		if (Building && Args.Num() > 4)
		{
			Building->SelectPiece(FCString::Atoi(*Args[4]));
		}
		const UAshfallBuildPieceDefinition* Piece = Building ? Building->GetSelected() : nullptr;
		if (!Body || !Piece)
		{
			UE_LOG(LogAshfall, Warning, TEXT("DebugBuild: no player or no piece."));
			return;
		}
		const float ZOffset = Args.Num() > 5 ? FCString::Atof(*Args[5]) : 0.f;
		const FVector At(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), Body->GetActorLocation().Z - Body->GetSimpleCollisionHalfHeight() + ZOffset);
		FTransform Where(FRotator(0.f, FCString::Atof(*Args[3]), 0.f), At);
		if (Args.Num() > 6 && Args[6].Equals(TEXT("snap"), ESearchCase::IgnoreCase))
		{
			Where = Building->SnapToNeighbours(*Piece, Where);
			UE_LOG(LogAshfall, Display, TEXT("DebugBuild: snapped to %s yaw %.1f"), *Where.GetLocation().ToCompactString(), Where.Rotator().Yaw);
		}
		const EAshfallBuildCheck Result = Building->Check(Piece, Where);
		UE_LOG(LogAshfall, Display, TEXT("DebugBuild: %s check %s"), *GetNameSafe(Piece),
			Result == EAshfallBuildCheck::Ok ? TEXT("ok") : *UAshfallBuildingComponent::Describe(Result).ToString());
		Building->Server_Place(const_cast<UAshfallBuildPieceDefinition*>(Piece), Where.GetLocation(), static_cast<float>(Where.Rotator().Yaw));
	}));

static FAutoConsoleCommandWithWorldAndArgs CmdDebugBuildCollapse(
	TEXT("Ashfall.DebugBuildCollapse"), TEXT("Ashfall.DebugBuildCollapse <X> <Y> [Z]: the built piece nearest to that spot (within 150 cm; without Z only X/Y count) falls now; whatever rested on it falls after it (server only)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 2)
		{
			return;
		}
		const FVector2D At(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]));
		const bool bHeight = Args.Num() > 2;
		const float Height = bHeight ? FCString::Atof(*Args[2]) : 0.f;
		AAshfallBuildPiece* Nearest = nullptr;
		float Best = 150.f;
		for (TActorIterator<AAshfallBuildPiece> It(World); It; ++It)
		{
			const float Away = FMath::Sqrt(FVector2D::DistSquared(FVector2D(It->GetActorLocation()), At)
				+ (bHeight ? FMath::Square(It->GetActorLocation().Z - Height) : 0.f));
			if (It->IsStanding() && Away < Best)
			{
				Best = Away;
				Nearest = *It;
			}
		}
		UE_LOG(LogAshfall, Display, TEXT("DebugBuildCollapse: %s"), Nearest ? *Nearest->GetName() : TEXT("no piece there"));
		if (Nearest)
		{
			Nearest->Collapse();
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs CmdDebugDismantle(
	TEXT("Ashfall.DebugDismantle"), TEXT("Ashfall.DebugDismantle <PlayerIndex> [X Y Z]: the player starts (or stops) taking down the built piece nearest to them, or to X/Y/Z, like the G key (server only, all rules apply: hammer, reach, life)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 1)
		{
			return;
		}
		const UAshfallBuildingComponent* Building = BuildingOfPlayer(World, FCString::Atoi(*Args[0]));
		APawn* Body = Building ? Cast<APawn>(Building->GetOwner()) : nullptr;
		if (!Body)
		{
			UE_LOG(LogAshfall, Warning, TEXT("DebugDismantle: no such player."));
			return;
		}
		const FVector From = Args.Num() >= 4 ? FVector(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), FCString::Atof(*Args[3])) : Body->GetActorLocation();
		AAshfallBuildPiece* Nearest = nullptr;
		float Best = MAX_flt;
		for (TActorIterator<AAshfallBuildPiece> It(World); It; ++It)
		{
			const float Away = FVector::Dist(It->GetNearestPoint(From), From);
			if (It->IsStanding() && Away < Best)
			{
				Best = Away;
				Nearest = *It;
			}
		}
		UE_LOG(LogAshfall, Display, TEXT("DebugDismantle: %s works on %s (%.0f cm away)"), *Body->GetName(), Nearest ? *Nearest->GetName() : TEXT("nothing"), Best);
		if (Nearest)
		{
			Nearest->ToggleDismantle(Body);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs CmdDebugDismantleRpc(
	TEXT("Ashfall.DebugDismantleRpc"), TEXT("Ashfall.DebugDismantleRpc <X> <Y> <Z>: the LOCAL player sends the dismantle request (the G key's RPC) for the built piece nearest to that spot, also from a client."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		AAshfallPlayerController* Player = World ? Cast<AAshfallPlayerController>(World->GetFirstPlayerController()) : nullptr;
		if (!Player || Args.Num() < 3)
		{
			return;
		}
		const FVector From(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), FCString::Atof(*Args[2]));
		AAshfallBuildPiece* Nearest = nullptr;
		float Best = MAX_flt;
		for (TActorIterator<AAshfallBuildPiece> It(World); It; ++It)
		{
			const float Away = FVector::Dist(It->GetNearestPoint(From), From);
			if (It->IsStanding() && Away < Best)
			{
				Best = Away;
				Nearest = *It;
			}
		}
		UE_LOG(LogAshfall, Display, TEXT("DebugDismantleRpc: %s sends %s (%.0f cm from the spot)"), *GetNameSafe(Player), Nearest ? *Nearest->GetName() : TEXT("nothing"), Best);
		if (Nearest)
		{
			Player->Server_DismantlePiece(Nearest);
		}
	}));

// Ashfall.DebugDoor [Toggle|Open|Shut]: lists the door leaves with their state and whether the navmesh is walkable at their middle;
// with an argument every door gets it (server only, no reach checks).
// Ashfall.DebugUsePiece <PlayerIndex> <X> <Y> <Z>: the player presses E on the built piece nearest to the spot. A client sends the real
// request (Server_Interact) as its local player and ignores the index; the server runs the same checks as for a key press.
static FAutoConsoleCommandWithWorldAndArgs CmdDebugUsePiece(
	TEXT("Ashfall.DebugUsePiece"), TEXT("Ashfall.DebugUsePiece <PlayerIndex> <X> <Y> <Z>: E on the nearest built piece (a client uses its own player)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() < 4)
		{
			return;
		}
		const bool bClient = World->GetNetMode() == NM_Client;
		const FVector From(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), FCString::Atof(*Args[3]));
		AAshfallBuildPiece* Nearest = nullptr;
		float Best = MAX_flt;
		for (TActorIterator<AAshfallBuildPiece> It(World); It; ++It)
		{
			const float Away = FVector::Dist(It->GetNearestPoint(From), From);
			if (It->IsStanding() && Away < Best)
			{
				Best = Away;
				Nearest = *It;
			}
		}
		if (!Nearest)
		{
			return;
		}
		if (bClient)
		{
			if (AAshfallPlayerController* Player = Cast<AAshfallPlayerController>(World->GetFirstPlayerController()))
			{
				UE_LOG(LogAshfall, Display, TEXT("DebugUsePiece: %s sends E for %s"), *GetNameSafe(Player), *Nearest->GetName());
				Player->Server_Interact(Nearest);
			}
			return;
		}
		const UAshfallBuildingComponent* Building = BuildingOfPlayer(World, FCString::Atoi(*Args[0]));
		APawn* Body = Building ? Cast<APawn>(Building->GetOwner()) : nullptr;
		if (Body && IAshfallInteractable::Execute_CanInteract(Nearest, Body))
		{
			UE_LOG(LogAshfall, Display, TEXT("DebugUsePiece: %s uses %s"), *Body->GetName(), *Nearest->GetName());
			IAshfallInteractable::Execute_Interact(Nearest, Body);
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs CmdDebugDoor(
	TEXT("Ashfall.DebugDoor"), TEXT("Ashfall.DebugDoor [Toggle|Open|Shut]: lists the door leaves; with an argument swings all of them (server only)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World)
		{
			return;
		}
		const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		int32 Count = 0;
		for (TActorIterator<AAshfallBuildPiece> It(World); It; ++It)
		{
			if (!It->IsDoor())
			{
				continue;
			}
			++Count;
			if (Args.Num() > 0 && World->GetNetMode() != NM_Client)
			{
				const bool bWantOpen = Args[0].Equals(TEXT("Open"), ESearchCase::IgnoreCase);
				const bool bWantShut = Args[0].Equals(TEXT("Shut"), ESearchCase::IgnoreCase);
				if ((!bWantOpen && !bWantShut) || bWantOpen != It->IsOpen())
				{
					It->ToggleDoor(nullptr);
				}
			}
			FNavLocation Spot;
			const bool bWalkable = Navigation && Navigation->ProjectPointToNavigation(It->GetActorLocation() + FVector(0.f, 0.f, 20.f), Spot, FVector(10.f, 10.f, 60.f));
			UE_LOG(LogAshfall, Display, TEXT("Door nav: %s"), *It->DescribeNav());
			UE_LOG(LogAshfall, Display, TEXT("Door %s at %s: %s, breakable %s, walkable in the doorway: %s, mesh at %s"), *It->GetName(), *It->GetActorLocation().ToCompactString(),
				It->IsOpen() ? TEXT("open") : TEXT("shut"), It->IsBreakable() ? TEXT("yes") : TEXT("no"), bWalkable ? TEXT("yes") : TEXT("no"),
				*It->GetNearestPoint(It->GetActorLocation() + FVector(0.f, 0.f, 100.f)).ToCompactString());
		}
		UE_LOG(LogAshfall, Display, TEXT("Door: %d doors"), Count);
	}));

static FAutoConsoleCommandWithWorldAndArgs CmdDebugStation(
	TEXT("Ashfall.DebugStation"), TEXT("Ashfall.DebugStation <Tag> <X> <Y> <Z> <RadiusCm>: is a built station of that kind near the spot? (e.g. Station.Workbench)"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() < 5)
		{
			return;
		}
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Args[0]), false);
		const FVector Where(FCString::Atof(*Args[1]), FCString::Atof(*Args[2]), FCString::Atof(*Args[3]));
		UE_LOG(LogAshfall, Display, TEXT("DebugStation: %s within %s cm of %s: %s"), *Args[0], *Args[4], *Where.ToCompactString(),
			AAshfallBuildPiece::IsStationNear(World, Tag, Where, FCString::Atof(*Args[4])) ? TEXT("yes") : TEXT("no"));
	}));

// Ashfall.DebugChestUse <PlayerIndex> <Open|Put|Take|Close> [ItemNamePart]: the player works with the nearest chest through the same
// server functions as the loot panel. On a client it is the LOCAL player and the requests go out as real RPCs. Put moves the first matching stack of the bag, Take the first of the chest.
static FAutoConsoleCommandWithWorldAndArgs CmdDebugChestUse(
	TEXT("Ashfall.DebugChestUse"), TEXT("Ashfall.DebugChestUse <PlayerIndex> <Open|Put|Take|Close> [ItemNamePart]: use the nearest chest (a client uses its own player)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() < 2)
		{
			return;
		}
		const bool bClient = World->GetNetMode() == NM_Client;
		const UAshfallBuildingComponent* Building = bClient ? nullptr : BuildingOfPlayer(World, FCString::Atoi(*Args[0]));
		APawn* Body = nullptr;
		if (bClient)
		{
			const APlayerController* Local = World->GetFirstPlayerController();
			Body = Local ? Local->GetPawn() : nullptr;
		}
		else if (Building)
		{
			Body = Cast<APawn>(Building->GetOwner());
		}
		UAshfallInventoryComponent* Bag = Body ? Body->FindComponentByClass<UAshfallInventoryComponent>() : nullptr;
		AAshfallBuildPiece* Nearest = nullptr;
		for (TActorIterator<AAshfallBuildPiece> It(World); Body && It; ++It)
		{
			if (It->GetStorage() && (!Nearest || FVector::DistSquared(It->GetActorLocation(), Body->GetActorLocation()) < FVector::DistSquared(Nearest->GetActorLocation(), Body->GetActorLocation())))
			{
				Nearest = *It;
			}
		}
		if (!Bag || !Nearest)
		{
			UE_LOG(LogAshfall, Warning, TEXT("DebugChestUse: no player, bag or chest."));
			return;
		}
		AAshfallLootContainer* Chest = Nearest->GetStorage();
		const FString Part = Args.Num() > 2 ? Args[2] : FString();
		auto FindStack = [&Part](const UAshfallInventoryComponent* From) -> const FAshfallItemStack*
		{
			for (const FAshfallItemStack& Stack : From->GetItems())
			{
				if (Part.IsEmpty() || (Stack.Item && Stack.Item->GetName().Contains(Part)))
				{
					return &Stack;
				}
			}
			return nullptr;
		};
		if (Args[1].Equals(TEXT("Open"), ESearchCase::IgnoreCase))
		{
			const bool bCan = IAshfallInteractable::Execute_CanInteract(Nearest, Body);
			UE_LOG(LogAshfall, Display, TEXT("DebugChestUse: %s opens %s: can interact %s"), *Body->GetName(), *Chest->GetName(), bCan ? TEXT("yes") : TEXT("no"));
			if (bClient)
			{
				Cast<AAshfallPlayerController>(Body->GetController())->Server_Interact(Nearest);   // the E key's RPC
			}
			else if (bCan)
			{
				IAshfallInteractable::Execute_Interact(Nearest, Body);
			}
		}
		else if (Args[1].Equals(TEXT("Close"), ESearchCase::IgnoreCase))
		{
			if (bClient)
			{
				Cast<AAshfallPlayerController>(Body->GetController())->Server_ReleaseLoot(Chest);
			}
			else
			{
				Chest->Release();
			}
			UE_LOG(LogAshfall, Display, TEXT("DebugChestUse: %s released, locked %s"), *Chest->GetName(), Chest->IsLocked() ? TEXT("yes") : TEXT("no"));
		}
		else if (const FAshfallItemStack* Stack = FindStack(Args[1].Equals(TEXT("Put"), ESearchCase::IgnoreCase) ? static_cast<const UAshfallInventoryComponent*>(Bag) : Chest->GetContents()))
		{
			const bool bPut = Args[1].Equals(TEXT("Put"), ESearchCase::IgnoreCase);
			UE_LOG(LogAshfall, Display, TEXT("DebugChestUse: %s %s %d x %s"), *Body->GetName(), bPut ? TEXT("puts") : TEXT("takes"), Stack->Count, *GetNameSafe(Stack->Item));
			if (bPut)
			{
				Bag->Server_PutIntoContainer(Chest, Stack->Id, FIntPoint::ZeroValue, false, true);
			}
			else
			{
				Bag->Server_TakeFromContainer(Chest, Stack->Id, FIntPoint::ZeroValue, false, true);
			}
		}
		else
		{
			UE_LOG(LogAshfall, Display, TEXT("DebugChestUse: nothing to move"));
		}
	}));

// Ashfall.DebugChest: lists every built chest with its stacks, lock and grid.
static FAutoConsoleCommandWithWorldAndArgs CmdDebugChestList(
	TEXT("Ashfall.DebugChest"), TEXT("Ashfall.DebugChest: lists the chests with their content and lock (server only)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World)
		{
			return;
		}
		int32 Count = 0;
		for (TActorIterator<AAshfallBuildPiece> It(World); It; ++It)
		{
			if (const AAshfallLootContainer* Chest = It->GetStorage())
			{
				++Count;
				UE_LOG(LogAshfall, Display, TEXT("Chest %s of %s at %s: %d stacks, locked %s, grid %dx%d, title '%s'"), *Chest->GetName(), *It->GetName(),
					*It->GetActorLocation().ToCompactString(), Chest->GetContents()->GetItems().Num(), Chest->IsLocked() ? TEXT("yes") : TEXT("no"),
					Chest->GetContents()->GridSize.X, Chest->GetContents()->GridSize.Y, *Chest->GetTitle().ToString());
			}
		}
		UE_LOG(LogAshfall, Display, TEXT("Chest: %d chests"), Count);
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
