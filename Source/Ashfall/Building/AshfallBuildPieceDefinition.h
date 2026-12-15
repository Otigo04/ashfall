#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Building/AshfallBreakable.h"
#include "AshfallBuildPieceDefinition.generated.h"

class UAshfallItemDefinition;
class UStaticMesh;

/** How much of one item a piece costs. */
USTRUCT(BlueprintType)
struct FAshfallBuildCost
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cost") TObjectPtr<UAshfallItemDefinition> Item;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cost", meta = (ClampMin = "1")) int32 Count = 1;
};

/** What a socket is. A piece can only attach to an offered socket of the kind it asks for. */
UENUM(BlueprintType)
enum class EAshfallSocketKind : uint8
{
	/** The top edge of a floor: floors and walls join here. */
	FloorEdge,
	/** The top of a wall: roofs and walls above join here. */
	WallTop,
	/** The edge of a roof tile: the next tile joins here. */
	RoofEdge,
	/** The frame of a doorway: the door leaf joins here. */
	DoorFrame,
};

/**
 * A place on a piece where another piece joins. Angles are degrees around Z in the piece's own space and point away from
 * the piece's body at that spot. Two sockets mate when they face each other: the new piece's yaw + its attach angle is
 * the offer's world angle + 180.
 */
USTRUCT(BlueprintType)
struct FAshfallBuildSocket
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Socket") EAshfallSocketKind Kind = EAshfallSocketKind::FloorEdge;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Socket") FVector LocationCm = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Socket") float AngleDegrees = 0.f;
};

class UAshfallBarricadeDefinition;

/** A door or window opening in a piece: the piece puts a boardable opening (AAshfallBarricadeSlot) there when it is built. */
USTRUCT(BlueprintType)
struct FAshfallPieceOpening
{
	GENERATED_BODY()

