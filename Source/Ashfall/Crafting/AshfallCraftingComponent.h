#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "AshfallCraftingComponent.generated.h"

class UAshfallRecipe;

enum class EAshfallCraftCheck : uint8
{
	Ok,
	Busy,
	CannotAct,
	NotListed,
	NoStation,
	NoTool,
	NoMaterial
};

/**
 * Makes things from what the player carries. The player asks (Server_Craft), the server checks station, tool and
 * material, works for CraftSeconds and then swaps the material for the result in the bag (what does not fit lies in
 * front of the player). Leaving the station, going down or asking to stop ends the work without a loss: the material
 * is only taken when the work is done. Only the owner learns what is being made (progress bar).
 * Not saved: a craft that was running when the game closed is simply not started.
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallCraftingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshfallCraftingComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** All recipes of the settings that load, in menu order. */
	static void ListRecipes(TArray<const UAshfallRecipe*>& Out);

	/** Can the owner start this recipe now? Also right on the owning client (the menu uses it). */
	EAshfallCraftCheck Check(const UAshfallRecipe* Recipe, bool bIgnoreBusy = false) const;
	static FText Describe(EAshfallCraftCheck Result);

	bool IsCrafting() const { return ActiveRecipe != nullptr; }
	const UAshfallRecipe* GetActiveRecipe() const { return ActiveRecipe; }
	/** 0..1 of the running work, 0 if none. */
	float GetProgress() const;

	/** Is the owner near a built station of this kind (or is no station needed)? */
	bool IsNearStation(const FGameplayTag& Station) const;
	int32 CountCarried(const class UAshfallItemDefinition* Item) const;

	UFUNCTION(Server, Reliable) void Server_Craft(UAshfallRecipe* Recipe);
	UFUNCTION(Server, Reliable) void Server_CancelCraft();

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void Step();
	void Finish();
	void Stop(const FText& Reason);
	double ServerNow() const;

	UPROPERTY(Replicated) TObjectPtr<UAshfallRecipe> ActiveRecipe;
	UPROPERTY(Replicated) double FinishesAt = 0.0;
	UPROPERTY(Replicated) float ActiveSeconds = 0.f;

	FTimerHandle StepTimer;
	float NoiseCountdown = 0.f;
};
