#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Save/AshfallSaveable.h"
#include "AshfallSaveProbe.generated.h"

class UAshfallItemDefinition;

/**
 * A do-nothing actor that exists to test IAshfallSaveable: its values have to come back after a save and a load.
 * It is also the smallest example of how an actor opts in (see the interface). Spawn it with Ashfall.DebugProbe.
 */
UCLASS()
class ASHFALL_API AAshfallSaveProbe : public AActor, public IAshfallSaveable
{
	GENERATED_BODY()

public:
	AAshfallSaveProbe();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Probe") int32 Counter = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Probe") FString Note;
	/** An asset reference: has to come back as the same asset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category = "Probe") TObjectPtr<UAshfallItemDefinition> Item;
	/** Not marked SaveGame: must NOT come back. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Probe") int32 NotSaved = 0;

	// IAshfallSaveable
	virtual bool RemoveWhenMissingFromSave() const override { return true; }
	virtual void SaveExtra(FArchive& Ar) override;
	virtual void LoadExtra(FArchive& Ar) override;
	virtual void OnLoadedFromSave() override;

	/** Written by SaveExtra, to test that. */
	float ExtraValue = 0.f;
	bool bLoaded = false;
};
