#include "Player/AshfallPlayerController.h"
#include "Building/AshfallBuildingComponent.h"
#include "Building/AshfallBarricadeSlot.h"
#include "Building/AshfallBuildPiece.h"

#include "Blueprint/UserWidget.h"
#include "Core/AshfallGameState.h"
#include "Core/AshfallLog.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Combat/AshfallHealthComponent.h"
#include "Player/AshfallCharacter.h"
#include "Player/AshfallInteractable.h"
#include "Player/AshfallPlayerState.h"
#include "Survival/AshfallSurvivalStatsComponent.h"
#include "Inventory/AshfallInventoryComponent.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Inventory/AshfallContainerComponent.h"
#include "Inventory/AshfallLootContainer.h"
#include "Framework/Application/SlateApplication.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SViewport.h"
#include "Engine/Engine.h"
#include "Save/AshfallSaveSubsystem.h"
#include "Crafting/AshfallCraftingComponent.h"
#include "UI/AshfallBuildMenu.h"
#include "UI/AshfallCraftMenu.h"
#include "UI/AshfallInventoryScreen.h"
#include "UI/AshfallAimPromptWidget.h"
#include "UI/AshfallCombatHudWidget.h"
#include "Combat/AshfallDownedComponent.h"
#include "Core/AshfallGameMode.h"
#include "Core/AshfallGameState.h"
#include "Combat/AshfallFirearmComponent.h"
#include "Combat/AshfallMeleeComponent.h"

#if !UE_BUILD_SHIPPING
#include "DrawDebugHelpers.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"

static TAutoConsoleVariable<int32> CVarAshfallDebugOverlay(
	TEXT("Ashfall.DebugOverlay"), 0,
	TEXT("1 shows role, net mode, name, life state and flashlight over every pawn plus a status line, 0 hides it. F3 toggles."),
	ECVF_Default);

static const TCHAR* NetModeText(ENetMode Mode)
{
	switch (Mode)
	{
	case NM_Standalone: return TEXT("Standalone");
	case NM_ListenServer: return TEXT("ListenServer");
	case NM_DedicatedServer: return TEXT("DedicatedServer");
	case NM_Client: return TEXT("Client");
	default: return TEXT("?");
	}
}

static const TCHAR* RoleText(ENetRole Role)
{
	switch (Role)
	{
	case ROLE_Authority: return TEXT("Authority");
	case ROLE_AutonomousProxy: return TEXT("AutonomousProxy");
	case ROLE_SimulatedProxy: return TEXT("SimulatedProxy");
	default: return TEXT("None");
	}
}

// Ashfall.DebugPrintGameMode: GameMode exists on the server only, GameState everywhere.
static FAutoConsoleCommandWithWorld GDebugPrintGameMode(
	TEXT("Ashfall.DebugPrintGameMode"),
	TEXT("Prints whether GameMode and GameState exist on this machine (the GameMode must be null on clients)."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (!World)
		{
			return;
		}
		const AGameModeBase* GameMode = World->GetAuthGameMode();
		const AGameStateBase* GameState = World->GetGameState();
		const FString Text = FString::Printf(TEXT("NetMode=%s | GameMode=%s | GameState=%s"), NetModeText(World->GetNetMode()),
			GameMode ? *GameMode->GetClass()->GetName() : TEXT("NULL"),
			GameState ? *GameState->GetClass()->GetName() : TEXT("NULL"));
		UE_LOG(LogAshfall, Log, TEXT("DebugPrintGameMode: %s"), *Text);
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(/*Key*/ 7101, 8.f, FColor::Cyan, Text);
		}
	}));
#endif

AAshfallPlayerController::AAshfallPlayerController()
{
	// The controller MUST tick: PlayerTick processes the input stack (disabling it kills all input).
	PrimaryActorTick.bCanEverTick = true;
	// Every player streams World Partition cells around themselves (up to 4 players in different regions).
	bEnableStreamingSource = true;
}

AAshfallCharacter* AAshfallPlayerController::GetAshfallCharacter() const
{
	return Cast<AAshfallCharacter>(GetPawn());
}

void AAshfallPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (!IsLocalController())
	{
		return;
	}
	ApplyMappingContext(TEXT("BeginPlay"));
	PromptWidget = CreateWidget<UAshfallAimPromptWidget>(this, UAshfallAimPromptWidget::StaticClass());
	if (PromptWidget)
	{
		PromptWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
		PromptWidget->AddToViewport(15);
	}
	CombatHud = CreateWidget<UAshfallCombatHudWidget>(this, UAshfallCombatHudWidget::StaticClass());
	if (CombatHud)
	{
		CombatHud->SetVisibility(ESlateVisibility::HitTestInvisible);
		CombatHud->AddToViewport(14);
	}
	if (HUDWidgetClass)
	{
		HUDWidget = CreateWidget<UUserWidget>(this, HUDWidgetClass);
		if (HUDWidget)
		{
			HUDWidget->AddToViewport();
		}
	}
#if !UE_BUILD_SHIPPING
	GetWorldTimerManager().SetTimer(DebugOverlayTimer, this, &AAshfallPlayerController::DrawDebugOverlay, 0.2f, true);
#endif
}

void AAshfallPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
#if !UE_BUILD_SHIPPING
	GetWorldTimerManager().ClearTimer(DebugOverlayTimer);
