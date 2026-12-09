// Calm life of AAshfallEnemyController: patrolling, looking around, small talk, checking noises, finding corpses.
#include "AI/AshfallEnemyController.h"
#include "AI/AshfallEnemyCharacter.h"
#include "AI/AshfallEnemyDefinition.h"

#include "Combat/AshfallWeaponComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogFIRoutine, Log, All);

void AAshfallEnemyController::EndChat()
{
	if (ChatTime < 0.f)
	{
		return;
	}
	ChatTime = -1.f;
	ChatPartner = nullptr;
	ChatCooldown = FMath::FRandRange(25.f, 45.f);
	bWalking = false;
	Wait = FMath::FRandRange(0.3f, 1.f);
}

bool AAshfallEnemyController::InviteToChat_Implementation(AActor* Partner, FVector MeetAt)
{
	if (State != EAshfallEnemyState::Patrol || ChatTime >= 0.f || ChatCooldown > 0.f || AlertedTime > 0.f || Reaction >= 0.f)
	{
		return false;
	}
	ChatPartner = Partner;
	ChatSpot = MeetAt;
	ChatTime = 0.f;
	ChatTurn = 0;
	bChatStarter = false;
	LookPause = 0.f;
	Body->UnCrouch();
	Run(ChatSpot, Definition->PatrolSpeed);
	return true;
}

void AAshfallEnemyController::TickChat(float DeltaTime)
{
	const ACharacter* Partner = Cast<ACharacter>(ChatPartner.Get());
	if (!Partner || !UAshfallHealthComponent::IsAliveActor(Partner))
	{
		EndChat();
		return;
	}
	Weapon->ReleaseAim();
	ClearFocus(EAIFocusPriority::Gameplay);
	const bool bTogether = FVector::Dist2D(Partner->GetActorLocation(), Body->GetActorLocation()) < 260.f;
	if (ChatTime == 0.f && !bTogether)
	{
		// still on the way; give up if it takes too long
		Wait += DeltaTime;
		if (Wait > 14.f)
		{
			EndChat();
		}
		return;
	}
	if (ChatTime == 0.f)
	{
		StopMovement();
		UE_LOG(LogFIRoutine, Display, TEXT("[FIAI] %s chats with %s"), *Body->GetName(), *Partner->GetName());
	}
	ChatTime += DeltaTime;
	FaceToward(Partner->GetActorLocation(), DeltaTime);
	const FVector Face = Partner->GetActorLocation() + FVector(0.f, 0.f, 65.f);
	LookAt(Face, 0.4f);
	// they take turns: the one who asked speaks first
	const float Turn = 2.1f;
	const float MyTurn = 0.3f + (bChatStarter ? 0.f : Turn) + ChatTurn * Turn * 2.f;
	if (ChatTime >= MyTurn && ChatTurn < 2)
	{
		++ChatTurn;
		Say(bChatStarter ? EAshfallBark::Chat : EAshfallBark::ChatReply);
		Signal(EAshfallGesture::Talk, Face, 1.5f);
	}
	if (ChatTime > Turn * 4.f)
	{
		EndChat();
	}
}

