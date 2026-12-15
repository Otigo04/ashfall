#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Building/AshfallBuildPieceDefinition.h"
#include "AshfallBuildingComponent.generated.h"

class AAshfallBuildPiece;
class AStaticMeshActor;
class UMaterialInstanceDynamic;

/** Why a piece cannot be built where it is wanted. */
UENUM()
enum class EAshfallBuildCheck : uint8
{
	Ok,
	NotAllowed,
	NoTool,
	NoMaterial,
	TooFar,
	NoFloor,
	Blocked,
	NoSight,
	NoSupport,
	Overhang,
};

/**
 * Building for one player. On the owning machine: build mode with a preview that follows the view. On the server:
 * Server_Place checks everything again with the same rules, takes the material and puts the piece into the world.
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallBuildingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshfallBuildingComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// ---- Build mode (owning player only) ----
	bool IsBuilding() const { return bBuilding; }
	void ToggleBuildMode() { bBuilding ? StopBuildMode() : StartBuildMode(); }
	void StartBuildMode();
	void StopBuildMode();
	void Rotate();
	void NextPiece();
	/** Everything that can be built, in the order of the settings (the build menu lists these; SelectPiece takes the index). */
	static void ListPieces(TArray<const UAshfallBuildPieceDefinition*>& Out);
	int32 GetSelectedIndex() const { return Selected; }
	/** Asks the server to build what the preview shows. */
	void RequestPlace();

	const UAshfallBuildPieceDefinition* GetSelected() const;
	void SelectPiece(int32 Index) { Selected = Index; }
	/** Where the piece would stand if the player aimed at Wanted: pulled onto a socket or snap point near it. */
	FTransform SnapToNeighbours(const UAshfallBuildPieceDefinition& Piece, const FTransform& Wanted) const;
	/** What the preview says right now. */
	EAshfallBuildCheck GetPreviewCheck() const { return PreviewCheck; }
	/** Where the preview stands and what it says, for logs. */
	FString DescribePreview() const;
	/** How many of this item the owner carries in the bag. Valid for the owner and on the server. */
	int32 CountCarried(const UAshfallItemDefinition* Item) const;
	bool CarriesTool(const UAshfallBuildPieceDefinition& Piece) const;
	static FText Describe(EAshfallBuildCheck Check);

	// ---- Server ----
	UFUNCTION(Server, Reliable)
	void Server_Place(UAshfallBuildPieceDefinition* Piece, FVector_NetQuantize10 Location, float Yaw);

	/** May the owner build Piece at this place right now? LagCm widens the reach on the server. */
	EAshfallBuildCheck Check(const UAshfallBuildPieceDefinition* Piece, const FTransform& Where, float LagCm = 0.f) const;

private:
	bool bBuilding = false;
	int32 Selected = 0;
	/** Turn added with the rotate key to "across the view". */
	float ExtraYaw = 0.f;
	FTransform Preview;
	EAshfallBuildCheck PreviewCheck = EAshfallBuildCheck::NotAllowed;
	double LastBuildTime = -1000.0;

	/** Exists only on the owning machine. */
	UPROPERTY(Transient) TObjectPtr<AStaticMeshActor> Ghost;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GhostMaterial;

	bool CanOwnerAct() const;
	void UpdatePreview();
	/** Finds the socket pairing that puts Piece closest to Wanted (planar, within MaxCm). Fills OutSnapped with where and how it then stands. */
	bool FindSocketSnap(const UAshfallBuildPieceDefinition& Piece, const FTransform& Wanted, float MaxCm, FTransform& OutSnapped, float* OutAttachAngle = nullptr,
		FVector* OutSocketAt = nullptr) const;
	/** Every standing piece that Piece, built at Where, is joined to (a roof tile on four walls rests on all four). */
	/** OutSteps (same order as Out): 1 where the joint is only a side edge (roof next to roof), 0 where the piece rests on the partner. */
	void GatherSupports(const UAshfallBuildPieceDefinition& Piece, const FTransform& Where, TArray<AAshfallBuildPiece*>& Out, TArray<FVector>* OutJoints = nullptr, TArray<int32>* OutSteps = nullptr) const;
	/** Solid ground under the middle and under the ground points. */
	/** Solid floor under the piece's middle and its ground points. OutPieces: the built pieces it would rest on; OutTerrain: at least one point rests on something that is not a piece. */
	bool GroundUnder(const UAshfallBuildPieceDefinition& Piece, const FTransform& Where, TArray<AAshfallBuildPiece*>* OutPieces = nullptr, bool* OutTerrain = nullptr) const;
	void ShowGhost();
	void TakeCost(const UAshfallBuildPieceDefinition& Piece);
};
