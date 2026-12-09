// Combat decisions of AAshfallEnemyController: cover, peeking, flanking, rushing, suppressing and searching.
#include "AI/AshfallEnemyController.h"
#include "AI/AshfallEnemyDefinition.h"
#include "AI/AshfallSquadSubsystem.h"

#include "Combat/AshfallWeaponComponent.h"
#include "Combat/AshfallWeaponDefinition.h"
#include "AI/AshfallThreatInfoInterface.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogFITactics, Log, All);

// ---------------------------------------------------------------------------------------------- reading the target
bool AAshfallEnemyController::TargetVulnerable() const
{
	UActorComponent* Info = Target ? Target->FindComponentByInterface(UAshfallThreatInfoInterface::StaticClass()) : nullptr;
	return Info && IAshfallThreatInfoInterface::Execute_IsVulnerable(Info);
}

bool AAshfallEnemyController::UnderAim(const FVector& Point) const
{
	UActorComponent* Info = Target ? Target->FindComponentByInterface(UAshfallThreatInfoInterface::StaticClass()) : nullptr;
	FVector Origin, Direction;
	if (!Info || !IAshfallThreatInfoInterface::Execute_GetAimRay(Info, Origin, Direction))
	{
		return false;
	}
	const float Along = FVector::DotProduct(Point - Origin, Direction);
	return Along > 0.f && FVector::Dist(Point, Origin + Direction * Along) < 70.f + Along * 0.03f;
}

// ---------------------------------------------------------------------------------------------- cover
bool AAshfallEnemyController::FindCover(float WantedDistance, bool bMustMove)
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Navigation || !Body)
	{
		return false;
	}
	const FVector Origin = Feet();
	const FVector Threat = LastKnown + FVector(0.f, 0.f, 62.f);   // eye height of the target

	TArray<FVector> Claimed;
	ForEachAlly(6000.f, [&Claimed](AController* Other, APawn*)
	{
		const FVector Spot = IAshfallAlertableInterface::Execute_GetClaimedCover(Other);
		if (!Spot.IsZero())
		{
			Claimed.Add(Spot);
		}
	});

	struct FCandidate
	{
		FVector Cover;
		TArray<FVector> Peeks;
		float Score;
	};
	TArray<FCandidate> Found;
	const float RangeWeight = FVector::Dist2D(Origin, Threat) > WantedDistance * 1.6f ? 1.5f : 0.35f;
	const float Turn = FMath::FRandRange(0.f, 22.f);
	for (const float Radius : { 0.f, 100.f, 200.f, 300.f, 450.f, 600.f, 800.f, 1050.f, 1350.f })
	{
		for (float Angle = Turn; Angle < 360.f; Angle += Radius > 0.f ? 18.f : 360.f)
		{
			const FVector Wish = Origin + FRotator(0.f, Angle, 0.f).Vector() * Radius;
			FNavLocation Point;
			if (!Navigation->ProjectPointToNavigation(Wish, Point, FVector(50.f, 50.f, 120.f)))
			{
				continue;
			}
			const FVector Spot = Point.Location;
			const float Distance = FVector::Dist2D(Spot, Threat);
			if (Distance < 350.f || (bMustMove && FVector::Dist2D(Spot, bHasCover ? Cover : Origin) < 250.f))
			{
				continue;
			}
			// crouched here the whole upper body must be hidden
			const FVector Side = FVector::CrossProduct(FVector::UpVector, (Threat - Spot).GetSafeNormal2D());
			const FVector Chest = Spot + FVector(0.f, 0.f, ChestCrouched);
			if (Clear(Chest, Threat) || Clear(Chest + Side * 25.f, Threat) || Clear(Chest - Side * 25.f, Threat))
			{
				continue;
			}
			// and there have to be ways to shoot from here: stand up, or a step to either side
			TArray<FVector> Ways;
			if (Clear(Spot + FVector(0.f, 0.f, EyeStanding), Threat))
			{
				Ways.Add(Spot);
			}
			for (const float Direction : { 1.f, -1.f })
			{
				for (const float Step : { 90.f, 160.f })
				{
					FNavLocation Out;
					if (Navigation->ProjectPointToNavigation(Spot + Side * Direction * Step, Out, FVector(30.f, 30.f, 120.f))
						&& Clear(Out.Location + FVector(0.f, 0.f, EyeStanding), Threat))
					{
						Ways.Add(Out.Location);
						break;
					}
				}
			}
			if (Ways.IsEmpty())
			{
				continue;
			}
			// best is a nearby obstacle right in front that can be shot over by just standing up
			float Score = -FVector::Dist2D(Origin, Spot) - FMath::Abs(Distance - WantedDistance) * RangeWeight
				+ FMath::FRandRange(0.f, 60.f) + (Ways.Num() - 1) * 120.f;
			const float Obstacle = BlockedAt(Chest, Threat);
			if (Obstacle >= 0.f && Obstacle < 170.f)
			{
				Score += 450.f;
			}
			if (Ways[0].Equals(Spot))
			{
				Score += 300.f;
			}
			if (!Clear(Spot + FVector(0.f, 0.f, 120.f), Threat))
			{
				Score += 100.f;   // the head is hidden as well
			}
			for (const FVector& Other : Claimed)
			{
				if (FVector::Dist2D(Other, Spot) < 260.f)
				{
					Score -= 900.f;
				}
			}
			Found.Add({ Spot, MoveTemp(Ways), Score });
		}
	}
	Found.Sort([](const FCandidate& A, const FCandidate& B) { return A.Score > B.Score; });
	for (int32 i = 0; i < FMath::Min(Found.Num(), 8); ++i)
	{
		const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), Origin, Found[i].Cover, Body);
		if (Path && Path->IsValid() && !Path->IsPartial() && Path->GetPathLength() < 2600.f)
		{
			Cover = Found[i].Cover;
			Peeks = Found[i].Peeks;
			PeekSpot = Peeks[0];
			LastPeek = INDEX_NONE;
			UE_LOG(LogFITactics, Display, TEXT("[FIAI] %s cover: walk=%.0f range=%.0f obstacle=%.0f standup=%d ways=%d"),
				*Body->GetName(), FVector::Dist2D(Origin, Cover), FVector::Dist2D(Threat, Cover),
				BlockedAt(Cover + FVector(0.f, 0.f, ChestCrouched), Threat), PeekSpot.Equals(Cover) ? 1 : 0, Peeks.Num());
			return true;
		}
	}
	return false;
}

