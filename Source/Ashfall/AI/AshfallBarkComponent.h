#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AshfallBarkComponent.generated.h"

class USoundBase;

UENUM(BlueprintType)
enum class EAshfallBark : uint8
{
	Spotted, HeardNoise, CheckingNoise, Nothing, Reload, Hit, Retreat, Flank, Covering, Push, Lost, Search,
	ManDown, Pinned, TargetDown, Chat, ChatReply, StaySharp, ShotAt
};

/** What can be said on one occasion. Voices are optional; without them only the subtitle is shown. */
USTRUCT(BlueprintType)
struct FAshfallBarkSet
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bark") EAshfallBark Type = EAshfallBark::Spotted;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bark") TArray<FString> Lines;
	/** Same order as Lines, if recordings exist. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bark") TArray<TObjectPtr<USoundBase>> Voices;
	/** The same kind of remark is not repeated within this time. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bark") float Cooldown = 6.f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FAshfallOnBark, EAshfallBark, Type, const FString&, Line);

/** Short spoken remarks of a character. Cosmetic: tells the player what the AI is up to. */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallBarkComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshfallBarkComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bark") TArray<FAshfallBarkSet> Sets;
	/** Shortest time between two remarks of this character. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bark") float MinGap = 1.4f;
	UPROPERTY(BlueprintAssignable, Category = "Bark") FAshfallOnBark OnBark;

	/** False if it kept quiet (cooldown, or nothing to say). */
	UFUNCTION(BlueprintCallable, Category = "Bark") bool Say(EAshfallBark Type);
	UFUNCTION(BlueprintCallable, Category = "Bark") void Silence() { Line.Reset(); }
	UFUNCTION(BlueprintPure, Category = "Bark") const FString& GetLine() const { return Line; }
	float GetLineAge() const;

private:
	FString Line;
	float SaidAt = -1000.f;
	TMap<EAshfallBark, float> LastSaid;
};
