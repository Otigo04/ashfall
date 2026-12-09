#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "UObject/Interface.h"
#include "AshfallInteractable.generated.h"

class APawn;

UINTERFACE(BlueprintType, MinimalAPI)
class UAshfallInteractable : public UInterface
{
	GENERATED_BODY()
};

/**
 * Anything the player can use with the interact key (doors, containers, switches ...).
 * The local client only uses GetInteractionPrompt for focus feedback. CanInteract and Interact run on the
 * server after the server validated the request (see AAshfallPlayerController::Server_Interact).
 * M2 stub: real items and containers arrive in M3c.
 */
class ASHFALL_API IAshfallInteractable
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	FText GetInteractionPrompt() const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	bool CanInteract(const APawn* Interactor) const;

	/** Server only. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	void Interact(APawn* Interactor);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	FGameplayTag GetInteractionTag() const;
};