#endif
	if (HUDWidget)
	{
		HUDWidget->RemoveFromParent();
		HUDWidget = nullptr;
	}
	CloseInventory();
	if (PromptWidget)
	{
		PromptWidget->RemoveFromParent();
		PromptWidget = nullptr;
	}
	if (CombatHud)
	{
		CombatHud->RemoveFromParent();
		CombatHud = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void AAshfallPlayerController::ApplyMappingContext(const TCHAR* Reason)
{
	if (!IsLocalController())
	{
		return;
	}
	UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	if (!Subsystem)
	{
		UE_LOG(LogAshfall, Warning, TEXT("%s: no EnhancedInput subsystem yet (%s)."), *GetName(), Reason);
		return;
	}
	if (!DefaultMappingContext)
	{
		UE_LOG(LogAshfall, Warning, TEXT("%s has no DefaultMappingContext, there is no input."), *GetName());
		return;
	}
	Subsystem->AddMappingContext(DefaultMappingContext, MappingContextPriority);
	UE_LOG(LogAshfall, Log, TEXT("%s: mapping context %s active (%s)."), *GetName(), *DefaultMappingContext->GetName(), Reason);
}

void AAshfallPlayerController::AcknowledgePossession(APawn* P)
{
	Super::AcknowledgePossession(P);
	ApplyMappingContext(TEXT("AcknowledgePossession"));
}

void AAshfallPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	// Only called for controllers with a local player: the mapping context is local, never on the server copy.
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent);
	if (!Input)
	{
		UE_LOG(LogAshfall, Error, TEXT("%s: InputComponent is %s, not an EnhancedInputComponent. Check Project Settings > Input > Default Classes."),
			*GetName(), InputComponent ? *InputComponent->GetClass()->GetName() : TEXT("null"));
		return;
	}
	ApplyMappingContext(TEXT("SetupInputComponent"));

	if (MoveAction) { Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AAshfallPlayerController::OnMove); }
	if (LookAction) { Input->BindAction(LookAction, ETriggerEvent::Triggered, this, &AAshfallPlayerController::OnLook); }
	if (JumpAction)
	{
		Input->BindAction(JumpAction, ETriggerEvent::Started, this, &AAshfallPlayerController::OnJumpStarted);
		Input->BindAction(JumpAction, ETriggerEvent::Completed, this, &AAshfallPlayerController::OnJumpCompleted);
	}
	if (SprintAction)
	{
		Input->BindAction(SprintAction, ETriggerEvent::Started, this, &AAshfallPlayerController::OnSprintStarted);
		Input->BindAction(SprintAction, ETriggerEvent::Completed, this, &AAshfallPlayerController::OnSprintCompleted);
		Input->BindAction(SprintAction, ETriggerEvent::Canceled, this, &AAshfallPlayerController::OnSprintCompleted);
	}
	if (InteractAction)
	{
		Input->BindAction(InteractAction, ETriggerEvent::Started, this, &AAshfallPlayerController::OnInteract);
		Input->BindAction(InteractAction, ETriggerEvent::Completed, this, &AAshfallPlayerController::OnInteractReleased);
		Input->BindAction(InteractAction, ETriggerEvent::Canceled, this, &AAshfallPlayerController::OnInteractReleased);
	}
	if (FlashlightAction) { Input->BindAction(FlashlightAction, ETriggerEvent::Started, this, &AAshfallPlayerController::OnFlashlight); }
	// the enhanced input component blocks BindKey; a plain key binding does the same for this one key
	FInputKeyBinding TabBinding(FInputChord(EKeys::Tab), IE_Pressed);
	TabBinding.KeyDelegate.BindDelegate(this, &AAshfallPlayerController::ToggleInventory);
	Input->KeyBindings.Add(TabBinding);

	// weapon keys: plain key bindings like Tab. 1 pistol, 2 long gun, H holster, R reload, left mouse fire, right mouse aim
	auto BindKeyTo = [Input, this](const FKey& Key, EInputEvent Event, void (AAshfallPlayerController::*Handler)())
	{
		FInputKeyBinding Binding(FInputChord(Key), Event);
		Binding.KeyDelegate.BindDelegate(this, Handler);
		Input->KeyBindings.Add(Binding);
	};
	BindKeyTo(EKeys::LeftMouseButton, IE_Pressed, &AAshfallPlayerController::OnFirePressed);
	BindKeyTo(EKeys::LeftMouseButton, IE_Released, &AAshfallPlayerController::OnFireReleased);
	BindKeyTo(EKeys::RightMouseButton, IE_Pressed, &AAshfallPlayerController::OnAimPressed);
	BindKeyTo(EKeys::RightMouseButton, IE_Released, &AAshfallPlayerController::OnAimReleased);
	BindKeyTo(EKeys::R, IE_Pressed, &AAshfallPlayerController::OnReloadPressed);
	BindKeyTo(EKeys::One, IE_Pressed, &AAshfallPlayerController::OnWieldPistol);
	BindKeyTo(EKeys::Two, IE_Pressed, &AAshfallPlayerController::OnWieldBack);
	BindKeyTo(EKeys::H, IE_Pressed, &AAshfallPlayerController::OnHolster);
	// building: B opens the build menu (pick a piece, build mode starts); while on, left mouse places, right mouse leaves, R rotates
	BindKeyTo(EKeys::B, IE_Pressed, &AAshfallPlayerController::OnBuildPressed);
	BindKeyTo(EKeys::F5, IE_Pressed, &AAshfallPlayerController::OnQuickSave);
	// boarding up: E (interact) boards up the opening in focus, G takes a layer off (X and V belong to the shoulder view)
	BindKeyTo(EKeys::G, IE_Pressed, &AAshfallPlayerController::OnTearDownPressed);
	BindKeyTo(EKeys::Enter, IE_Pressed, &AAshfallPlayerController::OnRestartPressed);
