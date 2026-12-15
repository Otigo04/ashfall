#include "Building/AshfallBreakable.h"

#include "Audio/AshfallAudioSubsystem.h"
#include "Building/AshfallDebrisFX.h"
#include "Engine/World.h"
#include "Sound/SoundBase.h"

void AshfallBreak::PlayFeedback(const UObject* WorldContext, const FAshfallBreakProfile& Profile, const FVector& Point, const FVector& Normal, bool bBroke)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (AAshfallDebrisFX* Debris = AAshfallDebrisFX::Get(World))
	{
		Debris->Burst(Point, Normal, bBroke ? Profile.SplintersPerBreak : Profile.SplintersPerHit, Profile.SplinterSizeCm, Profile.SplinterColor);
	}
	const TArray<TObjectPtr<USoundBase>>& Sounds = bBroke && Profile.BreakSounds.Num() ? Profile.BreakSounds : Profile.HitSounds;
	if (Sounds.Num())
	{
		UAshfallAudioSubsystem::Play(World, Sounds[FMath::RandHelper(Sounds.Num())], Point, EAshfallSoundCategory::Impact,
			Profile.SoundVolume, FMath::FRandRange(0.92f, 1.08f));
	}
}

void UAshfallBreakableRegistry::Add(AActor* Thing)
{
	UWorld* World = Thing ? Thing->GetWorld() : nullptr;
	if (UAshfallBreakableRegistry* Registry = World ? World->GetSubsystem<UAshfallBreakableRegistry>() : nullptr)
	{
		Registry->Things.AddUnique(Thing);
	}
}

void UAshfallBreakableRegistry::Remove(AActor* Thing)
{
	UWorld* World = Thing ? Thing->GetWorld() : nullptr;
	if (UAshfallBreakableRegistry* Registry = World ? World->GetSubsystem<UAshfallBreakableRegistry>() : nullptr)
	{
		Registry->Things.RemoveSingleSwap(Thing);
	}
}

AActor* UAshfallBreakableRegistry::FindBest(const FVector& From, const FVector& Goal, float RadiusCm) const
{
	AActor* Best = nullptr;
	float BestCost = TNumericLimits<float>::Max();
	for (const TWeakObjectPtr<AActor>& Entry : Things)
	{
		AActor* Thing = Entry.Get();
		const IAshfallBreakable* Breakable = Cast<IAshfallBreakable>(Thing);
		if (!Breakable || !Breakable->IsBreakable())
		{
			continue;
		}
		const FVector Contact = Breakable->GetBreakContactPoint(From);
		const float Near = FVector::Dist2D(From, Contact);
		if (Near > RadiusCm)
		{
			continue;
		}
		const float Cost = Near + FVector::Dist(Contact, Goal);   // the way to it plus the way on to the victim
		if (Cost < BestCost)
		{
			BestCost = Cost;
			Best = Thing;
		}
	}
	return Best;
}

// ---------------------------------------------------------------- debug (console)

#if !UE_BUILD_SHIPPING
#include "Core/AshfallLog.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

// Ashfall.DebugBreak [Damage] [PlayerIndex]: logs every breakable thing; with a damage, the nearest one to the player takes a
// blow of that size, as if a zombie had hit it (server only).
static FAutoConsoleCommandWithWorldAndArgs CmdDebugBreak(
	TEXT("Ashfall.DebugBreak"), TEXT("Ashfall.DebugBreak [Damage] [PlayerIndex]: lists the breakable things; with a number hits the nearest one to the player (server only)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const UAshfallBreakableRegistry* Registry = World && World->GetNetMode() != NM_Client ? World->GetSubsystem<UAshfallBreakableRegistry>() : nullptr;
		if (!Registry)
		{
			return;
		}
		for (const TWeakObjectPtr<AActor>& Entry : Registry->GetThings())
		{
			if (const AActor* Thing = Entry.Get())
			{
				UE_LOG(LogAshfall, Display, TEXT("Breakable %s at %s, breakable %s"), *Thing->GetName(), *Thing->GetActorLocation().ToCompactString(),
					Cast<IAshfallBreakable>(Thing) && Cast<IAshfallBreakable>(Thing)->IsBreakable() ? TEXT("yes") : TEXT("no"));
			}
		}
		if (Args.Num() == 0)
		{
			return;
		}
		const int32 Index = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;
		int32 Seen = 0;
		APawn* Body = nullptr;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It && !Body; ++It)
		{
			APawn* Candidate = It->Get() ? It->Get()->GetPawn() : nullptr;
			if (Candidate && Seen++ == Index)
			{
				Body = Candidate;
			}
		}
		AActor* Nearest = Body ? Registry->FindBest(Body->GetActorLocation(), Body->GetActorLocation(), 3000.f) : nullptr;
		if (IAshfallBreakable* Breakable = Cast<IAshfallBreakable>(Nearest))
		{
			UE_LOG(LogAshfall, Display, TEXT("DebugBreak: %.0f damage to %s"), FCString::Atof(*Args[0]), *Nearest->GetName());
			Breakable->ApplyStructureDamage(FCString::Atof(*Args[0]), Body, Body->GetActorLocation());
		}
		else
		{
			UE_LOG(LogAshfall, Display, TEXT("DebugBreak: nothing breakable within 30 m of the player."));
		}
	}));
#endif
