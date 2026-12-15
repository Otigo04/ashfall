#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Building/AshfallBreakable.h"
#include "Player/AshfallInteractable.h"
#include "AshfallBarricadeSlot.generated.h"

class UAshfallBarricadeDefinition;
class UBoxComponent;
class UStaticMeshComponent;

/** What is being done to a barricade right now. */
UENUM()
enum class EAshfallBarricadeWork : uint8
{
	None,
	BoardingUp,
	TearingDown,
};

/**
 * A door or window opening that can be boarded up, placed by hand in a level. It holds up to MaxLayers layers of boards.
 *
 * Authority: the server runs the work. A player starts it (E boards up, G tears down); the server checks tool, material,
 * distance and life, lets the time run, makes hammer noise, and at the end takes the material (or gives part of it back)
 * and changes LayerCount. The work stops if the worker walks off, is hurt down or presses E again. One worker at a time.
 *
 * Replication: LayerCount with OnRep shows the layers, also to late joiners. Work state (kind, worker, end time) is only
 * for the prompt. The actor is net dormant except while something changes.
 *
 * Zombies: the outer layer has LayerHealth hit points, only the server knows them. A blow that empties them takes the
 * layer away (LayerCount goes down, a new outer layer is whole). Each blow also sends a transient multicast for the
 * splinters and the sound.
 */
UCLASS()
class ASHFALL_API AAshfallBarricadeSlot : public AActor, public IAshfallInteractable, public IAshfallBreakable
{
	GENERATED_BODY()

public:
	/** One mesh component per layer; the definition may use fewer. */
	static constexpr int32 MaxLayers = 3;

	AAshfallBarricadeSlot();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnConstruction(const FTransform& Transform) override;

	const UAshfallBarricadeDefinition* GetDefinition() const { return Definition; }
	int32 GetLayerCount() const { return LayerCount; }
	/** Layers this opening can hold: the definition's number of meshes, at most MaxLayers. */
	int32 GetMaxLayers() const;
	EAshfallBarricadeWork GetWorkKind() const { return WorkKind; }

	/** Server: a door leaf stands in this opening (it takes the aim and the room of the boards). */
	void SetDoorHere(bool bHere);
	bool HasDoor() const { return bDoorHere; }

	/** Server, right after a deferred spawn: which boards fit this opening and how big it is (a wall piece brings its own openings). */
	void InitOpening(UAshfallBarricadeDefinition* InDefinition, const FVector2D& InSizeCm);

	/** Server: the player takes one layer down (the G key). Refused with a notice if it cannot be done. */
	void TearDown(APawn* Worker);

	/** Server: stops the work, if any. */
	void CancelWork(const FText& Reason);

	// IAshfallBreakable
	virtual bool IsBreakable() const override;
	virtual FVector GetBreakStandPoint(const FVector& From) const override;
	virtual FVector GetBreakContactPoint(const FVector& From) const override;
	virtual void ApplyStructureDamage(float Amount, AActor* Attacker, const FVector& From) override;

	/** Hit points left of the outer layer (server only). */
	float GetLayerHealth() const { return LayerHealth; }

	// IAshfallInteractable
	virtual FText GetInteractionPrompt_Implementation() const override;
	virtual bool CanInteract_Implementation(const APawn* Interactor) const override;
	virtual void Interact_Implementation(APawn* Interactor) override;
	virtual FGameplayTag GetInteractionTag_Implementation() const override;

	/** Debug: sets the layers without cost or time (server only). */
	void DebugSetLayers(int32 NewCount);
	/** Server, loading a save: boards and the hit points of the outer one. */
	void RestoreLayers(int32 NewCount, float NewLayerHealth);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<USceneComponent> Root;
	/** Only answers the interact trace, so that an open opening can be aimed at. */
	UPROPERTY(VisibleAnywhere, Category = "Components") TObjectPtr<UBoxComponent> AimBox;
	UPROPERTY(VisibleAnywhere, Category = "Components") TArray<TObjectPtr<UStaticMeshComponent>> Boards;

	/** How this opening is boarded up. Set it on the instance in the level. */
	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_Setup, Category = "Barricade") TObjectPtr<UAshfallBarricadeDefinition> Definition;

	/** Width and height of the opening (cm); the slot origin is the middle of its underside. Sizes the aim box. */
	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_Setup, Category = "Barricade", meta = (ClampMin = "10")) FVector2D OpeningSizeCm = FVector2D(100.0, 210.0);

	/** How far the aim box reaches to each side of the opening plane (cm). */
	UPROPERTY(EditAnywhere, Category = "Barricade", meta = (ClampMin = "5")) float AimDepthCm = 40.f;

	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_LayerCount, Category = "Barricade", meta = (ClampMin = "0", ClampMax = "3"))
	int32 LayerCount = 0;

	UPROPERTY(Replicated) EAshfallBarricadeWork WorkKind = EAshfallBarricadeWork::None;
	UPROPERTY(Replicated) TObjectPtr<APawn> Worker;
	/** GameState server time at which the work is done, and how long it takes in all (for the percentage). */
	UPROPERTY(Replicated) double WorkEndsAt = 0.0;
	UPROPERTY(Replicated) float WorkSeconds = 0.f;

	UPROPERTY(ReplicatedUsing = OnRep_Door) bool bDoorHere = false;
	UFUNCTION() void OnRep_Door();
	UFUNCTION() void OnRep_LayerCount();
	UFUNCTION() void OnRep_Setup();

	/** Transient: one blow on the boards, for splinters and sound on every machine. */
	UFUNCTION(NetMulticast, Unreliable) void Multicast_Hit(FVector_NetQuantize Point, FVector_NetQuantizeNormal Normal, bool bBroke);

	// server only
	float LayerHealth = 0.f;
	FTimerHandle WorkTimer;
	FVector WorkStartLocation = FVector::ZeroVector;
	double NextBlowAt = 0.0;

	void ApplyDefinition();
	void ShowLayers();
	void SetLayerCount(int32 NewCount);
	/** Why Worker cannot start Kind now, or empty if it can. */
	FText RefuseReason(const APawn* Who, EAshfallBarricadeWork Kind) const;
	void BeginWork(APawn* Who, EAshfallBarricadeWork Kind);
	void CheckWork();
	void FinishWork();
	void ClearWork();
	double ServerNow() const;
	float WorkProgress() const;
	/** The pawn of the first local player on this machine, for prompts only. */
	const APawn* LocalViewer() const;
};