#if !UE_BUILD_SHIPPING
	BindKeyTo(EKeys::F3, IE_Pressed, &AAshfallPlayerController::ToggleDebugOverlay);
#endif
}

UAshfallBuildingComponent* AAshfallPlayerController::GetBuilding() const
{
	const AAshfallCharacter* Body = GetAshfallCharacter();
	return Body ? Body->FindComponentByClass<UAshfallBuildingComponent>() : nullptr;
}

UAshfallBuildingComponent* AAshfallPlayerController::GetActiveBuilding() const
{
	UAshfallBuildingComponent* Building = GetBuilding();
	return Building && Building->IsBuilding() ? Building : nullptr;
}

void AAshfallPlayerController::StopBuilding()
{
	if (UAshfallBuildingComponent* Building = GetBuilding())
	{
		Building->StopBuildMode();
	}
}

void AAshfallPlayerController::OnBuildPressed()
{
	if (BuildMenu)
	{
		CloseBuildMenu();
		return;
	}
	OpenBuildMenu();
}

void AAshfallPlayerController::OnQuickSave()
{
	if (!HasAuthority())
	{
		Client_ShowNotice(NSLOCTEXT("Ashfall", "SaveHostOnly", "Only the host can save"));
		return;
	}
	UAshfallSaveSubsystem* Saves = UAshfallSaveSubsystem::Get(GetWorld());
	const bool bOk = Saves && Saves->SaveNow(TEXT("quick save"));
	Client_ShowNotice(bOk ? NSLOCTEXT("Ashfall", "Saved", "Game saved") : NSLOCTEXT("Ashfall", "SaveFailed", "Could not save"));
}

