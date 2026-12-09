#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "AshfallAlertableInterface.generated.h"

UINTERFACE(BlueprintType)
class ASHFALL_API UAshfallAlertableInterface : public UInterface
{
	GENERATED_BODY()
};

/** Implemented by AI controllers so a squad can talk to each other without knowing each other's class. */
class ASHFALL_API IAshfallAlertableInterface
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "AI") void AlertToThreat(AActor* Threat, FVector Location);
	/** Cover spot this agent is using, so others pick a different one. Zero if none. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "AI") FVector GetClaimedCover() const;
	/** A hostile bullet passed close by or hit the cover. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "AI") void NoticeShotNearby(AActor* Shooter, FVector Closest);
	/** An ally was killed. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "AI") void NoticeAllyDown(AActor* Killer, FVector Location);
	/** Someone asks to come along and look at a noise. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "AI") void InvestigateNoise(FVector Location);
	/** An ally flanks: keep the threat's head down meanwhile. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "AI") void CoverAlly(float Seconds);
	/** Small talk on patrol. False if this agent has no time. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "AI") bool InviteToChat(AActor* Partner, FVector MeetAt);
};
