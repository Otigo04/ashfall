#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AshfallSquadSubsystem.generated.h"

class AController;

/**
 * Shared agreements of the AI: only one flanks at a time, and nobody searches a spot that someone else is
 * already checking. Server only, like the AI controllers.
 */
UCLASS()
class ASHFALL_API UAshfallSquadSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Pause between two flanking attempts of the squad, seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad") float FlankPause = 11.f;

	UFUNCTION(BlueprintCallable, Category = "Squad") bool ClaimFlank(AController* Who, float Seconds);
	UFUNCTION(BlueprintCallable, Category = "Squad") void EndFlank(AController* Who);
	UFUNCTION(BlueprintPure, Category = "Squad") bool IsFlanking(const AController* Except = nullptr) const;

	void ClaimSearch(const AController* Who, const FVector& Spot);
	bool IsSearchClaimed(const AController* Who, const FVector& Spot, float Radius) const;

private:
	struct FClaim
	{
		TWeakObjectPtr<const AController> Who;
		FVector Spot;
		float Time;
	};
	TWeakObjectPtr<AController> Flanker;
	float FlankUntil = 0.f;
	float FlankAllowedAt = 0.f;
	TArray<FClaim> Searched;
};