void AAshfallPlayerController::OpenBuildMenu()
{
	UAshfallBuildingComponent* Building = GetBuilding();
	const AAshfallCharacter* Body = GetAshfallCharacter();
	if (BuildMenu || CraftMenu || InventoryScreen || !Building || !Body || !IsLocalController() || Body->IsDowned())
	{
		return;
	}
	BuildMenu = CreateWidget<UAshfallBuildMenu>(this, UAshfallBuildMenu::StaticClass());
	if (!BuildMenu)
	{
		return;
	}
	if (UAshfallFirearmComponent* Firearm = GetFirearm())
	{
		Firearm->Holster();   // hands are for the hammer now
	}
	BuildMenu->Building = Building;
	BuildMenu->AddToViewport(25);
	// the mouse works the menu; the character stands still meanwhile (like the inventory screen)
	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(BuildMenu->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	SetInputMode(Mode);
	bShowMouseCursor = true;
	SetIgnoreMoveInput(true);
	SetIgnoreLookInput(true);
}

void AAshfallPlayerController::Client_OpenCrafting_Implementation(FGameplayTag Station)
{
	OpenCraftMenu(Station);
}

void AAshfallPlayerController::OpenCraftMenu(const FGameplayTag& Station)
{
	const AAshfallCharacter* Body = GetAshfallCharacter();
	UAshfallCraftingComponent* Crafting = Body ? Body->FindComponentByClass<UAshfallCraftingComponent>() : nullptr;
	if (CraftMenu || BuildMenu || InventoryScreen || !Crafting || !IsLocalController() || Body->IsDowned())
	{
		return;
	}
	CraftMenu = CreateWidget<UAshfallCraftMenu>(this, UAshfallCraftMenu::StaticClass());
	if (!CraftMenu)
	{
		return;
	}
	if (UAshfallFirearmComponent* Firearm = GetFirearm())
	{
		Firearm->Holster();
	}
	CraftMenu->Crafting = Crafting;
	CraftMenu->Station = Station;
	CraftMenu->AddToViewport(25);
	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(CraftMenu->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	SetInputMode(Mode);
	bShowMouseCursor = true;
	SetIgnoreMoveInput(true);
	SetIgnoreLookInput(true);
}

void AAshfallPlayerController::CloseCraftMenu()
{
	if (!CraftMenu)
	{
		return;
	}
	CraftMenu->RemoveFromParent();
	CraftMenu = nullptr;
	if (!InventoryScreen && !BuildMenu)
	{
		SetInputMode(FInputModeGameOnly());
		bShowMouseCursor = false;
		SetIgnoreMoveInput(false);
		SetIgnoreLookInput(false);
	}
}

void AAshfallPlayerController::CloseBuildMenu()
{
	if (!BuildMenu)
	{
		return;
	}
	BuildMenu->RemoveFromParent();
	BuildMenu = nullptr;
	if (!InventoryScreen)   // the inventory screen has its own input mode
	{
		SetInputMode(FInputModeGameOnly());
		bShowMouseCursor = false;
		SetIgnoreMoveInput(false);
		SetIgnoreLookInput(false);
	}
}

void AAshfallPlayerController::ChooseBuildPiece(int32 Index)
{
	UAshfallBuildingComponent* Building = GetBuilding();
	CloseBuildMenu();
	if (Building)
	{
		Building->SelectPiece(Index);
		Building->StartBuildMode();   // does nothing when it already runs: the preview then follows the new piece
	}
}

UAshfallFirearmComponent* AAshfallPlayerController::GetFirearm() const
{
	const AAshfallCharacter* Body = GetAshfallCharacter();
	return Body ? Body->FindComponentByClass<UAshfallFirearmComponent>() : nullptr;
}

void AAshfallPlayerController::OnFirePressed()
{
	if (InventoryScreen)
	{
		return;
	}
	if (UAshfallBuildingComponent* Building = GetActiveBuilding())
	{
		Building->RequestPlace();
		return;
	}
	if (UAshfallFirearmComponent* Firearm = GetFirearm(); Firearm && Firearm->IsWielding())
	{
		Firearm->PressFire();
	}
	else if (const AAshfallCharacter* Body = GetAshfallCharacter())
	{
		if (UAshfallMeleeComponent* MeleeWeapon = Body->FindComponentByClass<UAshfallMeleeComponent>())
		{
			MeleeWeapon->PressSwing();   // no gun drawn: the left button swings the melee weapon, if there is one
		}
	}
}

void AAshfallPlayerController::OnFireReleased()
{
	if (UAshfallFirearmComponent* Firearm = GetFirearm())
	{
		Firearm->ReleaseFire();
	}
}

void AAshfallPlayerController::OnAimPressed()
{
	if (GetActiveBuilding())
	{
		StopBuilding();
		return;
	}
	if (UAshfallFirearmComponent* Firearm = GetFirearm(); Firearm && !InventoryScreen)
	{
		Firearm->SetAimHeld(true);
	}
}

void AAshfallPlayerController::OnAimReleased()
{
	if (UAshfallFirearmComponent* Firearm = GetFirearm())
	{
		Firearm->SetAimHeld(false);
	}
}

void AAshfallPlayerController::OnReloadPressed()
{
	if (UAshfallBuildingComponent* Building = GetActiveBuilding(); Building && !InventoryScreen)
	{
		Building->Rotate();
		return;
	}
	if (UAshfallFirearmComponent* Firearm = GetFirearm(); Firearm && !InventoryScreen)
	{
		Firearm->RequestReload();
	}
}

void AAshfallPlayerController::OnWieldPistol()
{
	StopBuilding();
	if (UAshfallFirearmComponent* Firearm = GetFirearm(); Firearm && !InventoryScreen)
	{
		Firearm->ToggleWield(EAshfallEquipSlot::Pistol);
	}
}

void AAshfallPlayerController::OnWieldBack()
{
	StopBuilding();
	if (UAshfallFirearmComponent* Firearm = GetFirearm(); Firearm && !InventoryScreen)
	{
		Firearm->ToggleWield(EAshfallEquipSlot::Back);
	}
}

void AAshfallPlayerController::OnHolster()
{
	if (UAshfallFirearmComponent* Firearm = GetFirearm(); Firearm && !InventoryScreen)
	{
		Firearm->Holster();
	}
}

void AAshfallPlayerController::ToggleInventory()
{
	if (const AAshfallCharacter* Body = GetAshfallCharacter(); Body && Body->IsDowned())
	{
		return;   // no digging through the bag while bleeding out
	}
	if (InventoryScreen)
	{
		CloseInventory();
		return;
	}
	OpenInventoryScreen();
}

UAshfallInventoryScreen* AAshfallPlayerController::OpenInventoryScreen()
{
	if (InventoryScreen)
	{
		return InventoryScreen;
	}
	const AAshfallCharacter* Body = GetAshfallCharacter();
	UAshfallInventoryComponent* Bag = Body ? Body->FindComponentByClass<UAshfallInventoryComponent>() : nullptr;
	const AAshfallPlayerState* PS = GetPlayerState<AAshfallPlayerState>();
	if (!IsLocalController() || !Bag || (PS && !PS->IsAlive()))
	{
		return nullptr;
	}
	InventoryScreen = CreateWidget<UAshfallInventoryScreen>(this, UAshfallInventoryScreen::StaticClass());
	if (!InventoryScreen)
	{
		return nullptr;
	}
	CloseBuildMenu();
	CloseCraftMenu();
	StopBuilding();
	InventoryScreen->Inventory = Bag;
	InventoryScreen->AddToViewport(30);
	// the mouse works the screen; the character stands still meanwhile
	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(InventoryScreen->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	SetInputMode(Mode);
	bShowMouseCursor = true;
	SetIgnoreMoveInput(true);
	SetIgnoreLookInput(true);
	return InventoryScreen;
}

void AAshfallPlayerController::Client_OpenLoot_Implementation(AAshfallLootContainer* Container)
{
	if (!IsValid(Container) || !Container->GetContents())
	{
		return;
	}
	if (UAshfallInventoryScreen* Screen = OpenInventoryScreen())
	{
		OpenContainer = Container;
		Screen->SetLoot(Container->GetContents(), Container, Container->GetTitle());
	}
	else
	{
		Server_ReleaseLoot(Container);   // cannot show it (dead, no pawn): do not keep it locked
	}
}

void AAshfallPlayerController::Client_CloseLoot_Implementation()
{
	OpenContainer.Reset();   // the server already released it
	if (InventoryScreen)
	{
		InventoryScreen->ClearLoot();
	}
}

void AAshfallPlayerController::Client_CloseInventoryScreen_Implementation()
{
	CloseInventory();
}

void AAshfallPlayerController::Client_ShowNotice_Implementation(const FText& Text)
{
	Notice = Text;
	NoticeUntil = GetWorld() ? GetWorld()->GetTimeSeconds() + NoticeSeconds : 0.0;
}

void AAshfallPlayerController::SendNotice(const AActor* ForActor, const FText& Text)
{
	const APawn* Pawn = Cast<APawn>(ForActor);
	if (AAshfallPlayerController* Controller = Pawn ? Cast<AAshfallPlayerController>(Pawn->GetController()) : nullptr)
	{
		Controller->Client_ShowNotice(Text);
	}
}

FText AAshfallPlayerController::GetNotice() const
{
	const UWorld* World = GetWorld();
	return (World && World->GetTimeSeconds() < NoticeUntil) ? Notice : FText::GetEmpty();
}

void AAshfallPlayerController::Server_ReleaseLoot_Implementation(AAshfallLootContainer* Container)
{
	const APlayerState* Mine = GetPlayerState<APlayerState>();
	if (IsValid(Container) && Container->IsLockedBy(Mine))
	{
		Container->Release();
	}
}

void AAshfallPlayerController::CloseInventory()
{
	if (AAshfallLootContainer* Container = OpenContainer.Get())
	{
		Server_ReleaseLoot(Container);
	}
	OpenContainer.Reset();
	if (!InventoryScreen)
	{
		return;
	}
	InventoryScreen->RemoveFromParent();
	InventoryScreen = nullptr;
	SetInputMode(FInputModeGameOnly());
	bShowMouseCursor = false;
	SetIgnoreMoveInput(false);
	SetIgnoreLookInput(false);
}

void AAshfallPlayerController::OnUnPossess()
{
	CloseBuildMenu();
	CloseCraftMenu();
	CloseInventory();
	Super::OnUnPossess();
}

void AAshfallPlayerController::OnMove(const FInputActionValue& Value)
{
	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn)
	{
		return;
	}
	const FVector2D Axis = Value.Get<FVector2D>();
	const FRotator Yaw(0.f, GetControlRotation().Yaw, 0.f);
	ControlledPawn->AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), Axis.Y);
	ControlledPawn->AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), Axis.X);
}

