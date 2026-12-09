#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Player/AshfallInteractable.h"
#include "AshfallInteractableTestActor.generated.h"

class UStaticMeshComponent;

/**
 * M2 PLACEHOLDER for M3c (real containers/doors replace it). A cube that flips a replicated bool when used and
 * shows it by colour. Proves: focus trace, Server_Interact validation and OnRep state in 2-player PIE.
 */
UCLASS()
class ASHFALL_API AAshfallInteractableTestActor : public AActor, public IAshfallInteractable
{
	GENERATED_BODY()

public:
	AAshfallInteractableTestActor();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;

	// IAshfallInteractable
	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual bool CanInteract_Implementation(const APawn* Interactor) const override;
	virtual void Interact_Implementation(APawn* Interactor) override;
	virtual FGameplayTag GetInteractionTag_Implementation() const override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Tuning")
	FLinearColor OffColor = FLinearColor(0.25f, 0.25f, 0.3f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Tuning")
	FLinearColor OnColor = FLinearColor(0.9f, 0.55f, 0.1f);

	UPROPERTY(ReplicatedUsing = OnRep_Toggled)
	bool bToggled = false;

	UFUNCTION()
	void OnRep_Toggled();

private:
	void ApplyToggled();

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DynamicMaterial;
};
