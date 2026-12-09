#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/AshfallHealthComponent.h"
#include "InputCoreTypes.h"
#include "Inventory/AshfallInventoryComponent.h"
#include "AshfallInteractionComponent.generated.h"

class AAshfallItemPickup;
class UAnimMontage;
class UAnimSequence;
class UAshfallInventoryWidget;
class UAshfallPromptWidget;
class UInputAction;
class UInputMappingContext;

/** Where an item is: a grid entry (Id) or a weapon slot. */
struct FAshfallItemRef
{
	TWeakObjectPtr<UAshfallInventoryComponent> Container;
	int32 Id = 0;
	int32 Slot = INDEX_NONE;

	bool IsValid() const { return Container.IsValid() && (Id != 0 || Slot != INDEX_NONE); }
	FAshfallItemStack Get() const;
};

/**
 * The player's hands: F picks up or searches what is in front, Tab opens the inventory with the floor around.
 * Owns the move rules between backpack, weapon slots, bodies and the ground, and kneels the character down while
 * the inventory is open. The widget only displays and sends requests here.
 */
UCLASS(ClassGroup = (Ashfall), meta = (BlueprintSpawnableComponent))
class ASHFALL_API UAshfallInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAshfallInteractionComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Input") FKey InteractKey = EKeys::F;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Input") FKey InventoryKey = EKeys::Tab;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Input") FKey GamepadInteractKey = EKeys::Gamepad_FaceButton_Right;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Input") FKey GamepadInventoryKey = EKeys::Gamepad_Special_Right;
	/** How far away F still works. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction") float Reach = 220.f;
	/** Items this close show up in the ground grid. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction") float VicinityRadius = 260.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction") FIntPoint GroundGrid = FIntPoint(6, 10);
	/** Legs and hips of the kneeling pose; torso and hands are posed in code on top. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Animation") TObjectPtr<UAnimSequence> KneelAnim;
	/** Standing pose the kneel blends from. Default: the relaxed idle of the first weapon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Animation") TObjectPtr<UAnimSequence> StandAnim;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Animation", meta = (ClampMin = "0.05")) float KneelTime = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Animation") TObjectPtr<UAnimMontage> PickUpMontage;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction") bool bCloseWhenHurt = true;

	/** F. */
	UFUNCTION(BlueprintCallable, Category = "Interaction") void Interact();
	UFUNCTION(BlueprintCallable, Category = "Interaction") void ToggleInventory();
	/** LootSource: component implementing IAshfallLootSourceInterface, or null for the ground. */
	UFUNCTION(BlueprintCallable, Category = "Interaction") void Open(UActorComponent* LootSource);
	UFUNCTION(BlueprintCallable, Category = "Interaction") void Close();
	UFUNCTION(BlueprintPure, Category = "Interaction") bool IsOpen() const { return bOpen; }

	UAshfallInventoryComponent* GetBackpack() const { return Backpack; }
	/** The grid on the left: the searched body, or the ground. */
	UAshfallInventoryComponent* GetOtherSide() const;
	bool IsSearching() const { return LootContainer.IsValid(); }
	FText GetOtherSideName() const;
	UAshfallInventoryWidget* GetWidget() const { return Widget; }

	// ---- moves; each returns false and changes nothing if it is not possible
	bool MoveToCell(const FAshfallItemRef& From, UAshfallInventoryComponent* To, const FIntPoint& Cell, bool bRotated);
	bool MoveToSlot(const FAshfallItemRef& From, int32 Slot);
	/** To the other side; a weapon goes into a free slot first. */
	bool QuickMove(const FAshfallItemRef& From);
	bool DropToGround(const FAshfallItemRef& From);
	/** Medical items heal, a weapon is put into a slot. */
	bool Use(const FAshfallItemRef& From);
	bool Rotate(const FAshfallItemRef& From);

	// ---- what F would do right now (for the prompt)
	AActor* GetFocus() const { return Focus.Get(); }
	FVector GetFocusLocation() const { return FocusLocation; }
	FText GetFocusText() const;
	FText GetNotice() const { return NoticeTime > 0.f ? Notice : FText::GetEmpty(); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void SetupInput();
	void FindFocus();
	void PickUp(AAshfallItemPickup* Pickup);
	void Take(TWeakObjectPtr<AAshfallItemPickup> Pickup);
	void FillGround();
	/** Spawns, updates and removes pickups so the world matches the ground grid. */
	void SyncGround();
	bool Insert(const FAshfallItemStack& Stack, UAshfallInventoryComponent* To);
	bool Remove(const FAshfallItemRef& From, FAshfallItemStack& Out);
	void PutBack(const FAshfallItemRef& From, const FAshfallItemStack& Stack);
	int32 FreeSlot() const;
	void StowWeapon();
	void StartKneel();
	void TickKneel(float DeltaTime);
	void EndKneel();
	void DrawWeapon(float Delay);
	void ShowNotice(const FText& Text);
	void Sound(const UAshfallItemDefinition* Item) const;
	class UAshfallWeaponComponent* Weapons() const;
	UFUNCTION() void HandleDamaged(const FAshfallDamageInfo& Info);

	UPROPERTY(Transient) TObjectPtr<UAshfallInventoryComponent> Backpack;
	UPROPERTY(Transient) TObjectPtr<UAshfallInventoryComponent> Ground;
	UPROPERTY(Transient) TObjectPtr<UAshfallInventoryWidget> Widget;
	UPROPERTY(Transient) TObjectPtr<UAshfallPromptWidget> Prompt;
	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> Context;
	UPROPERTY(Transient) TObjectPtr<UInputAction> InteractAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> InventoryAction;

	TWeakObjectPtr<UAshfallInventoryComponent> LootContainer;
	TWeakObjectPtr<UActorComponent> LootSource;
	TArray<TWeakObjectPtr<AAshfallItemPickup>> Shown;
	TWeakObjectPtr<AActor> Focus;
	FVector FocusLocation = FVector::ZeroVector;
	TWeakObjectPtr<UActorComponent> FocusLoot;
	FText Notice;
	float NoticeTime = 0.f;
	float FocusTimer = 0.f;
	float BusyTime = 0.f;       // picking something up
	float DrawTimer = -1.f;
	int32 StowedSlot = INDEX_NONE;
	UPROPERTY(Transient) TSubclassOf<UAnimInstance> SavedAnimClass;
	float Kneel = 0.f;
	bool bKneeling = false;
	bool bOpen = false;
	bool bInputReady = false;
	bool bMoveLocked = false;
};