void AAshfallPlayerController::OnLook(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>() * LookSensitivity;
	AddYawInput(Axis.X);
	AddPitchInput(Axis.Y);
}

void AAshfallPlayerController::OnJumpStarted()
{
	if (IsInventoryOpen()) { return; }
	if (AAshfallCharacter* Body = GetAshfallCharacter(); Body && !Body->IsDowned()) { Body->Jump(); }
}

void AAshfallPlayerController::OnJumpCompleted()
{
	if (AAshfallCharacter* Body = GetAshfallCharacter()) { Body->StopJumping(); }
}

void AAshfallPlayerController::OnSprintStarted()
{
	if (AAshfallCharacter* Body = GetAshfallCharacter()) { Body->SetSprintInput(true); }
}

void AAshfallPlayerController::OnSprintCompleted()
{
	if (AAshfallCharacter* Body = GetAshfallCharacter()) { Body->SetSprintInput(false); }
}

void AAshfallPlayerController::OnFlashlight()
{
	if (IsInventoryOpen()) { return; }
	if (AAshfallCharacter* Body = GetAshfallCharacter()) { Body->RequestToggleFlashlight(); }
}

void AAshfallPlayerController::OnInteract()
{
	if (IsInventoryOpen()) { return; }
	const AAshfallCharacter* Body = GetAshfallCharacter();
	AActor* Focus = Body ? Body->GetFocusedInteractable() : nullptr;
	if (!IsValid(Focus) || (Body && Body->IsDowned()))
	{
		return;
	}
	if (AAshfallCharacter* Mate = Cast<AAshfallCharacter>(Focus))
	{
		if (Mate->IsDowned())
		{
			ReviveTarget = Mate;   // revive is a hold, not a tap
			Server_BeginRevive(Mate);
		}
		return;
	}
	Server_Interact(Focus);
}

void AAshfallPlayerController::OnRestartPressed()
{
	const AAshfallGameState* State = GetWorld() ? GetWorld()->GetGameState<AAshfallGameState>() : nullptr;
	if (State && State->IsGameOver() && HasAuthority())   // only the host holds the game mode
	{
		if (AAshfallGameMode* Mode = GetWorld()->GetAuthGameMode<AAshfallGameMode>())
		{
			Mode->RestartRun();
		}
	}
}

void AAshfallPlayerController::OnTearDownPressed()
{
	if (IsInventoryOpen()) { return; }
	const AAshfallCharacter* Body = GetAshfallCharacter();
	AAshfallBarricadeSlot* Slot = Body ? Cast<AAshfallBarricadeSlot>(Body->GetFocusedInteractable()) : nullptr;
	if (IsValid(Slot) && !Body->IsDowned())
	{
		Server_TearDownBarricade(Slot);
		return;
	}
	AAshfallBuildPiece* Piece = Body ? Cast<AAshfallBuildPiece>(Body->GetFocusedInteractable()) : nullptr;
	if (IsValid(Piece) && !Body->IsDowned())
	{
		Server_DismantlePiece(Piece);
	}
}

