#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "AshfallSaveGame.generated.h"

/** Bump when the layout of the save changes in a way an older file cannot be read with. */
namespace AshfallSave
{
	constexpr int32 CurrentVersion = 1;
}

/** One item as it is stored: where it lies, and for equipped pieces which slot holds it. */
USTRUCT()
struct FAshfallSavedItem
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) FSoftObjectPath Item;
	UPROPERTY(SaveGame) int32 Count = 1;
	/** Firearms: rounds in the magazine. */
	UPROPERTY(SaveGame) int32 Loaded = 0;
	UPROPERTY(SaveGame) FIntPoint Cell = FIntPoint(0, 0);
	UPROPERTY(SaveGame) bool bRotated = false;
	/** -1 = in the grid, otherwise the EAshfallEquipSlot that holds it. */
	UPROPERTY(SaveGame) int32 EquipSlot = -1;
};

/** Everything about one player that outlives a session. Keyed by the player's id in the save. */
USTRUCT()
struct FAshfallPlayerProfile
{
	GENERATED_BODY()

	/** For readable logs only. */
	UPROPERTY(SaveGame) FString Name;
	/** False: the player was dead when it was saved. They come back at a start without gear (the bag is in the world). */
	UPROPERTY(SaveGame) bool bAlive = true;
	UPROPERTY(SaveGame) FVector Location = FVector::ZeroVector;
	UPROPERTY(SaveGame) float Yaw = 0.f;
	UPROPERTY(SaveGame) float Health = 100.f;
	UPROPERTY(SaveGame) float Hunger = 0.f;
	UPROPERTY(SaveGame) float Thirst = 0.f;
	UPROPERTY(SaveGame) float Stamina = 100.f;
	UPROPERTY(SaveGame) TArray<FAshfallSavedItem> Items;
};

/** The save slot: data only. Written and read by UAshfallSaveSubsystem (host only). */
UCLASS()
class ASHFALL_API UAshfallSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY(SaveGame) int32 Version = AshfallSave::CurrentVersion;
	UPROPERTY(SaveGame) FDateTime SavedAt;
	/** The level the save was made in; a save of another level is not applied. */
	UPROPERTY(SaveGame) FString MapName;
	/** Player key (see UAshfallSaveSubsystem::GetPlayerKey) -> profile. Players that are away keep theirs. */
	UPROPERTY(SaveGame) TMap<FString, FAshfallPlayerProfile> Profiles;
};