bool AAshfallEnemyController::GoToCover(float WantedDistance, bool bMustMove)
{
	if (!Body || State == EAshfallEnemyState::Dead)
	{
		return false;
	}
	PeekDelays = 0;
	if (FindCover(WantedDistance, bMustMove))
	{
		bHasCover = true;
		CoverAge = ExposedTime = 0.f;
		Body->UnCrouch();
		SetState(EAshfallEnemyState::TakeCover);
		StateTime = 0.f;
		Run(Cover, Definition->CombatSpeed);
		return true;
	}
	if (bMustMove && bHasCover && IsFighting())
	{
		return false;   // running around without a goal is worse than the spot we have
	}
	bHasCover = false;
	CoverAge = 0.f;
	Body->UnCrouch();
	if (State != EAshfallEnemyState::Fight)
	{
		StopMovement();
		SetState(EAshfallEnemyState::Fight);
		StrafeTimer = FMath::FRandRange(1.f, 2.f);
	}
	return false;
}

void AAshfallEnemyController::Duck()
{
	BurstLeft = 0;
	if (!bHasCover)
	{
		GoToCover(Definition->PreferredDistance, false);
		return;
	}
	if (HasArrived(Cover, 40.f))
	{
		SetState(EAshfallEnemyState::Hide);
		Duration = FMath::FRandRange(Definition->HideTime.X, Definition->HideTime.Y)
			* (Health && Health->GetHealthShare() < 0.5f ? 1.5f : 1.f);
	}
	else
	{
		SetState(EAshfallEnemyState::TakeCover);
		Run(Cover, Definition->CombatSpeed * 0.8f);
	}
}

bool AAshfallEnemyController::ChoosePeek()
{
	int32 Best = INDEX_NONE;
	float BestScore = -BIG_NUMBER;
	for (int32 i = 0; i < Peeks.Num(); ++i)
	{
		// do not pop up where the crosshair waits, and not twice in a row at the same place
		float Score = FMath::FRandRange(0.f, 0.6f);
		if (UnderAim(Peeks[i] + FVector(0.f, 0.f, 135.f)) && FMath::FRand() < Definition->CrosshairAwareness)
		{
			Score -= 3.f;
		}
		if (i == LastPeek)
		{
			Score -= 0.5f;
		}
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = i;
		}
	}
	if (Best == INDEX_NONE)
	{
		return true;
	}
	if (BestScore < -1.5f)
	{
		return false;
	}
	LastPeek = Best;
	PeekSpot = Peeks[Best];
	return true;
}

