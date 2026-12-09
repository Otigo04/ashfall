#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "AshfallBodyLanguageInterface.generated.h"

/** What the free (left) hand says. */
UENUM(BlueprintType)
enum class EAshfallGesture : uint8
{
	None,
	Point,     // "over there"
	Advance,   // waving forward
	Halt,      // raised hand
	Talk       // small hand movements while chatting
};

/** Pose additions on top of locomotion and weapon handling, read by the animation. */
USTRUCT(BlueprintType)
struct FAshfallBodyLanguage
{
	GENERATED_BODY()

	/** Head turn relative to the body, degrees, positive = right. */
	UPROPERTY(BlueprintReadOnly, Category = "Body Language") float HeadYaw = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Body Language") float HeadPitch = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Body Language") EAshfallGesture Gesture = EAshfallGesture::None;
	UPROPERTY(BlueprintReadOnly, Category = "Body Language") float GestureWeight = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Body Language") float GestureTime = 0.f;
	/** Direction of the gesture relative to the body, degrees. */
	UPROPERTY(BlueprintReadOnly, Category = "Body Language") float GestureYaw = 0.f;
};

UINTERFACE(BlueprintType)
class ASHFALL_API UAshfallBodyLanguageInterface : public UInterface
{
	GENERATED_BODY()
};

class ASHFALL_API IAshfallBodyLanguageInterface
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Body Language") FAshfallBodyLanguage GetBodyLanguage() const;
};