void AAshfallEnemyController::TickPatrol(float DeltaTime)
{
	if (ChatTime >= 0.f)
	{
		TickChat(DeltaTime);
		return;
	}
	const bool bOnEdge = AlertedTime > 0.f;
	if (bOnEdge)
	{
		Weapon->PressAim();   // gun stays up after a contact
	}
	else
	{
		Weapon->ReleaseAim();
	}
	ClearFocus(EAIFocusPriority::Gameplay);
	Weapon->SpreadScale = Definition->SpreadScale;

	const FVector Head = Body->GetActorLocation() + FVector(0.f, 0.f, 70.f);
	if (bWalking)
	{
		// glance around while walking
		GlanceTimer -= DeltaTime;
		if (GlanceTimer <= 0.f)
		{
			GlanceTimer = FMath::FRandRange(bOnEdge ? 0.8f : 2.f, bOnEdge ? 2.f : 4.5f);
			const float Side = FMath::FRandRange(30.f, 75.f) * (FMath::RandBool() ? 1.f : -1.f);
			LookAt(Head + FRotator(FMath::FRandRange(-8.f, 6.f), Body->GetActorRotation().Yaw + Side, 0.f).Vector() * 600.f,
				FMath::FRandRange(0.8f, 1.6f));
		}
		if (GetMoveStatus() == EPathFollowingStatus::Idle)
		{
			bWalking = false;
			LookStep = 0;
			Wait = 0.f;
			LookPause = FMath::FRandRange(2.5f, 5.f);
			LookYaw = Body->GetActorRotation().Yaw;
		}
		return;
	}

	if (LookPause > 0.f)
	{
		// stop at the post: left, right, sometimes turn round or kneel down to check something
		Wait += DeltaTime;
		const float Share = Wait / LookPause;
		if (LookStep == 0)
		{
			LookStep = 1;
			LookAt(Head + FRotator(0.f, LookYaw - 65.f, 0.f).Vector() * 500.f, LookPause * 0.35f);
		}
		else if (LookStep == 1 && Share > 0.35f)
		{
			LookStep = 2;
			LookAt(Head + FRotator(0.f, LookYaw + 65.f, 0.f).Vector() * 500.f, LookPause * 0.3f);
		}
		else if (LookStep == 2 && Share > 0.65f)
		{
			LookStep = 3;
			if (!bOnEdge && FMath::FRand() < 0.2f)
			{
				Body->Crouch();
				LookAt(Head + FRotator(-30.f, LookYaw, 0.f).Vector() * 200.f, LookPause * 0.35f);
			}
			else if (FMath::FRand() < 0.5f)
			{
				LookYaw += FMath::FRandRange(100.f, 180.f) * (FMath::RandBool() ? 1.f : -1.f);
			}
		}
		if (LookStep == 3 && !Body->bIsCrouched)
		{
			FaceToward(Body->GetActorLocation() + FRotator(0.f, LookYaw, 0.f).Vector() * 100.f, DeltaTime);
		}

		// somebody nearby for a word?
		if (ChatCooldown <= 0.f && !bOnEdge && LookStep >= 1)
		{
			ChatCooldown = 6.f;
			if (FMath::FRand() < Definition->Chattiness)
			{
				ForEachAlly(1600.f, [this](AController* Other, APawn* Ally)
				{
					const FVector Between = (Ally->GetActorLocation() - Body->GetActorLocation()).GetSafeNormal2D();
					const FVector Middle = (Ally->GetActorLocation() + Body->GetActorLocation()) * 0.5f - FVector(0.f, 0.f, 90.f);
					if (ChatTime < 0.f
						&& IAshfallAlertableInterface::Execute_InviteToChat(Other, Body, Middle + Between * 75.f))
					{
						ChatPartner = Ally;
						ChatSpot = Middle - Between * 75.f;
						ChatTime = 0.f;
						ChatTurn = 0;
						bChatStarter = true;
						Wait = 0.f;
						LookPause = 0.f;
						Body->UnCrouch();
						Run(ChatSpot, Definition->PatrolSpeed);
					}
				});
				if (ChatTime >= 0.f)
				{
					return;
				}
			}
		}
		if (Wait < LookPause)
		{
			return;
		}
		LookPause = 0.f;
		Wait = 0.f;
		Body->UnCrouch();
	}

	Wait -= DeltaTime;
	if (Wait > 0.f)
	{
		return;
	}
	const AAshfallEnemyCharacter* Enemy = Cast<AAshfallEnemyCharacter>(Body);
	FVector Where = Home;
	if (Enemy && Enemy->PatrolPoints.Num())
	{
		PatrolIndex = (PatrolIndex + 1) % Enemy->PatrolPoints.Num();
		if (const AActor* Point = Enemy->PatrolPoints[PatrolIndex])
		{
			Where = Point->GetActorLocation();
		}
	}
	else if (const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		FNavLocation Point;
		if (Navigation->GetRandomReachablePointInRadius(Home, 700.f, Point))
		{
			Where = Point.Location;
		}
	}
	bWalking = true;
	Body->UnCrouch();
	// nobody walks like a metronome
	Run(Where, Definition->PatrolSpeed * FMath::FRandRange(0.85f, 1.15f) * (bOnEdge ? 1.2f : 1.f));
}

// ---------------------------------------------------------------------------------------------- noises
void AAshfallEnemyController::StartInvestigate(const FVector& Location, bool bSupport)
{
	EndChat();
	Target = nullptr;
	LastKnown = Location;
	Wait = 0.f;
	LookPause = 0.f;
	bWalking = bCheckedAround = false;
	bSupporting = bSupport;
	NoiseDelay = FMath::FRandRange(0.7f, 1.2f) + (bSupport ? 0.9f : 0.f);
	StopMovement();
	Body->UnCrouch();
	LookAt(Location + FVector(0.f, 0.f, 60.f), NoiseDelay + 1.f);
	SetState(EAshfallEnemyState::Investigate);
	if (!bSupport)
	{
		Say(EAshfallBark::HeardNoise);
	}
}