void AAshfallEnemyController::StartPeek()
{
	SetState(EAshfallEnemyState::Peek);
	Body->UnCrouch();
	Weapon->PressAim();
	PeekDelays = 0;
	PeekLength = FMath::FRandRange(Definition->PeekTime.X, Definition->PeekTime.Y);
	ShotTimer = FMath::FRandRange(0.15f, 0.3f);
	BurstLeft = 0;
	bSawInPeek = false;
	if (!PeekSpot.Equals(Cover, 20.f))
	{
		Run(PeekSpot, Definition->AimWalkSpeed);
	}
}

// ---------------------------------------------------------------------------------------------- rush and flank
bool AAshfallEnemyController::StartPush()
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Navigation)
	{
		return false;
	}
	const float Towards = (Feet() - LastKnown).Rotation().Yaw;
	for (const float Offset : { 0.f, 25.f, -25.f, 55.f, -55.f, 90.f, -90.f })
	{
		for (const float Radius : { 400.f, 550.f })
		{
			FNavLocation Point;
			if (Navigation->ProjectPointToNavigation(LastKnown + FRotator(0.f, Towards + Offset, 0.f).Vector() * Radius,
				Point, FVector(60.f, 60.f, 150.f))
				&& Clear(Point.Location + FVector(0.f, 0.f, EyeStanding), LastKnown + FVector(0.f, 0.f, 40.f)))
			{
				Goal = Point.Location;
				bHasCover = false;
				Body->UnCrouch();
				SetState(EAshfallEnemyState::Push);
				Run(Goal, Definition->CombatSpeed);
				Say(EAshfallBark::Push);
				Signal(EAshfallGesture::Advance, LastKnown);
				UE_LOG(LogFITactics, Display, TEXT("[FIAI] %s decides: rush"), *Body->GetName());
				return true;
			}
		}
	}
	return false;
}

bool AAshfallEnemyController::FindFlank(FVector& Out) const
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Navigation)
	{
		return false;
	}
	// go around relative to where the pressure already comes from
	FVector From = Body->GetActorLocation();
	bool bHasAlly = false;
	ForEachAlly(4000.f, [&](AController*, APawn* Ally) { From = Ally->GetActorLocation(); bHasAlly = true; });
	const float Front = (From - LastKnown).Rotation().Yaw;
	if (bHasAlly && FMath::Abs(FMath::FindDeltaAngleDegrees(Front, (Body->GetActorLocation() - LastKnown).Rotation().Yaw)) > 75.f)
	{
		return false;   // the two already have the target between them
	}
	const FVector Threat = LastKnown + FVector(0.f, 0.f, 62.f);

	struct FCandidate
	{
		FVector Spot;
		float Score;
	};
	TArray<FCandidate> Found;
	for (float Offset = 60.f; Offset <= 165.f; Offset += 15.f)
	{
		for (const float Side : { 1.f, -1.f })
		{
			for (const float Radius : { 450.f, 650.f, 900.f })
			{
				FNavLocation Point;
				if (!Navigation->ProjectPointToNavigation(LastKnown + FRotator(0.f, Front + Side * Offset, 0.f).Vector() * Radius,
					Point, FVector(60.f, 60.f, 150.f))
					|| FVector::Dist2D(Feet(), Point.Location) < 450.f
					|| !Clear(Point.Location + FVector(0.f, 0.f, EyeStanding), Threat))
				{
					continue;
				}
				float Score = -FMath::Abs(Offset - 105.f) * 4.f - FVector::Dist2D(Feet(), Point.Location) * 0.3f
					+ FMath::FRandRange(0.f, 80.f);
				if (!Clear(Point.Location + FVector(0.f, 0.f, ChestCrouched), Threat))
				{
					Score += 250.f;   // something to hide behind on arrival
				}
				Found.Add({ Point.Location, Score });
			}
		}
	}
	Found.Sort([](const FCandidate& A, const FCandidate& B) { return A.Score > B.Score; });

	// of the best spots take the one with the least visible way there
	float Best = -BIG_NUMBER;
	for (int32 i = 0; i < FMath::Min(Found.Num(), 10); ++i)
	{
		const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), Feet(), Found[i].Spot, Body);
		if (!Path || !Path->IsValid() || Path->IsPartial() || Path->GetPathLength() > 3500.f)
		{
			continue;
		}
		int32 Visible = 0;
		for (int32 p = 1; p < Path->PathPoints.Num(); ++p)
		{
			const FVector A = Path->PathPoints[p - 1], B = Path->PathPoints[p];
			const int32 Samples = FMath::Max(1, FMath::CeilToInt32(FVector::Dist(A, B) / 150.f));
			for (int32 s = 0; s < Samples; ++s)
			{
				const FVector At = FMath::Lerp(A, B, (s + 0.5f) / Samples);
				Visible += Clear(At + FVector(0.f, 0.f, 120.f), Threat) ? 1 : 0;
				// walking right past the target is no flank
				Visible += FVector::Dist2D(At, LastKnown) < 300.f ? 3 : 0;
			}
		}
		const float Score = Found[i].Score - Visible * 70.f - Path->GetPathLength() * 0.15f;
		if (Score > Best)
		{
			Best = Score;
			Out = Found[i].Spot;
		}
	}
	return Best > -BIG_NUMBER;
}