void AAshfallPlayerController::Server_DismantlePiece_Implementation(AAshfallBuildPiece* Piece)
{
	AAshfallCharacter* Body = GetAshfallCharacter();
	const AAshfallPlayerState* PS = GetPlayerState<AAshfallPlayerState>();
	if (!Body || !PS || !PS->IsAlive() || !IsValid(Piece))
	{
		UE_LOG(LogAshfall, Warning, TEXT("Server_DismantlePiece rejected: no living pawn or no valid piece."));
		return;
	}
	const float Distance = FVector::Dist(Body->GetActorLocation(), Piece->GetNearestPoint(Body->GetActorLocation()));
	if (Distance > Body->GetInteractionMaxDistance() + InteractionLagToleranceCm)
	{
		UE_LOG(LogAshfall, Warning, TEXT("Server_DismantlePiece rejected: '%s' is %.0f cm from '%s'."), *GetNameSafe(Body), Distance, *Piece->GetName());
		return;
	}
	Piece->ToggleDismantle(Body);
}

void AAshfallPlayerController::Server_TearDownBarricade_Implementation(AAshfallBarricadeSlot* Slot)
{
	AAshfallCharacter* Body = GetAshfallCharacter();
	const AAshfallPlayerState* PS = GetPlayerState<AAshfallPlayerState>();
	if (!Body || !PS || !PS->IsAlive() || !IsValid(Slot))
	{
		UE_LOG(LogAshfall, Warning, TEXT("Server_TearDownBarricade rejected: no living pawn or no valid slot."));
		return;
	}
	const float Distance = FVector::Dist(Body->GetActorLocation(), Slot->GetActorLocation());
	if (Distance > Body->GetInteractionMaxDistance() + InteractionLagToleranceCm)
	{
		UE_LOG(LogAshfall, Warning, TEXT("Server_TearDownBarricade rejected: '%s' is %.0f cm from '%s'."), *GetNameSafe(Body), Distance, *Slot->GetName());
		return;
	}
	Slot->TearDown(Body);
}

void AAshfallPlayerController::OnInteractReleased()
{
	if (AAshfallCharacter* Mate = ReviveTarget.Get())
	{
		Server_EndRevive(Mate);
	}
	ReviveTarget.Reset();
}

void AAshfallPlayerController::Server_BeginRevive_Implementation(AAshfallCharacter* Target)
{
	AAshfallCharacter* Body = GetAshfallCharacter();
	UAshfallDownedComponent* TargetDowned = IsValid(Target) ? Target->GetDowned() : nullptr;
	if (!Body || !TargetDowned)
	{
		UE_LOG(LogAshfall, Warning, TEXT("Server_BeginRevive rejected: no pawn or no valid target."));
		return;
	}
	if (FVector::Dist(Body->GetActorLocation(), Target->GetActorLocation()) > Body->GetInteractionMaxDistance() + InteractionLagToleranceCm)
	{
		UE_LOG(LogAshfall, Warning, TEXT("Server_BeginRevive rejected: '%s' is too far from its target."), *GetNameSafe(Body));
		return;
	}
	TargetDowned->ServerBeginRevive(Body);
}

void AAshfallPlayerController::Server_EndRevive_Implementation(AAshfallCharacter* Target)
{
	if (const AAshfallCharacter* Body = GetAshfallCharacter(); IsValid(Target) && Target->GetDowned())
	{
		Target->GetDowned()->ServerEndRevive(Body);
	}
}

void AAshfallPlayerController::Server_Interact_Implementation(AActor* Target)
{
	const AAshfallCharacter* Body = GetAshfallCharacter();
	const AAshfallPlayerState* PS = GetPlayerState<AAshfallPlayerState>();
	const FString Who = PS ? PS->GetPlayerName() : GetName();

	if (!Body || !PS)
	{
		UE_LOG(LogAshfall, Warning, TEXT("Server_Interact rejected: '%s' has no pawn or player state."), *Who);
		return;
	}
	if (!PS->IsAlive())
	{
		UE_LOG(LogAshfall, Warning, TEXT("Server_Interact rejected: '%s' is not alive."), *Who);
		return;
	}
	if (!IsValid(Target) || !Target->Implements<UAshfallInteractable>())
	{
		UE_LOG(LogAshfall, Warning, TEXT("Server_Interact rejected: '%s' sent an invalid target."), *Who);
		return;
	}
	const float Distance = FVector::Dist(Body->GetActorLocation(), Target->GetActorLocation());
	const float Allowed = Body->GetInteractionMaxDistance() + InteractionLagToleranceCm;
	if (Distance > Allowed)
	{
		UE_LOG(LogAshfall, Warning, TEXT("Server_Interact rejected: '%s' is %.0f cm from '%s' (max %.0f)."),
			*Who, Distance, *Target->GetName(), Allowed);
		return;
	}
	if (!IAshfallInteractable::Execute_CanInteract(Target, Body))
	{
		UE_LOG(LogAshfall, Log, TEXT("Server_Interact: '%s' cannot be used by '%s' right now."), *Target->GetName(), *Who);
		return;
	}
	IAshfallInteractable::Execute_Interact(Target, GetPawn());
}

#if !UE_BUILD_SHIPPING
void AAshfallPlayerController::AshfallInvUse(int32 ItemId)
{
	if (const AAshfallCharacter* Body = GetAshfallCharacter())
	{
		if (UAshfallInventoryComponent* Inventory = Body->FindComponentByClass<UAshfallInventoryComponent>())
		{
			Inventory->Server_UseItem(ItemId);
		}
	}
}

void AAshfallPlayerController::AshfallInvMove(int32 ItemId, int32 CellX, int32 CellY, int32 Rotated)
{
	if (const AAshfallCharacter* Body = GetAshfallCharacter())
	{
		if (UAshfallInventoryComponent* Inventory = Body->FindComponentByClass<UAshfallInventoryComponent>())
		{
			Inventory->Server_MoveItem(ItemId, FIntPoint(CellX, CellY), Rotated != 0);
		}
	}
}

