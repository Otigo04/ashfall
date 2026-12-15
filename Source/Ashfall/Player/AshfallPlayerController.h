#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "AshfallPlayerController.generated.h"

class AAshfallCharacter;
class UInputAction;
class UInputMappingContext;
class UUserWidget;
class AAshfallLootContainer;
class UAshfallInventoryScreen;
class UAshfallBuildMenu;
class UAshfallCraftMenu;
class UAshfallAimPromptWidget;
class UAshfallCombatHudWidget;
class UAshfallFirearmComponent;
class UAshfallBuildingComponent;
class AAshfallBarricadeSlot;
class AAshfallBuildPiece;
struct FInputActionValue;

/**
 * Owning client + server. Input handling, UI root, World Partition streaming source, and the server RPC entry
 * point for actions that go through the controller. Input actions and the mapping context are plain properties
 * (assigned in BP_AshfallPlayerController), no asset paths in code.
 */
UCLASS()
class ASHFALL_API AAshfallPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AAshfallPlayerController();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Server RPC: use the thing the player has in focus. The server checks everything again. */
	UFUNCTION(Server, Reliable)
	void Server_Interact(AActor* Target);

	/** Server RPC: the player holds the interact key on a downed team mate. The server counts the time and checks everything. */
	UFUNCTION(Server, Reliable)
	void Server_BeginRevive(AAshfallCharacter* Target);
	/** Server RPC: the player let go of the key (or looked away). */
	UFUNCTION(Server, Reliable)
	void Server_EndRevive(AAshfallCharacter* Target);

	/** Server RPC: the player presses the tear down key on a boarded up opening. The server checks everything again. */
	UFUNCTION(Server, Reliable)
	void Server_TearDownBarricade(AAshfallBarricadeSlot* Slot);

	/** G on a built piece: starts or stops taking it down (the server checks hammer, distance and life). */
	UFUNCTION(Server, Reliable)
	void Server_DismantlePiece(AAshfallBuildPiece* Piece);

	/** Tab. Opens the inventory screen (local player only) or closes it. */
	void ToggleInventory();
	/** Closes the screen; a container that was open is released on the server. */
	void CloseInventory();
	/** Server tells the owner: you now have this container; open the screen with the loot panel. */
	UFUNCTION(Client, Reliable)
	void Client_OpenLoot(AAshfallLootContainer* Container);
	/** Server tells the owner: the container was taken away (walked off, died); close the panel. */
	UFUNCTION(Client, Reliable)
	void Client_CloseLoot();
	/** The owner closed the loot panel: the container is free for others again. */
	UFUNCTION(Server, Reliable)
	void Server_ReleaseLoot(AAshfallLootContainer* Container);
	/** Server tells the owner: close the inventory screen (the player died). */
	UFUNCTION(Client, Reliable)
	void Client_CloseInventoryScreen();
	bool IsInventoryOpen() const { return InventoryScreen != nullptr; }

	/** The build menu (B). Picking a piece closes it and starts build mode with that piece. */
	bool IsBuildMenuOpen() const { return BuildMenu != nullptr; }
	/** Server tells the owner to open the crafting menu of a station (the player used a workbench). */
	UFUNCTION(Client, Reliable)
	void Client_OpenCrafting(FGameplayTag Station);
	void OpenCraftMenu(const FGameplayTag& Station);
	void CloseCraftMenu();
	bool IsCraftMenuOpen() const { return CraftMenu != nullptr; }
	void OpenBuildMenu();
	void CloseBuildMenu();
	void ChooseBuildPiece(int32 Index);
	/** For debug commands. */
	UAshfallBuildingComponent* GetBuildingForDebug() const { return GetBuilding(); }

	/** Server tells the owner a short message ("Bag full"); shown under the crosshair for NoticeSeconds. */
	UFUNCTION(Client, Reliable)
	void Client_ShowNotice(const FText& Text);
	/** Server side helper: sends the notice to the player who controls ForActor (no-op for AI or no controller). */
	static void SendNotice(const AActor* ForActor, const FText& Text);
	/** The message to show right now, empty once it has expired. */
	FText GetNotice() const;