bool AAshfallEnemyController::StartFlank()
{
	if (!Squad || !Squad->ClaimFlank(this, 10.f))
	{
		return false;
	}
	FVector Spot;
	if (!FindFlank(Spot))
	{
		Squad->EndFlank(this);
		return false;
	}
	Goal = Spot;
	bHasCover = false;
	BlindPeeks = 0;
	Body->UnCrouch();
	StopShooting();
	SetState(EAshfallEnemyState::Flank);
	Run(Goal, Definition->CombatSpeed);
	Say(EAshfallBark::Flank);
	Signal(EAshfallGesture::Point, Goal);
	ForEachAlly(AlertRadius, [](AController* Other, APawn*) { IAshfallAlertableInterface::Execute_CoverAlly(Other, 7.f); });
	UE_LOG(LogFITactics, Display, TEXT("[FIAI] %s decides: flank"), *Body->GetName());
	return true;
}

// ---------------------------------------------------------------------------------------------- search
void AAshfallEnemyController::StartSearch()
{
	bHasCover = bWalking = false;
	Wait = 0.f;
	SearchTime = 0.f;
	SearchPoints.Reset();
	StopShooting();
	Body->UnCrouch();
	SetState(EAshfallEnemyState::Search);
	Say(EAshfallBark::Lost);

	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Navigation || !Squad)
	{
		SearchPoints.Add(LastKnown);
		return;
	}
	// where would they be by now, given the way they were going?
	const FVector Predicted = LastKnown + TargetVelocity.GetClampedToMaxSize2D(430.f) * 1.3f;
	if (!Squad->IsSearchClaimed(this, LastKnown, 250.f))
	{
		SearchPoints.Add(LastKnown);
		Squad->ClaimSearch(this, LastKnown);
	}
	// then the places around it that cannot be seen from here: that is where one hides
	struct FCandidate
	{
		FVector Spot;
		float Score;
	};
	TArray<FCandidate> Found;
	const FVector Eyes = Body->GetPawnViewLocation();
	for (const float Radius : { 200.f, 350.f, 500.f, 700.f })
	{
		for (float Angle = 0.f; Angle < 360.f; Angle += 30.f)
		{
			FNavLocation Point;
			if (Navigation->ProjectPointToNavigation(Predicted + FRotator(0.f, Angle, 0.f).Vector() * Radius, Point,
				FVector(50.f, 50.f, 150.f)) && !Clear(Eyes, Point.Location + FVector(0.f, 0.f, 100.f)))
			{
				Found.Add({ Point.Location, -Radius + FMath::FRandRange(0.f, 250.f) });
			}
		}
	}
	Found.Sort([](const FCandidate& A, const FCandidate& B) { return A.Score > B.Score; });
	for (const FCandidate& Candidate : Found)
	{
		const bool bNear = SearchPoints.ContainsByPredicate([&](const FVector& P) { return FVector::Dist2D(P, Candidate.Spot) < 180.f; });
		if (!bNear && !Squad->IsSearchClaimed(this, Candidate.Spot, 160.f))
		{
			SearchPoints.Add(Candidate.Spot);
			Squad->ClaimSearch(this, Candidate.Spot);
			if (SearchPoints.Num() >= 4)
			{
				break;
			}
		}
	}
	// open ground all around: still have a look in a few directions before giving up
	for (int32 i = 0; i < 6 && SearchPoints.Num() < 3; ++i)
	{
		FNavLocation Point;
		if (Navigation->GetRandomReachablePointInRadius(Predicted, 700.f, Point)
			&& FVector::Dist2D(Point.Location, Feet()) > 250.f && !Squad->IsSearchClaimed(this, Point.Location, 300.f))
		{
			SearchPoints.Add(Point.Location);
			Squad->ClaimSearch(this, Point.Location);
		}
	}
	UE_LOG(LogFITactics, Display, TEXT("[FIAI] %s decides: search %d spots"), *Body->GetName(), SearchPoints.Num());
}

