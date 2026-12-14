#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Building/AshfallBuildPieceDefinition.h"
#include "AshfallBuildPiece.generated.h"

class UStaticMeshComponent;

/**
 * One built thing standing in the world. Only its definition is replicated (with the spawn, so late joiners get it);
 * after that it is net dormant and costs nothing. Its collision blocks bodies and bullets and cuts the navmesh.
 */
UCLASS()
class ASHFALL_API AAshfallBuildPiece : public AActor
{
	GENERATED_BODY()

public:
	AAshfallBuildPiece();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnConstruction(const FTransform& Transform) override;

	/** Server only. */
	static AAshfallBuildPiece* Spawn(UWorld* World, UAshfallBuildPieceDefinition* Definition, const FTransform& Transform);

	const UAshfallBuildPieceDefinition* GetDefinition() const { return Definition; }

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UStaticMeshComponent> Mesh;

	/** Set it on a piece placed by hand in a level. */
	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_Definition, Category = "Piece")
	TObjectPtr<UAshfallBuildPieceDefinition> Definition;

	UFUNCTION() void OnRep_Definition();
	void ApplyDefinition();
};