protected:
	virtual void SetupInputComponent() override;
	virtual void OnUnPossess() override;
	virtual void AcknowledgePossession(APawn* P) override;

	/** Adds DefaultMappingContext to the local player's subsystem (local only, safe to call repeatedly). */
	void ApplyMappingContext(const TCHAR* Reason);

	// ---- Input assets (BP_AshfallPlayerController) ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Input")
	int32 MappingContextPriority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Input")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Input")
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Input")
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Input")
	TObjectPtr<UInputAction> SprintAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Input")
	TObjectPtr<UInputAction> InteractAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Input")
	TObjectPtr<UInputAction> FlashlightAction;

	/** Scales mouse/stick look input. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Input", meta = (ClampMin = "0"))
	float LookSensitivity = 1.f;

	// ---- UI root (stub) ----
	/** Created for the local player only. Widgets show state, they never contain gameplay logic. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|UI")
	TSubclassOf<UUserWidget> HUDWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> HUDWidget;

	// ---- Tuning: server validation of Server_Interact ----
	/** How long a notice from Client_ShowNotice stays on screen. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|UI", meta = (ClampMin = "0"))
	float NoticeSeconds = 2.5f;

	/** Extra distance (cm) on top of the character's InteractionMaxDistance for network lag. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ashfall|Interaction", meta = (ClampMin = "0"))
	float InteractionLagToleranceCm = 50.f;

public:
	/** Test helpers for the console (also on a client): use or move an item of your own inventory. */
	UFUNCTION(Exec) void AshfallInvUse(int32 ItemId);
	UFUNCTION(Exec) void AshfallInvMove(int32 ItemId, int32 CellX, int32 CellY, int32 Rotated);
	/** Slot: 0 Back, 1 Pistol, 2 Primary, 3 Secondary. */
	UFUNCTION(Exec) void AshfallInvEquip(int32 ItemId, int32 Slot);
	UFUNCTION(Exec) void AshfallInvUnequip(int32 Slot);
	UFUNCTION(Exec) void AshfallInvDrop(int32 ItemId, int32 Count);

private:
	void OnMove(const FInputActionValue& Value);
	void OnLook(const FInputActionValue& Value);
	void OnJumpStarted();
	void OnJumpCompleted();
	void OnSprintStarted();
	void OnSprintCompleted();
	void OnInteract();
	void OnInteractReleased();
	/** Enter on the game over screen: the host starts the run again. */
	void OnRestartPressed();
	/** The downed team mate a revive was started on (local); cleared when the key goes up. */
	TWeakObjectPtr<AAshfallCharacter> ReviveTarget;
	void OnFlashlight();
	/** Drawn weapon of the local character, or null. */
	UAshfallFirearmComponent* GetFirearm() const;
	void OnFirePressed();
	void OnFireReleased();
	void OnAimPressed();
	void OnAimReleased();
	void OnReloadPressed();
	void OnWieldPistol();
	void OnWieldBack();
	void OnHolster();
	/** B: opens the build menu (and closes it again). While build mode is on, the mouse buttons and R belong to building; the right mouse button leaves it. */
	void OnBuildPressed();
	/** F5: the host writes the save. */
	void OnQuickSave();
	/** G: takes one layer of boards off the opening in focus. */
	void OnTearDownPressed();
	/** Building component of the local character, or null. */
	UAshfallBuildingComponent* GetBuilding() const;
	/** The building component if build mode is on, else null. */
	UAshfallBuildingComponent* GetActiveBuilding() const;
	void StopBuilding();

	AAshfallCharacter* GetAshfallCharacter() const;

	/** Opens the screen without a container (Tab) and returns it, or null if that is not possible right now. */
	UAshfallInventoryScreen* OpenInventoryScreen();

	UPROPERTY(Transient) TObjectPtr<UAshfallInventoryScreen> InventoryScreen;
	UPROPERTY(Transient) TObjectPtr<UAshfallBuildMenu> BuildMenu;
	UPROPERTY(Transient) TObjectPtr<UAshfallCraftMenu> CraftMenu;
	TWeakObjectPtr<AAshfallLootContainer> OpenContainer;
	UPROPERTY(Transient) TObjectPtr<UAshfallAimPromptWidget> PromptWidget;
	UPROPERTY(Transient) TObjectPtr<UAshfallCombatHudWidget> CombatHud;
	FText Notice;
	double NoticeUntil = 0.0;

#if !UE_BUILD_SHIPPING
	void DrawDebugOverlay();
	/** F3: flips Ashfall.DebugOverlay (the green/white text over the pawns and the status line). */
	void ToggleDebugOverlay();
	FTimerHandle DebugOverlayTimer;
#endif
};