void AAshfallEnemyController::GiveUp()
{
	Target = nullptr;
	Home = Body->GetActorLocation();
	bWalking = false;
	Wait = 0.5f;
	AlertedTime = 45.f;
	Say(EAshfallBark::StaySharp);
	SetState(EAshfallEnemyState::Patrol);
}

void AAshfallEnemyController::TickSearch(float DeltaTime)
{
	Body->UnCrouch();
	Weapon->PressAim();
	if (bSees)
	{
		Say(EAshfallBark::Spotted);
		WarnAllies();
		EngagedTime = 0.f;
		GoToCover(Definition->PreferredDistance, false);
		return;
	}
	SearchTime += DeltaTime;
	if (SearchPoints.IsEmpty() || SearchTime > 24.f)
	{
		GiveUp();
		return;
	}
	const FVector Spot = SearchPoints[0];
	if (!bWalking)
	{
		bWalking = true;
		Wait = 0.f;
		Run(Spot, Definition->AimWalkSpeed);
		SetFocalPoint(Spot + FVector(0.f, 0.f, 110.f));
	}
	else if (HasArrived(Spot, 80.f) || (StateTime > 0.5f && GetMoveStatus() == EPathFollowingStatus::Idle))
	{
		// sweep the corner before moving on
		Wait += DeltaTime;
		SetFocalPoint(Body->GetPawnViewLocation()
			+ FRotator(0.f, Body->GetActorRotation().Yaw + FMath::Sin(Wait * 4.f) * 75.f, 0.f).Vector() * 300.f);
		if (Wait > 1.5f)
		{
			SearchPoints.RemoveAt(0);
			bWalking = false;
			if (SearchPoints.Num())
			{
				Say(EAshfallBark::Search);
			}
		}
	}
	else
	{
		SetFocalPoint(Spot + FVector(0.f, 0.f, 110.f));
	}
}

// ---------------------------------------------------------------------------------------------- the plan
void AAshfallEnemyController::Think()
{
	const float Range = FVector::Dist(Body->GetActorLocation(), LastKnown);

	// badly hurt: get away and let the others work
	if (!bRetreated && Health && Health->GetHealthShare() < Definition->RetreatHealthShare)
	{
		if (GoToCover(Definition->PreferredDistance + 600.f, true))
		{
			bRetreated = true;
			Suppression = FMath::Max(Suppression, 0.4f);
			Say(EAshfallBark::Retreat);
			ForEachAlly(AlertRadius, [](AController* Other, APawn*) { IAshfallAlertableInterface::Execute_CoverAlly(Other, 5.f); });
			UE_LOG(LogFITactics, Display, TEXT("[FIAI] %s decides: retreat"), *Body->GetName());
			return;
		}
	}
	const bool bFit = !Health || Health->GetHealthShare() >= Definition->RetreatHealthShare;

	// an opening: the target reloads or is nearly done for
	if (RushCooldown <= 0.f && bFit && Suppression < 0.6f && Range > 450.f && Range < 2200.f && (bSees || Unseen < 4.f))
	{
		const UAshfallHealthComponent* Theirs = Target->FindComponentByClass<UAshfallHealthComponent>();
		if (TargetVulnerable() || (bSees && Theirs && Theirs->GetHealthShare() < 0.35f))
		{
			RushCooldown = 2.5f;
			if (FMath::FRand() < Definition->RushChance && StartPush())
			{
				RushCooldown = 9.f;
				return;
			}
		}
	}

	// shooting from far away at someone who stays put gets nowhere: close in
	if (bFit && Suppression < 0.5f && Range > Definition->PreferredDistance * 1.7f && CoverAge > 6.f && StillTime > 5.f
		&& (!Squad || !Squad->IsFlanking(this)) && GoToCover(Definition->PreferredDistance, true))
	{
		Say(EAshfallBark::Push);
		Signal(EAshfallGesture::Advance, LastKnown);
		UE_LOG(LogFITactics, Display, TEXT("[FIAI] %s decides: move up"), *Body->GetName());
		return;
	}

	// stalemate: somebody has to go around
	const bool bStale = Unseen > 2.f || StillTime > 5.f || BlindPeeks > 0;
	if (bFit && bStale && EngagedTime > 5.f && CoverAge > 2.5f && Range < 2500.f && FMath::FRand() < Definition->FlankChance * 0.4f)
	{
		StartFlank();
	}
}