void AAshfallPlayerController::AshfallInvEquip(int32 ItemId, int32 Slot)
{
	if (const AAshfallCharacter* Body = GetAshfallCharacter())
	{
		if (UAshfallInventoryComponent* Inventory = Body->FindComponentByClass<UAshfallInventoryComponent>())
		{
			Inventory->Server_EquipItem(ItemId, static_cast<EAshfallEquipSlot>(FMath::Clamp(Slot, 0, static_cast<int32>(EAshfallEquipSlot::Count) - 1)));
		}
	}
}

void AAshfallPlayerController::AshfallInvDrop(int32 ItemId, int32 Count)
{
	if (const AAshfallCharacter* Body = GetAshfallCharacter())
	{
		if (UAshfallInventoryComponent* Inventory = Body->FindComponentByClass<UAshfallInventoryComponent>())
		{
			Inventory->Server_DropItem(ItemId, Count);
		}
	}
}

void AAshfallPlayerController::AshfallInvUnequip(int32 Slot)
{
	if (const AAshfallCharacter* Body = GetAshfallCharacter())
	{
		if (UAshfallInventoryComponent* Inventory = Body->FindComponentByClass<UAshfallInventoryComponent>())
		{
			Inventory->Server_UnequipItem(static_cast<EAshfallEquipSlot>(FMath::Clamp(Slot, 0, static_cast<int32>(EAshfallEquipSlot::Count) - 1)));
		}
	}
}

void AAshfallPlayerController::ToggleDebugOverlay()
{
	const bool bNowOn = CVarAshfallDebugOverlay.GetValueOnGameThread() == 0;
	CVarAshfallDebugOverlay->Set(bNowOn ? 1 : 0, ECVF_SetByConsole);
	if (!bNowOn && GEngine)
	{
		GEngine->RemoveOnScreenDebugMessage(7100);   // status line would linger for its 0.35 s lifetime
	}
}

void AAshfallPlayerController::DrawDebugOverlay()
{
	UWorld* World = GetWorld();
	if (!World || !GEngine || CVarAshfallDebugOverlay.GetValueOnGameThread() == 0)
	{
		return;
	}

	if (IsInventoryOpen())
	{
		return;   // the screen is the thing to look at
	}

	// status line (local only)
	const AAshfallGameState* GameState = World->GetGameState<AAshfallGameState>();
	const FString Status = FString::Printf(TEXT("[%s]  players: %d  time of day: %.1f h"), NetModeText(World->GetNetMode()),
		GameState ? GameState->PlayerArray.Num() : 0, GameState ? GameState->GetTimeOfDayHours() : 0.f);
	GEngine->AddOnScreenDebugMessage(/*Key*/ 7100, 0.35f, FColor::Yellow, Status);

	// over every pawn (local drawing, short lifetime, refreshed by this timer)
	for (TActorIterator<AAshfallCharacter> It(World); It; ++It)
	{
		const AAshfallCharacter* Other = *It;
		if (!IsValid(Other))
		{
			continue;
		}
		const auto HealthOf = [](const AAshfallCharacter* Body)
		{
			const UAshfallHealthComponent* Component = Body->FindComponentByClass<UAshfallHealthComponent>();
			return Component ? Component->GetHealth() : 0.f;
		};
		const AAshfallPlayerState* PS = Other->GetPlayerState<AAshfallPlayerState>();
		const FString Text = FString::Printf(TEXT("%s\n%s | %s\n%s | hp %.0f | light %s"),
			PS ? *PS->GetPlayerName() : TEXT("(no player)"),
			RoleText(Other->GetLocalRole()), NetModeText(World->GetNetMode()),
			PS ? *UEnum::GetDisplayValueAsText(PS->GetLifeState()).ToString() : TEXT("-"),
			HealthOf(Other),
			Other->IsFlashlightOn() ? TEXT("on") : TEXT("off"));
		const FColor Color = Other->IsLocallyControlled() ? FColor::Green : FColor::White;
		// raw vitals: only the owner has them. The HUD never shows numbers, this overlay is for testing.
		FString VitalsText;
		if (const UAshfallSurvivalStatsComponent* Stats = Other->IsLocallyControlled() ? Other->FindComponentByClass<UAshfallSurvivalStatsComponent>() : nullptr)
		{
			VitalsText = FString::Printf(TEXT("\nhunger %.0f thirst %.0f stamina %.0f%s"), Stats->GetHunger(), Stats->GetThirst(),
				Stats->GetStamina(), Stats->IsExhausted() ? TEXT(" EXHAUSTED") : TEXT(""));
		}
		if (const UAshfallInventoryComponent* Bag = Other->IsLocallyControlled() ? Other->FindComponentByClass<UAshfallInventoryComponent>() : nullptr)
		{
			VitalsText += FString::Printf(TEXT("\nfocus: %s"), *GetNameSafe(Other->GetFocusedInteractable()));
			if (const UCharacterMovementComponent* Movement = Other->GetCharacterMovement())
			{
				VitalsText += FString::Printf(TEXT("\nspeed: %.0f (max walk %.0f)"), Other->GetVelocity().Size2D(), Movement->MaxWalkSpeed);
			}
			VitalsText += FString::Printf(TEXT("\nbag: %d stacks, %.1f kg"), Bag->GetItems().Num(), Bag->GetWeight());
			for (int32 SlotIndex = 0; SlotIndex < static_cast<int32>(EAshfallEquipSlot::Count); ++SlotIndex)
			{
				const FAshfallItemStack& Held = Bag->GetEquipped(static_cast<EAshfallEquipSlot>(SlotIndex));
				VitalsText += FString::Printf(TEXT("\n  [%s] %s"), *StaticEnum<EAshfallEquipSlot>()->GetNameStringByIndex(SlotIndex),
					Held.Item ? *Held.Item->GetName() : TEXT("-"));
			}
			for (const FAshfallItemStack& Stack : Bag->GetItems())
			{
				VitalsText += FString::Printf(TEXT("\n  #%d %s x%d @%d,%d%s"), Stack.Id, Stack.Item ? *Stack.Item->GetName() : TEXT("?"),
					Stack.Count, Stack.Cell.X, Stack.Cell.Y, Stack.bRotated ? TEXT(" R") : TEXT(""));
			}
		}
		DrawDebugString(World, Other->GetActorLocation() + FVector(0.f, 0.f, 130.f), Text + VitalsText, nullptr, Color, 0.25f, true, 1.f);
	}
}
#endif

