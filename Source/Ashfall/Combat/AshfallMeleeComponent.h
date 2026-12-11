#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AshfallMeleeComponent.generated.h"

class ACharacter;
class UAshfallInventoryComponent;
class UAshfallItemDefinition;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FAshfallOnMeleeHit, AActor*, Victim, bool, bKilled, const FHitResult&, Hit);

/**
 * Melee weapon of a player, server authoritative. The weapon is the item in the Primary slot whose definition has
 * Melee.bEnabled. The owning client presses the button (Server_Swing), the server checks life, slot, no firearm drawn,
 * the swing pause and stamina, takes the stamina, reports the noise and, after the wind-up, sweeps a sphere in front of
 * the chest. The first thing it touches takes the damage (same path as bullets: friendly fire and head factor apply),
 * gets pushed away and, if it implements IAshfallStaggerInterface, staggered.
 *
 * Everybody sees the held weapon (replicated HeldItem) and the swing (Multicast_Swing, cosmetic only). The tick only
 * runs during a swing. Weapon values live in FAshfallMeleeStats of the item.
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallMeleeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshfallMeleeComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

	/** Local player: swing (called by the controller when no firearm is drawn). */
	void PressSwing();
	/** Server: the player died. */
	void CancelSwing();
	/** True when the Primary slot holds a melee weapon (owner and server know the equipment). */
	bool HasMeleeWeapon() const;

	UFUNCTION(Server, Reliable) void Server_Swing();
	UFUNCTION(NetMulticast, Unreliable) void Multicast_Swing(float WindupSeconds, float RecoverSeconds);

	/** Server: fires when a swing hit something that can be hurt. */
	UPROPERTY(BlueprintAssignable, Category = "Combat") FAshfallOnMeleeHit OnMeleeHit;

	// ---- Where the weapon sits in the right hand (same convention as UAshfallWeaponDefinition: the weapon's forward and up in hand bone space).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Hold") FName HandBone = TEXT("hand_r");
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Hold") FVector HoldLocation = FVector(-7.f, 2.f, 0.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Hold") FVector HoldForward = FVector(-1.f, 0.f, 0.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Hold") FVector HoldUp = FVector(0.f, 0.f, 1.f);
	/** Placeholder swing until real animations exist: degrees the weapon is raised at the start and swung down by at the hit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Hold") float SwingRaiseDegrees = 55.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Hold") float SwingDownDegrees = 65.f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	bool CanAct() const;
	UAshfallInventoryComponent* Bag() const;
	/** The melee item in the Primary slot, or null. */
	const UAshfallItemDefinition* EquippedMelee() const;
	void ServerResolveHit();
	void ServerRefreshHeld();
	void ApplyHeldVisuals();
	bool IsOwnerLocal() const;
	void StartSwingVisual(float WindupSeconds, float RecoverSeconds);

	UFUNCTION() void HandleBagChanged();
	UFUNCTION() void OnRep_HeldItem();

	/** What the player holds in the Primary slot (for everybody to draw); null if it is no melee weapon. */
	UPROPERTY(ReplicatedUsing = OnRep_HeldItem) TObjectPtr<UAshfallItemDefinition> HeldItem = nullptr;

	UPROPERTY(Transient) TObjectPtr<ACharacter> Character;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> HeldMesh;

	// server
	double NextSwingTime = 0.0;
	FTimerHandle HitTimer;
	// owner machine: do not flood the server with presses
	double LocalNextSwingTime = 0.0;
	// swing visual (every machine)
	float SwingClock = -1.f;
	float SwingWindup = 0.f;
	float SwingRecover = 0.f;
};