void AAshfallEnemyController::InvestigateNoise_Implementation(FVector Location)
{
	if (State != EAshfallEnemyState::Patrol || Reaction >= 0.f)
	{
		return;
	}
	NoiseAt = Location;
	NoiseTime = GetWorld()->GetTimeSeconds();
	// not the same spot as the one in front
	const FVector Side = FVector::CrossProduct(FVector::UpVector, (Location - Body->GetActorLocation()).GetSafeNormal2D());
	StartInvestigate(Location + Side * (FMath::RandBool() ? 220.f : -220.f), true);
}

void AAshfallEnemyController::TickInvestigate(float DeltaTime)
{
	if (NoiseDelay > 0.f)
	{
		// first a moment of listening
		NoiseDelay -= DeltaTime;
		FaceToward(LastKnown, DeltaTime * 0.6f);
		return;
	}
	Weapon->PressAim();
	if (!bWalking)
	{
		bWalking = true;
		Wait = 0.f;
		SetFocalPoint(LastKnown + FVector(0.f, 0.f, 100.f));
		Run(LastKnown, Definition->AimWalkSpeed * (bSupporting ? 0.8f : 1.f));
		if (!bCheckedAround)
		{
			Say(bSupporting ? EAshfallBark::Covering : EAshfallBark::CheckingNoise);
			if (!bSupporting)
			{
				Signal(EAshfallGesture::Halt, LastKnown, 0.9f);
			}
		}
	}
	else if (HasArrived(LastKnown, 180.f) || (StateTime > 1.5f && GetMoveStatus() == EPathFollowingStatus::Idle))
	{
		Wait += DeltaTime;
		SetFocalPoint(Body->GetPawnViewLocation()
			+ FRotator(0.f, Body->GetActorRotation().Yaw + FMath::Sin(Wait * 2.4f) * 75.f, 0.f).Vector() * 300.f);
		if (Wait < 2.6f)
		{
			return;
		}
		// one more corner nearby, then give up
		FNavLocation Point;
		const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
		if (!bCheckedAround && Navigation && Navigation->GetRandomReachablePointInRadius(LastKnown, 450.f, Point))
		{
			bCheckedAround = true;
			bWalking = false;
			LastKnown = Point.Location;
			return;
		}
		bWalking = false;
		Wait = 0.5f;
		AlertedTime = 25.f;
		Say(EAshfallBark::Nothing);
		SetState(EAshfallEnemyState::Patrol);
	}
}

// ---------------------------------------------------------------------------------------------- corpses
void AAshfallEnemyController::LookForCorpses()
{
	CorpseTimer -= GetWorld()->GetDeltaSeconds();
	if (CorpseTimer > 0.f)
	{
		return;
	}
	CorpseTimer = 0.5f;
	const FVector Eyes = Body->GetPawnViewLocation();
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		if (*It == Body || Corpses.Contains(*It) || UAshfallHealthComponent::IsAliveActor(*It)
			|| !UAshfallHealthComponent::AreAllies(Body, *It))
		{
			continue;
		}
		const FVector Lies = It->GetMesh()->GetSocketLocation(TEXT("spine_03"));
		const FVector To = Lies - Eyes;
		const float Half = FMath::DegreesToRadians(Definition->SightHalfAngle);
		if (To.Size() > Definition->SightRange
			|| FVector::DotProduct(To.GetSafeNormal2D(), Body->GetActorForwardVector()) < FMath::Cos(Half))
		{
			continue;
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallEnemyCorpse), true, Body);
		Params.AddIgnoredActor(*It);
		if (GetWorld()->LineTraceTestByObjectType(Eyes, Lies + FVector(0.f, 0.f, 15.f),
			FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			continue;
		}
		Corpses.Add(*It);
		const APlayerController* Player = GetWorld()->GetFirstPlayerController();
		APawn* Suspect = Player ? Player->GetPawn() : nullptr;
		if (!IsHostile(Suspect))
		{
			continue;
		}
		EndChat();
		Say(EAshfallBark::ManDown);
		Signal(EAshfallGesture::Point, Lies);
		UE_LOG(LogFIRoutine, Display, TEXT("[FIAI] %s found a body"), *Body->GetName());
		// they do not know where the player is, only where it happened
		Target = Suspect;
		LastKnown = Lies;
		TargetVelocity = FVector::ZeroVector;
		Unseen = 100.f;
		Reaction = -1.f;
		StartSearch();
		return;
	}
}
