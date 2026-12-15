#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Building/AshfallBreakable.h"
#include "Building/AshfallBuildPieceDefinition.h"
#include "Player/AshfallInteractable.h"
#include "AshfallBuildPiece.generated.h"

class AAshfallLootContainer;
class USceneComponent;
class UStaticMeshComponent;

/**
 * One built thing standing in the world. Only its definition is replicated (with the spawn, so late joiners get it);
 * after that it is net dormant and costs nothing. Its collision blocks bodies and bullets and cuts the navmesh.
 *
 * Zombies beat it down when it is in their way: the server counts its hit points, every blow sends a transient multicast
 * (splinters, sound), and the blow that ends it switches it off on every machine and removes it a moment later.
 */
UCLASS()
class ASHFALL_API AAshfallBuildPiece : public AActor, public IAshfallBreakable, public IAshfallInteractable
{
	GENERATED_BODY()

public:
	AAshfallBuildPiece();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnConstruction(const FTransform& Transform) override;

	/** Server only. */
	static AAshfallBuildPiece* Spawn(UWorld* World, UAshfallBuildPieceDefinition* Definition, const FTransform& Transform, float InwardAngleDegrees = 0.f,
		const TArray<AAshfallBuildPiece*>& SupportedBy = TArray<AAshfallBuildPiece*>(), bool bOnGround = true,
		const TArray<int32>& SupportSteps = TArray<int32>());

	/**
	 * Server, loading a save: spawns a piece without looking at its support (the whole set is linked and checked afterwards,
	 * see RestoreSupports and RecheckSupport).
	 */
	static AAshfallBuildPiece* SpawnRestored(UWorld* World, UAshfallBuildPieceDefinition* Definition, const FTransform& Transform, float InwardAngleDegrees, bool bOnGround);
	/** Server, loading a save: the pieces this one rests on, with the overhang step of each joint. */
	void RestoreSupports(const TArray<AAshfallBuildPiece*>& Below, const TArray<int32>& Steps);
	/** Server, loading a save: hit points and door state. */
	void RestoreState(float NewHealth, bool bNewOpen);
	/** True for a piece a player built (or a debug command spawned) during play; false for one that was placed in the level. */
	bool WasBuiltInGame() const { return bBuiltInGame; }
	float GetInwardAngle() const { return InwardAngleDegrees; }
	const TArray<TWeakObjectPtr<AAshfallBuildPiece>>& GetSupportedBy() const { return SupportedBy; }
	const TArray<int32>& GetSupportSteps() const { return SupportSteps; }
	/** The boardable openings this piece made, in the order they were made. */
	const TArray<TWeakObjectPtr<AActor>>& GetOpeningSlots() const { return OpeningSlots; }

	/**
	 * Server: the piece falls now (its support is gone, or a debug command). Debris and sound go out to everybody, the pieces
	 * that rested on it are looked at next.
	 */
	void Collapse();

	/**
	 * Server: a piece stands when it is on the ground itself or rests on a piece that stands. Everything else is going to fall.
	 * Called whenever a piece is gone.
	 */
	static void RecheckSupport(UWorld* World);

	/** Server: the player starts (or, if they are already at it, stops) taking this piece down (the G key). */
	void ToggleDismantle(APawn* Who);
	/** The nearest point of the piece's collision, for reach checks. */
	FVector GetNearestPoint(const FVector& From) const;
	bool IsBeingDismantled() const { return Dismantler != nullptr; }

	// IAshfallInteractable: the prompt only; E does nothing, G dismantles (see AAshfallPlayerController)
	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual bool CanInteract_Implementation(const APawn* Interactor) const override;
	virtual void Interact_Implementation(APawn* Interactor) override;
	virtual FGameplayTag GetInteractionTag_Implementation() const override;

	bool IsDoor() const { return Definition && Definition->bDoor; }
	bool IsOpen() const { return bOpen; }
	/** For the debug commands: what the navigation system sees of this piece. */
	FString DescribeNav() const;
	/** Server: swings a door leaf open or shut. Refused while it swings or when the piece is no door. */
	bool ToggleDoor(APawn* Who);

	/** The chest's content (a piece with bStorage), else null. */
	AAshfallLootContainer* GetStorage() const { return Storage; }
	const FGameplayTag& GetStationTag() const { return Definition ? Definition->StationTag : FGameplayTag::EmptyTag; }
	/** Is a standing piece that is a station of this kind within Radius (cm) of the spot? Used by crafting later. */
	static bool IsStationNear(const UWorld* World, const FGameplayTag& Station, const FVector& Where, float RadiusCm);