#if !UE_BUILD_SHIPPING
// Ashfall.DebugBuildMenu [PieceIndex]: opens the build menu of the first local player; with a number it picks that piece like a click would.
static FAutoConsoleCommandWithWorldAndArgs CmdDebugBuildMenu(
	TEXT("Ashfall.DebugBuildMenu"), TEXT("Ashfall.DebugBuildMenu [PieceIndex]: opens the build menu; with an index it picks that piece."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		AAshfallPlayerController* Controller = Cast<AAshfallPlayerController>(World->GetFirstPlayerController());
		if (!Controller)
		{
			return;
		}
		if (Args.Num() > 0)
		{
			Controller->ChooseBuildPiece(FCString::Atoi(*Args[0]));
		}
		else
		{
			Controller->OpenBuildMenu();
		}
		UE_LOG(LogAshfall, Display, TEXT("DebugBuildMenu: menu %s"), Controller->IsBuildMenuOpen() ? TEXT("open") : TEXT("closed"));
	}));
// Ashfall.DebugMenuInput click <X> <Y> | key <KeyName> | state: sends a real Slate mouse click (viewport pixels) or key press to the game window, so
// menus can be tested the way a player uses them; "state" logs whether the menu is open and what is being built.
static FAutoConsoleCommandWithWorldAndArgs CmdDebugMenuInput(
	TEXT("Ashfall.DebugMenuInput"), TEXT("Ashfall.DebugMenuInput click <X> <Y> | key <KeyName> | state"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		AAshfallPlayerController* Controller = Cast<AAshfallPlayerController>(World->GetFirstPlayerController());
		if (Args.IsEmpty() || !Controller || !GEngine || !GEngine->GameViewport || !FSlateApplication::IsInitialized())
		{
			return;
		}
		FSlateApplication& Slate = FSlateApplication::Get();
		if (Args[0] == TEXT("state"))
		{
			const UAshfallBuildingComponent* Building = Controller->GetBuildingForDebug();
			const UAshfallBuildPieceDefinition* Piece = Building ? Building->GetSelected() : nullptr;
			TSharedPtr<SWidget> Focus = Slate.GetKeyboardFocusedWidget();
			UE_LOG(LogAshfall, Display, TEXT("DebugMenuInput: menu %s, building %s, piece %s, mouse cursor %s, keyboard focus %s"), Controller->IsBuildMenuOpen() ? TEXT("open") : TEXT("closed"),
				Building && Building->IsBuilding() ? TEXT("yes") : TEXT("no"), Piece ? *Piece->GetName() : TEXT("-"), Controller->bShowMouseCursor ? TEXT("on") : TEXT("off"),
				Focus.IsValid() ? *Focus->GetTypeAsString() : TEXT("none"));
		}
		else if (Args[0] == TEXT("key") && Args.Num() > 1)
		{
			const FKey Key(*Args[1]);
			const FKeyEvent Down(Key, FModifierKeysState(), 0, false, 0, 0);
			Slate.ProcessKeyDownEvent(Down);
			Slate.ProcessKeyUpEvent(Down);
		}
		else if (Args[0] == TEXT("click") && Args.Num() > 2)
		{
			const TSharedPtr<SViewport> Viewport = GEngine->GameViewport->GetGameViewportWidget();
			const TSharedPtr<SWindow> Window = GEngine->GameViewport->GetWindow();
			if (!Viewport.IsValid() || !Window.IsValid())
			{
				return;
			}
			const FVector2D At = Viewport->GetCachedGeometry().LocalToAbsolute(FVector2D(FCString::Atof(*Args[1]), FCString::Atof(*Args[2])) / Viewport->GetCachedGeometry().Scale);
			const TSet<FKey> Pressed = { EKeys::LeftMouseButton };
			FPointerEvent Move(0, At, At, TSet<FKey>(), EKeys::Invalid, 0.f, FModifierKeysState());
			Slate.ProcessMouseMoveEvent(Move);
			FPointerEvent Down(0, At, At, Pressed, EKeys::LeftMouseButton, 0.f, FModifierKeysState());
			Slate.ProcessMouseButtonDownEvent(Window->GetNativeWindow(), Down);
			FPointerEvent Up(0, At, At, TSet<FKey>(), EKeys::LeftMouseButton, 0.f, FModifierKeysState());
			Slate.ProcessMouseButtonUpEvent(Up);
		}
	}));
#endif
