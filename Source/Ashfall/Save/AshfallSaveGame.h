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

/** A built piece. Pieces placed in a level are told apart by their name (LevelName); the others are spawned again. */
USTRUCT()
struct FAshfallSavedPiece
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) FSoftObjectPath Definition;
	/** Not None: this piece was placed in the level and is still standing; the rest of the entry is its state. */
	UPROPERTY(SaveGame) FName LevelName = NAME_None;
	UPROPERTY(SaveGame) FTransform Transform;
	UPROPERTY(SaveGame) float InwardAngle = 0.f;
	UPROPERTY(SaveGame) bool bOnGround = true;
	UPROPERTY(SaveGame) float Health = 0.f;
	UPROPERTY(SaveGame) bool bOpen = false;
	/** Indices into the list of pieces, and the overhang step of each joint. */
	UPROPERTY(SaveGame) TArray<int32> Supports;
	UPROPERTY(SaveGame) TArray<int32> SupportSteps;
	/** Content of the chest of a storage piece. */
	UPROPERTY(SaveGame) TArray<FAshfallSavedItem> StorageItems;
};

/** Boards in an opening: of a piece (PieceIndex, OpeningIndex) or of a slot placed in the level (LevelName). */
USTRUCT()
struct FAshfallSavedSlot
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) int32 PieceIndex = -1;
	UPROPERTY(SaveGame) int32 OpeningIndex = 0;
	UPROPERTY(SaveGame) FName LevelName = NAME_None;
	UPROPERTY(SaveGame) int32 Layers = 0;
	UPROPERTY(SaveGame) float LayerHealth = 0.f;
};

/** A crate of the level (by name) or a death bag (spawned again). Items keep their cell in the grid. */
USTRUCT()
struct FAshfallSavedContainer
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) FName LevelName = NAME_None;
	UPROPERTY(SaveGame) bool bDeathBag = false;
	UPROPERTY(SaveGame) FTransform Transform;
	UPROPERTY(SaveGame) TArray<FAshfallSavedItem> Items;
};

/** An item lying on the ground: one of the level that is still there (by name) or one that was dropped. */
USTRUCT()
struct FAshfallSavedPickup
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) FName LevelName = NAME_None;
	UPROPERTY(SaveGame) FTransform Transform;
	UPROPERTY(SaveGame) FAshfallSavedItem Item;
};

/** A zombie population of the level (by name): did it roll already, and which places are still planned. */
USTRUCT()
struct FAshfallSavedPopulation
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) FName LevelName = NAME_None;
	UPROPERTY(SaveGame) TArray<FVector> Floors;
	UPROPERTY(SaveGame) TArray<int32> MixIndices;
};

/** A zombie that is alive; it stands up again where it was. */
USTRUCT()
struct FAshfallSavedZombie
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) FSoftObjectPath Definition;
	UPROPERTY(SaveGame) FVector Floor = FVector::ZeroVector;
	UPROPERTY(SaveGame) float Yaw = 0.f;
	UPROPERTY(SaveGame) float Health = 0.f;
};

/** A human enemy of the level (by name) that is alive. The ones missing from the save are gone. */
USTRUCT()
struct FAshfallSavedEnemy
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) FName LevelName = NAME_None;
	UPROPERTY(SaveGame) FVector Location = FVector::ZeroVector;
	UPROPERTY(SaveGame) float Yaw = 0.f;
	UPROPERTY(SaveGame) float Health = 0.f;
};

/** An actor that implements IAshfallSaveable: its class, place and the bytes of its SaveGame properties. */
USTRUCT()
struct FAshfallSavedActor
{
	GENERATED_BODY()

	UPROPERTY(SaveGame) FSoftClassPath Class;
	/** Not None: placed in the level (found again by name); None: spawned during play. */
	UPROPERTY(SaveGame) FName LevelName = NAME_None;
	UPROPERTY(SaveGame) FTransform Transform;
	UPROPERTY(SaveGame) TArray<uint8> Data;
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

	/** False for a save that holds players only. */
	UPROPERTY(SaveGame) bool bHasWorld = false;
	UPROPERTY(SaveGame) TArray<FAshfallSavedPiece> Pieces;
	UPROPERTY(SaveGame) TArray<FAshfallSavedSlot> Slots;
	UPROPERTY(SaveGame) TArray<FAshfallSavedContainer> Containers;
	UPROPERTY(SaveGame) TArray<FAshfallSavedPickup> Pickups;

	UPROPERTY(SaveGame) TArray<FAshfallSavedPopulation> Populations;
	UPROPERTY(SaveGame) TArray<FAshfallSavedZombie> Zombies;
	UPROPERTY(SaveGame) TArray<FAshfallSavedEnemy> Enemies;
	/** Actors that implement IAshfallSaveable. bHasActors tells a save that knew this section from an older one. */
	UPROPERTY(SaveGame) bool bHasActors = false;
	UPROPERTY(SaveGame) TArray<FAshfallSavedActor> Actors;
	UPROPERTY(SaveGame) float TimeOfDayHours = 14.f;
	/** Gameplay tag name, empty = leave the weather as it starts. */
	UPROPERTY(SaveGame) FName Weather = NAME_None;
	UPROPERTY(SaveGame) int32 QuestStage = 0;
};