	/** Which boards fit (DA_Barricade_Door / DA_Barricade_Window). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Opening") TObjectPtr<UAshfallBarricadeDefinition> Barricade;
	/** Middle of the underside of the opening, in the piece's space, in the middle of the wall's thickness. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Opening") FVector LocationCm = FVector::ZeroVector;
	/** Width and height of the opening (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Opening") FVector2D SizeCm = FVector2D(130.0, 210.0);
};

/** Everything about one kind of thing a player can build (DA_BuildPiece_*). A new piece is a new data asset. */
UCLASS(BlueprintType)
class ASHFALL_API UAshfallBuildPieceDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece") FText DisplayName;
	/** Its origin is the middle of the underside; it needs simple collision. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece") TObjectPtr<UStaticMesh> Mesh;
	/** Taken from the builder's bag. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece") TArray<FAshfallBuildCost> Cost;
	/** The builder has to carry an item with this tag (bag or hands). Empty = bare hands. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece", meta = (Categories = "Item")) FGameplayTag ToolTag;
	/** Points in mesh space where another piece can join: a new piece moves so that one of its points meets one here. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece") TArray<FVector> SnapPointsCm;
	/** Where other pieces can join this one (modular pieces: floor, wall, ...). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Sockets") TArray<FAshfallBuildSocket> Offers;
	/** Where this piece joins others: its own socket meets an offered one of the same kind. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Sockets") TArray<FAshfallBuildSocket> Attaches;
	/** On: the piece can only be built joined to another one (a wall needs a floor). Off: it may also stand on the ground. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Sockets") bool bMustAttach = false;
	/** Points in mesh space (below the underside) that need solid ground when the piece is not attached. Empty = the snap points. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Sockets") TArray<FVector> GroundPointsCm;
	/** How far the ground may be above or below the underside at those points (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Sockets", meta = (ClampMin = "0")) float GroundToleranceCm = 6.f;
	/** Whether the camera is pushed in by it. Off for low pieces one looks over. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece") bool bBlocksCamera = false;
	/** Seconds the builder needs to take the piece down again (hammer needed, G key). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Dismantle", meta = (ClampMin = "0.1")) float SecondsToDismantle = 3.f;
	/** Share of the cost that comes back, rounded down per item. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Dismantle", meta = (ClampMin = "0", ClampMax = "1")) float RefundFraction = 0.5f;
	/** The worker may not be farther than this from the piece (to its nearest point) and may not drift farther than the second value from where they started (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Dismantle", meta = (ClampMin = "50")) float MaxWorkerDistanceCm = 350.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Dismantle", meta = (ClampMin = "10")) float MaxWorkerDriftCm = 90.f;
	/** Seconds between two blows of the hammer (each is a noise event, Noise.Hammer). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Dismantle", meta = (ClampMin = "0.2")) float SecondsBetweenBlows = 1.2f;
	/** On: the piece is a storage chest. Everybody can open it (one at a time) and it keeps its content for the whole group. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Storage") bool bStorage = false;
	/** Grid of the chest in slots (columns, rows). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Storage", meta = (EditCondition = "bStorage", ClampMin = "1")) FIntPoint StorageGrid = FIntPoint(8, 6);
	/** On: the piece is a door leaf. E swings it open and shut around its hinge; open it lets everybody through and zombies leave it alone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Door") bool bDoor = false;
	/** The hinge, in mesh space (the leaf swings around the vertical line through this point). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Door", meta = (EditCondition = "bDoor")) FVector DoorHingeCm = FVector::ZeroVector;
	/** How far it swings open (degrees, around Z in the piece's space). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Door", meta = (EditCondition = "bDoor", ClampMin = "10", ClampMax = "170")) float DoorOpenAngleDegrees = 100.f;
	/** Seconds the leaf needs to swing; it cannot be used again meanwhile. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Door", meta = (EditCondition = "bDoor", ClampMin = "0.05")) float DoorSwingSeconds = 0.4f;
	/** What this piece is a station for (Station.Workbench ...). Crafting asks for a station near the player. Empty = none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Station", meta = (Categories = "Station")) FGameplayTag StationTag;
	/** The tab of the build menu this piece is listed under. Empty = worked out from what the piece is (see GetMenuCategory). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece") FText MenuCategory;
	/** Boardable doors and windows in the piece. The boards sit on the inner side, the one facing the floor it stands on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Openings") TArray<FAshfallPieceOpening> Openings;
	/** Off: zombies never pick this piece as a target (walls and floors of a house; the boards in the openings still fall). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Durability") bool bBreakableByZombies = true;
	/** Hit points; zombies that find it in their way beat it down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Durability", meta = (ClampMin = "1")) float MaxHealth = 200.f;
	/** Sounds, splinters and where a zombie stands when it hits the piece. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Piece|Durability") FAshfallBreakProfile Break;

	/** The build menu tab: the one set in MenuCategory, otherwise guessed from the piece (door, furniture, roof, wall, floor, defense). */
	FText GetMenuCategory() const
	{
		if (!MenuCategory.IsEmpty())
		{
			return MenuCategory;
		}
		if (bDoor)
		{
			return NSLOCTEXT("Ashfall", "BuildTabDoors", "Doors");
		}
		if (bStorage || StationTag.IsValid())
		{
			return NSLOCTEXT("Ashfall", "BuildTabFurniture", "Furniture");
		}
		if (Attaches.ContainsByPredicate([](const FAshfallBuildSocket& Socket) { return Socket.Kind == EAshfallSocketKind::RoofEdge; }))
		{
			return NSLOCTEXT("Ashfall", "BuildTabRoofs", "Roofs");
		}
		if (bMustAttach || !Openings.IsEmpty())
		{
			return NSLOCTEXT("Ashfall", "BuildTabWalls", "Walls");
		}
		if (!Offers.IsEmpty())
		{
			return NSLOCTEXT("Ashfall", "BuildTabFloors", "Floors");
		}
		return NSLOCTEXT("Ashfall", "BuildTabDefense", "Defense");
	}
};