void AAshfallEnemyController::TickTakeCover()
{
	// the last steps and close fights are done gun up, long ways at a run
	const float Range = FVector::Dist(Body->GetActorLocation(), LastKnown);
	bWantsFire = bSees && (Range < 800.f || FVector::Dist2D(Feet(), Cover) < 350.f);
	if (bWantsFire)
	{
		Weapon->PressAim();
	}
	else
	{
		Weapon->ReleaseAim();
	}
	Body->GetCharacterMovement()->MaxWalkSpeed = bWantsFire ? Definition->AimWalkSpeed : Definition->CombatSpeed;
	if (HasArrived(Cover, 40.f) || (StateTime > 0.5f && GetMoveStatus() == EPathFollowingStatus::Idle))
	{
		StopMovement();
		SetState(EAshfallEnemyState::Hide);
		Duration = FMath::FRandRange(Definition->HideTime.X, Definition->HideTime.Y);
	}
	else if (StateTime > 6.f)
	{
		GoToCover(Definition->PreferredDistance, true);
	}
}

void AAshfallEnemyController::TickHide(float DeltaTime)
{
	Body->Crouch();
	Weapon->ReleaseAim();
	const UAshfallWeaponDefinition* Gun = Weapon->GetWeapon();
	if (Gun && Weapon->GetAmmo() < Gun->MagazineSize / 2 && !Weapon->IsReloading())
	{
		Weapon->Reload();
		Say(EAshfallBark::Reload);
	}
	const float Range = FVector::Dist(Body->GetActorLocation(), LastKnown);
	const bool bFlanked = (ExposedTime > 1.2f && CoverAge > 2.5f) || (Range < 350.f && CoverAge > 1.f);
	if (bFlanked && GoToCover(Definition->PreferredDistance, true))
	{
		return;
	}
	if (State != EAshfallEnemyState::Hide || StateTime <= Duration || Weapon->IsReloading())
	{
		return;
	}
	if (Suppression > 0.8f && StateTime < Duration + 1.2f)
	{
		Say(EAshfallBark::Pinned);
		return;
	}
	// the target has moved and nothing can be seen from here any more: do not pop up at a wall, find a new angle
	const FVector Threat = LastKnown + FVector(0.f, 0.f, 62.f);
	const bool bUseless = !Peeks.ContainsByPredicate([&](const FVector& Spot)
	{
		return Clear(Spot + FVector(0.f, 0.f, EyeStanding), Threat);
	});
	if (bUseless && CoverAge > 3.5f && GoToCover(Definition->PreferredDistance, true))
	{
		UE_LOG(LogFITactics, Display, TEXT("[FIAI] %s decides: new angle"), *Body->GetName());
		return;
	}
	if (!ChoosePeek() && PeekDelays < 2)
	{
		++PeekDelays;
		Duration += FMath::FRandRange(0.4f, 0.9f);
		UE_LOG(LogFITactics, Display, TEXT("[FIAI] %s decides: wait, crosshair on the way out"), *Body->GetName());
		return;
	}
	StartPeek();
}

void AAshfallEnemyController::TickPeek(float DeltaTime)
{
	Body->GetCharacterMovement()->MaxWalkSpeed = Definition->AimWalkSpeed;
	Weapon->PressAim();
	bWantsFire = true;
	bSawInPeek |= bSees;

	// someone is lining up on us: step aside; back down only once the bullets actually come close
	const bool bTargeted = StateTime > 0.4f && UnderAim(Body->GetActorLocation() + FVector(0.f, 0.f, 35.f));
	if (bTargeted && StateTime > 0.8f && FMath::FRand() < Definition->CrosshairAwareness * 2.f * Suppression * DeltaTime)
	{
		UE_LOG(LogFITactics, Display, TEXT("[FIAI] %s decides: duck out of the crosshair"), *Body->GetName());
		Duck();
		return;
	}
	if (bTargeted && DodgeCooldown <= 0.f && FMath::FRand() < Definition->CrosshairAwareness * 3.f * DeltaTime)
	{
		const FVector Side = FVector::CrossProduct(FVector::UpVector, (LastKnown - Body->GetActorLocation()).GetSafeNormal2D());
		const FVector Step = Feet() + Side * FMath::FRandRange(80.f, 130.f) * (FMath::RandBool() ? 1.f : -1.f);
		if (Clear(Step + FVector(0.f, 0.f, EyeStanding), LastKnown + FVector(0.f, 0.f, 40.f)))
		{
			DodgeCooldown = 1.1f;
			MoveToLocation(Step, 20.f, false, true, true, true);
		}
	}
	if (StateTime < PeekLength && !Weapon->IsReloading() && Weapon->GetAmmo() > 0)
	{
		return;
	}
	UE_LOG(LogFITactics, Verbose, TEXT("[FIAI] %s peek over, saw=%d ammo=%d"), *Body->GetName(), bSawInPeek ? 1 : 0, Weapon->GetAmmo());
	BlindPeeks = bSawInPeek ? 0 : BlindPeeks + 1;
	if (BlindPeeks >= 4)
	{
		StartSearch();
		return;
	}
	if (BlindPeeks == 2)
	{
		if (StartFlank())
		{
			return;
		}
		if (GoToCover(FMath::Max(450.f, Definition->PreferredDistance * 0.65f), true))
		{
			return;
		}
	}
	else if (CoverAge > Definition->CoverCommitTime && FMath::FRand() < Definition->PushChance
		&& GoToCover(FMath::Max(450.f, Definition->PreferredDistance * 0.65f), true))
	{
		return;
	}
	Duck();
}

