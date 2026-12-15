#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Subsystems/WorldSubsystem.h"
#include "AshfallBreakable.generated.h"

class USoundBase;

/**
 * What a breakable thing looks and sounds like when it is hit and when it breaks, and where an attacker stands.
 * Lives in the definition data assets (DA_Barricade_*, DA_BuildPiece_*), so a new material is data, not code.
 */
USTRUCT(BlueprintType)
struct FAshfallBreakProfile
{
	GENERATED_BODY()

	/** One is picked at random for each blow that does not break anything. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Break") TArray<TObjectPtr<USoundBase>> HitSounds;
	/** One is picked at random when a layer or a piece gives way. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Break") TArray<TObjectPtr<USoundBase>> BreakSounds;
	/** Colour of the flying splinters. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Break") FLinearColor SplinterColor = FLinearColor(0.28f, 0.17f, 0.08f);
	/** Splinters thrown by a blow, and by the blow that breaks it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Break", meta = (ClampMin = "0", ClampMax = "60")) int32 SplintersPerHit = 6;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Break", meta = (ClampMin = "0", ClampMax = "60")) int32 SplintersPerBreak = 22;
	/** Edge length of the biggest splinter (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Break", meta = (ClampMin = "1")) float SplinterSizeCm = 16.f;
	/** How far in front of the thing an attacker stands to hit it (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Break", meta = (ClampMin = "20")) float StandOffsetCm = 110.f;
	/** Loudness of the sounds (1 = as recorded). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Break", meta = (ClampMin = "0", ClampMax = "2")) float SoundVolume = 1.f;
};

namespace AshfallBreak
{
	/** Splinters and a sound at Point for one blow (bBroke: the one that gives way). Local only, every machine plays its own. */
	ASHFALL_API void PlayFeedback(const UObject* WorldContext, const FAshfallBreakProfile& Profile, const FVector& Point, const FVector& Normal, bool bBroke);
}

UINTERFACE(MinimalAPI, NotBlueprintable)
class UAshfallBreakable : public UInterface
{
	GENERATED_BODY()
};

/**
 * Something a zombie may beat down when it blocks the way to its victim: boarded-up openings and built pieces.
 * The zombie brain knows only this interface, never a concrete class. All calls are server side.
 */
class ASHFALL_API IAshfallBreakable
{
	GENERATED_BODY()

public:
	/** False once there is nothing left to break (the last layer is gone, the piece is down). */
	virtual bool IsBreakable() const = 0;
	/** Where an attacker coming from From should stand to hit it (floor level of From, on From's side). */
	virtual FVector GetBreakStandPoint(const FVector& From) const = 0;
	/** The point of it nearest to From; the attacker must be within reach of it. */
	virtual FVector GetBreakContactPoint(const FVector& From) const = 0;
	/** One blow. The thing decides what happens: loses hit points, a layer, shows the effects, goes. */
	virtual void ApplyStructureDamage(float Amount, AActor* Attacker, const FVector& From) = 0;
};

/**
 * All breakable things of a world, so a zombie does not have to search every actor. Things register on the server
 * when they start and leave when they end.
 */
UCLASS()
class ASHFALL_API UAshfallBreakableRegistry : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static void Add(AActor* Thing);
	static void Remove(AActor* Thing);

	/**
	 * The breakable thing that costs the attacker the smallest detour on the way from From to Goal: only things whose
	 * contact point is within RadiusCm of From (floor distance). Null if there is none.
	 */
	AActor* FindBest(const FVector& From, const FVector& Goal, float RadiusCm) const;

	int32 Num() const { return Things.Num(); }
	const TArray<TWeakObjectPtr<AActor>>& GetThings() const { return Things; }

private:
	TArray<TWeakObjectPtr<AActor>> Things;
};