	bool IsStanding() const { return !bBroken; }
	int32 GetSupportCount() const { return SupportedBy.Num(); }
	bool IsOnGround() const { return bOnGround; }
	int32 GetOverhangReach() const { return OverhangReach; }

	const UAshfallBuildPieceDefinition* GetDefinition() const { return Definition; }

	// IAshfallBreakable
	virtual bool IsBreakable() const override;
	virtual FVector GetBreakStandPoint(const FVector& From) const override;
	virtual FVector GetBreakContactPoint(const FVector& From) const override;
	virtual void ApplyStructureDamage(float Amount, AActor* Attacker, const FVector& From) override;

	/** Hit points left (server only). */
	float GetHealth() const { return Health; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Mesh;

	/** Set it on a piece placed by hand in a level. */
	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_Definition, Category = "Piece")
	TObjectPtr<UAshfallBuildPieceDefinition> Definition;

	UFUNCTION() void OnRep_Definition();
	/** Transient: one blow, for splinters and sound; bBroke also switches the piece off. */
	UFUNCTION(NetMulticast, Unreliable) void Multicast_Hit(FVector_NetQuantize Point, FVector_NetQuantizeNormal Normal, bool bBroke);
	void ApplyDefinition();
	void SwitchOff();

	float Health = 0.f;
	bool bBroken = false;
	bool bBuiltInGame = false;

	/** Server: the angle (in the piece's space) of the side that faces the inside, where the boards of its openings sit. */
	float InwardAngleDegrees = 0.f;
	/** Server: the boardable openings this piece made; they go with it. */
	TArray<TWeakObjectPtr<AActor>> OpeningSlots;

	// door leaf: bOpen is the state, the swing is a short blend of the mesh around the hinge on every machine
	UPROPERTY(ReplicatedUsing = OnRep_Open) bool bOpen = false;
	UFUNCTION() void OnRep_Open();
	float DoorAlpha = 0.f;   // 0 shut, 1 open
	FTimerHandle DoorTimer;
	double NextDoorToggleAt = 0.0;
	void StartDoorSwing();
	void StepDoorSwing();
	void PoseDoor();
	/** Server: tells the opening slots under this door that a door stands there (or not). */
	void TellSlots(bool bHere);

	/** A chest piece owns a container actor that holds the content. Server spawns it, everybody gets the pointer. */
	UPROPERTY(Replicated) TObjectPtr<AAshfallLootContainer> Storage;
	void MakeStorage();
	/** Server: the chest is gone (fell or broke): its content lies in a bag where it stood, the container is removed. */
	void ReleaseStorage();
	void MakeOpenings();
	void ScheduleCollapse();

	/** Server: the pieces this one is joined to and rests on; a piece with none of them standing and not on the ground falls. */
	TArray<TWeakObjectPtr<AAshfallBuildPiece>> SupportedBy;
	/** Server: for each entry of SupportedBy, how many overhang steps the joint adds (0 = it rests on it, 1 = it only hangs off its side edge). Missing entries count 0. */
	TArray<int32> SupportSteps;
	/** Server: stands on the ground itself (a floor on the terrain, a fence). Pieces placed by hand in a level count as on the ground. */
	bool bOnGround = true;
	/** How many pieces' widths this one hangs out past the last piece that really rests on something (0 = rests itself). Server sets it; replicated so the preview of a client can judge too. */
	UPROPERTY(Replicated) uint8 OverhangReach = 0;
	bool bCollapsePending = false;
	FTimerHandle CollapseTimer;

	// dismantling: the work state is replicated for the prompt only
	UPROPERTY(Replicated) TObjectPtr<APawn> Dismantler;
	UPROPERTY(Replicated) double DismantleEndsAt = 0.0;
	UPROPERTY(Replicated) float DismantleSeconds = 0.f;
	FTimerHandle DismantleTimer;
	FVector DismantleStart = FVector::ZeroVector;
	double NextDismantleBlowAt = 0.0;

	FText DismantleRefusal(const APawn* Who) const;
	void CheckDismantle();
	void StopDismantle(const FText& Reason);
	void ClearDismantle();
	double ServerNow() const;
};
