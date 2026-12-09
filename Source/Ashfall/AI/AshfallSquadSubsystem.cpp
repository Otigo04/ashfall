#include "AI/AshfallSquadSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/Controller.h"

bool UAshfallSquadSubsystem::ClaimFlank(AController* Who, float Seconds)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (IsFlanking(Who) || Now < FlankAllowedAt)
	{
		return false;
	}
	Flanker = Who;
	FlankUntil = Now + Seconds;
	return true;
}

void UAshfallSquadSubsystem::EndFlank(AController* Who)
{
	if (Flanker.Get() == Who)
	{
		Flanker = nullptr;
		FlankAllowedAt = GetWorld()->GetTimeSeconds() + FlankPause;
	}
}

bool UAshfallSquadSubsystem::IsFlanking(const AController* Except) const
{
	return Flanker.IsValid() && Flanker.Get() != Except && GetWorld()->GetTimeSeconds() < FlankUntil;
}

void UAshfallSquadSubsystem::ClaimSearch(const AController* Who, const FVector& Spot)
{
	const float Now = GetWorld()->GetTimeSeconds();
	Searched.RemoveAll([Now](const FClaim& Claim) { return Now - Claim.Time > 15.f; });
	Searched.Add({ Who, Spot, Now });
}

bool UAshfallSquadSubsystem::IsSearchClaimed(const AController* Who, const FVector& Spot, float Radius) const
{
	const float Now = GetWorld()->GetTimeSeconds();
	return Searched.ContainsByPredicate([&](const FClaim& Claim)
	{
		return Claim.Who.Get() != Who && Now - Claim.Time < 15.f && FVector::Dist2D(Claim.Spot, Spot) < Radius;
	});
}
