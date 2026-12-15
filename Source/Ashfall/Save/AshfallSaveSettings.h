#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "AshfallSaveSettings.generated.h"

/** Rules of saving (Project Settings > Game > Ashfall Save). The host's values count. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Ashfall Save"))
class ASHFALL_API UAshfallSaveSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UAshfallSaveSettings* Get() { return GetDefault<UAshfallSaveSettings>(); }
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** There is one save per host. */
	UPROPERTY(Config, EditAnywhere, Category = "Save")
	FString SlotName = TEXT("Ashfall_Main");

	/** The host saves by itself this often (minutes of play). 0 = never. */
	UPROPERTY(Config, EditAnywhere, Category = "Save", meta = (ClampMin = "0"))
	float AutosaveMinutes = 5.f;

	/** When the whole group is dead the run starts over: the save is deleted too (hardcore). Off: the run restarts from the last save. */
	UPROPERTY(Config, EditAnywhere, Category = "Save")
	bool bDeleteSaveOnGroupWipe = true;

	/** Players of a non-Steam session (NULL subsystem) get no stable id from the engine; they are told apart by their guest name (Survivor1, Survivor2 ... in join order). */
	UPROPERTY(Config, EditAnywhere, Category = "Save")
	bool bKeyGuestsByName = true;
};
