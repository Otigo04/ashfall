#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "AshfallAIDebugInterface.generated.h"

/** How much an AI knows about its enemy, from nothing to open fight. */
UENUM(BlueprintType)
enum class EAshfallAwareness : uint8
{
	Unaware,       // patrol
	Noticing,      // sees something, reaction time is running
	HeardNoise,    // goes to look
	Searching,     // had a target and lost it
	Combat,
	Dead
};

/** Snapshot of one AI for debug displays. */
USTRUCT(BlueprintType)
struct FAshfallAIDebugInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") EAshfallAwareness Awareness = EAshfallAwareness::Unaware;
	/** What it is doing right now, ready to show. */
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") FString Action;
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") FString Name;
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") FString Weapon;
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") int32 Ammo = 0;
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") bool bSeesTarget = false;
	/** 0..1 while Noticing. */
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") float Notice = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") bool bHasLastKnown = false;
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") FVector LastKnown = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") bool bHasCover = false;
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") FVector Cover = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") FVector Peek = FVector::ZeroVector;
	/** What the marked point is: cover, where it flanks or rushes to. */
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") FString GoalLabel;
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") float SightRange = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") float SightHalfAngle = 0.f;
	/** Allies it has just told about the target, and how many seconds ago. */
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") TArray<TObjectPtr<AActor>> Told;
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") float ToldAge = 1000.f;
	/** Last noise it reacted to. */
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") FVector Noise = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "AI Debug") float NoiseAge = 1000.f;
};

UINTERFACE(BlueprintType)
class ASHFALL_API UAshfallAIDebugInterface : public UInterface
{
	GENERATED_BODY()
};

/** Implemented by AI controllers that can be inspected by the debug overlay. */
class ASHFALL_API IAshfallAIDebugInterface
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "AI Debug") FAshfallAIDebugInfo GetAIDebugInfo() const;
};
