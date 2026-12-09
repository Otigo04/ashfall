#include "Player/AshfallFootstepComponent.h"
#include "Audio/AshfallAudioSubsystem.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Perception/AISense_Hearing.h"
#include "Sound/SoundBase.h"

UAshfallFootstepComponent::UAshfallFootstepComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UAshfallFootstepComponent::BeginPlay()
{
	Super::BeginPlay();
	Character = Cast<ACharacter>(GetOwner());
	if (!Character)
	{
		SetComponentTickEnabled(false);
		return;
	}
	if (Sounds.IsEmpty())
	{
		for (int32 i = 1; i <= 8; ++i)
		{
			const FString Path = FString::Printf(TEXT("/Game/Ashfall/Audio/SFX/Footsteps/SW_Step_%02d.SW_Step_%02d"), i, i);
			if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
			{
				Sounds.Add(Sound);
			}
		}
	}
}

void UAshfallFootstepComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	const USkeletalMeshComponent* Mesh = Character->GetMesh();
	const FVector Velocity = Character->GetVelocity() * FVector(1.f, 1.f, 0.f);
	const float Speed = Velocity.Size();
	SinceStep += DeltaTime;
	if (!Mesh || Mesh->IsSimulatingPhysics() || !Character->GetCharacterMovement()->IsMovingOnGround() || Speed < 40.f)
	{
		LastSpread = LastChange = Travelled = 0.f;
		return;
	}
	Travelled += Speed * DeltaTime;

	const FVector Left = Mesh->GetSocketLocation(TEXT("foot_l"));
	const FVector Right = Mesh->GetSocketLocation(TEXT("foot_r"));
	const float Spread = FMath::Abs(FVector::DotProduct(Left - Right, Velocity / Speed));
	const float Change = Spread - LastSpread;
	const bool bStrike = LastChange > 0.f && Change <= 0.f && LastSpread > 22.f;
	LastSpread = Spread;
	LastChange = Change;

	const bool bRunning = Speed > RunSpeed;
	// the distance check covers poses where the feet never open far enough
	const bool bStep = (bStrike && SinceStep > 0.22f) || Travelled > (bRunning ? 230.f : 170.f);
	if (!bStep)
	{
		return;
	}
	SinceStep = 0.f;
	Travelled = 0.f;
	if (Sounds.Num())
	{
		const bool bLeftLeads = FVector::DotProduct(Left - Right, Velocity) > 0.f;
		const float Volume = Character->bIsCrouched ? CrouchVolume : bRunning ? RunVolume : WalkVolume;
		UAshfallAudioSubsystem::Play(this, Sounds[FMath::RandHelper(Sounds.Num())], bLeftLeads ? Left : Right,
			EAshfallSoundCategory::Footstep, Volume, FMath::FRandRange(0.92f, 1.08f));
	}
	if (bRunning && RunNoiseRange > 0.f && Character->IsPlayerControlled())
	{
		UAISense_Hearing::ReportNoiseEvent(this, Character->GetActorLocation(), 1.f, Character, RunNoiseRange);
	}
}