void AAshfallEnemyController::TickFight(float DeltaTime)
{
	// nothing to hide behind: shoot and do not stand still
	Body->GetCharacterMovement()->MaxWalkSpeed = Definition->AimWalkSpeed;
	Weapon->PressAim();
	bWantsFire = true;
	StrafeTimer -= DeltaTime;
	if (DodgeCooldown <= 0.f && UnderAim(Body->GetActorLocation() + FVector(0.f, 0.f, 30.f)))
	{
		StrafeTimer = FMath::Min(StrafeTimer, 0.15f);
		DodgeCooldown = 0.9f;
	}
	if (StrafeTimer <= 0.f)
	{
		StrafeTimer = FMath::FRandRange(1.2f, 2.4f);
		if (!Body->bIsCrouched && FMath::FRand() < 0.25f
			&& Clear(Feet() + FVector(0.f, 0.f, ChestCrouched), LastKnown + FVector(0.f, 0.f, 40.f)))
		{
			Body->Crouch();
		}
		else
		{
			Body->UnCrouch();
			const FVector Side = FVector::CrossProduct(FVector::UpVector, (LastKnown - Body->GetActorLocation()).GetSafeNormal2D());
			MoveToLocation(Feet() + Side * FMath::FRandRange(140.f, 230.f) * (FMath::RandBool() ? 1.f : -1.f), 30.f, false, true,
				true, true);
		}
	}
	if (!bSees && Unseen > 4.f)
	{
		StartSearch();
	}
	else if (CoverAge > 3.f)
	{
		CoverAge = 0.f;
		GoToCover(Definition->PreferredDistance, false);
	}
}

void AAshfallEnemyController::TickPush()
{
	const float Range = FVector::Dist(Body->GetActorLocation(), LastKnown);
	bWantsFire = bSees && Range < 1100.f;
	if (bWantsFire || Range < 800.f)
	{
		Weapon->PressAim();
		Body->GetCharacterMovement()->MaxWalkSpeed = Definition->AimWalkSpeed * 1.3f;
	}
	else
	{
		Weapon->ReleaseAim();
		Body->GetCharacterMovement()->MaxWalkSpeed = Definition->CombatSpeed;
	}
	const bool bThere = HasArrived(Goal, 90.f) || (StateTime > 0.5f && GetMoveStatus() == EPathFollowingStatus::Idle);
	if (Suppression > 0.9f)
	{
		GoToCover(Definition->PreferredDistance, false);
	}
	else if (bThere || StateTime > 5.f)
	{
		if (bSees)
		{
			CoverAge = 0.f;
			StrafeTimer = FMath::FRandRange(0.8f, 1.6f);
			StopMovement();
			SetState(EAshfallEnemyState::Fight);
		}
		else if (Unseen > 2.f)
		{
			StartSearch();
		}
		else
		{
			GoToCover(500.f, false);
		}
	}
}

