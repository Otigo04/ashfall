#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Building/AshfallBreakable.h"
#include "Building/AshfallBuildPieceDefinition.h"
#include "AshfallBuildPiece.generated.h"

class UStaticMeshComponent;

/**
 * One built thing standing in the world. Only its definition is replicated (with the spawn, so late joiners get it);
 * after that it is net dormant and costs nothing. Its collision blocks bodies and bullets and cuts the navmesh.
 *
 * Zombies beat it down when it is in their way: the server counts its hit points, every blow sends a transient multicast
 * (splinters, sound), and the blow that ends it switches it off on every machine and removes it a moment later.
 */
UCLASS()
class ASHFALL_API AAshfallBuildPiece : public AActor, public IAshfallBreakable
{
	GENERATED_BODY()

public:
	AAshfallBuildPiece();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnConstruction(const FTransform& Transform) override;

	/** Server only. */
	static AAshfallBuildPiece* Spawn(UWorld* World, UAshfallBuildPieceDefinition* Definition, const FTransform& Transform, float InwardAngleDegrees = 0.f,
		const TArray<AAshfallBuildPiece*>& SupportedBy = TArray<AAshfallBuildPiece*>(), bool bOnGround = true);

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

	bool IsStanding() const { return !bBroken; }
	int32 GetSupportCount() const { return SupportedBy.Num(); }
	bool IsOnGround() const { return bOnGround; }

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

	/** Server: the angle (in the piece's space) of the side that faces the inside, where the boards of its openings sit. */
	float InwardAngleDegrees = 0.f;
	/** Server: the boardable openings this piece made; they go with it. */
	TArray<TWeakObjectPtr<AActor>> OpeningSlots;
	void MakeOpenings();
	void ScheduleCollapse();

	/** Server: the pieces this one is joined to and rests on; a piece with none of them standing and not on the ground falls. */
	TArray<TWeakObjectPtr<AAshfallBuildPiece>> SupportedBy;
	/** Server: stands on the ground itself (a floor on the terrain, a fence). Pieces placed by hand in a level count as on the ground. */
	bool bOnGround = true;
	bool bCollapsePending = false;
	FTimerHandle CollapseTimer;
};