void AAshfallEnemyController::TickFlank()
{
	const float Range = FVector::Dist(Body->GetActorLocation(), LastKnown);
	const bool bClose = FVector::Dist2D(Feet(), Goal) < 450.f;
	bWantsFire = bSees && (Range < 900.f || bClose);
	if (bWantsFire || bClose)
	{
		Weapon->PressAim();
		Body->GetCharacterMovement()->MaxWalkSpeed = Definition->AimWalkSpeed * 1.2f;
	}
	else
	{
		Weapon->ReleaseAim();
		Body->GetCharacterMovement()->MaxWalkSpeed = Definition->CombatSpeed;
	}
	const bool bThere = HasArrived(Goal, 100.f) || (StateTime > 1.f && GetMoveStatus() == EPathFollowingStatus::Idle);
	if (bThere || StateTime > 9.f || (bSees && Range < 650.f && StateTime > 1.5f))
	{
		if (bSees)
		{
			// the surprise counts: shoot first, look for cover afterwards
			CoverAge = 0.f;
			StrafeTimer = FMath::FRandRange(1.5f, 2.5f);
			StopMovement();
			SetState(EAshfallEnemyState::Fight);
		}
		else if (Unseen > 15.f)
		{
			StartSearch();
		}
		else
		{
			GoToCover(FMath::Max(500.f, Range), false);
		}
	}
}

void AAshfallEnemyController::TickSuppress(float DeltaTime)
{
	SuppressTime -= DeltaTime;
	Body->GetCharacterMovement()->MaxWalkSpeed = Definition->AimWalkSpeed;
	if (Weapon->IsReloading())
	{
		Body->Crouch();
		Say(EAshfallBark::Reload);
		return;
	}
	Body->UnCrouch();
	Weapon->PressAim();
	bWantsFire = true;
	if (bHasCover && !PeekSpot.Equals(Cover, 20.f) && !HasArrived(PeekSpot, 40.f) && GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		Run(PeekSpot, Definition->AimWalkSpeed);
	}
	const bool bDone = SuppressTime <= 0.f || (StateTime > 2.f && Squad && !Squad->IsFlanking(this));
	const bool bTooHot = Suppression > 0.85f && UnderAim(Body->GetActorLocation() + FVector(0.f, 0.f, 35.f));
	if (bDone || bTooHot)
	{
		Duck();
	}
}

void AAshfallEnemyController::TickCombat(float DeltaTime)
{
	// aim at the chest, or the head if that is all that shows; the hand wanders a little
	const float Steady = FMath::Lerp(Definition->FirstSightSpread, Definition->SettledSpread,
		FMath::Clamp(SeenTime / FMath::Max(Definition->AimSettleTime, 0.1f), 0.f, 1.f)) * (1.f + 0.25f * Suppression);
	Weapon->SpreadScale = Definition->SpreadScale * Steady;
	AimWander -= DeltaTime;
	if (AimWander <= 0.f)
	{
		AimWander = FMath::FRandRange(0.25f, 0.6f);
		AimOffset = FMath::VRand() * 14.f * Steady;
	}
	FVector Aim = (bSees ? Target->GetActorLocation() + TargetVelocity * 0.06f : LastKnown) + FVector(0.f, 0.f, 25.f);
	// the muzzle sits below the eyes: if the edge of a crate is in its way, go for the head
	const FVector Muzzle = Body->GetPawnViewLocation() - FVector(0.f, 0.f, 18.f);
	float Wander = 1.f;
	if (bSees && !Clear(Muzzle, Aim))
	{
		Aim.Z += 48.f;
		Wander = 0.5f;
	}
	if (State != EAshfallEnemyState::Search)
	{
		SetFocalPoint(Aim + AimOffset * Wander);
	}

	CoverAge += DeltaTime;
	EngagedTime += DeltaTime;
	ExposedTime = bExposed ? ExposedTime + DeltaTime : 0.f;
	if (FVector::Dist2D(LastKnown, Anchor) > 350.f)
	{
		Anchor = LastKnown;
		StillTime = 0.f;
	}
	StillTime += DeltaTime;
	bWantsFire = false;

	ThinkTimer -= DeltaTime;
	const bool bCanReplan = State == EAshfallEnemyState::Hide || State == EAshfallEnemyState::Peek || State == EAshfallEnemyState::Fight;
	if (ThinkTimer <= 0.f && bCanReplan)
	{
		ThinkTimer = FMath::FRandRange(0.4f, 0.8f);
		Think();
	}

	switch (State)
	{
	case EAshfallEnemyState::TakeCover: TickTakeCover(); break;
	case EAshfallEnemyState::Hide: TickHide(DeltaTime); break;
	case EAshfallEnemyState::Peek: TickPeek(DeltaTime); break;
	case EAshfallEnemyState::Fight: TickFight(DeltaTime); break;
	case EAshfallEnemyState::Push: TickPush(); break;
	case EAshfallEnemyState::Flank: TickFlank(); break;
	case EAshfallEnemyState::Suppress: TickSuppress(DeltaTime); break;
	case EAshfallEnemyState::Search: TickSearch(DeltaTime); break;
	default: break;
	}
	Shoot(DeltaTime);
}
