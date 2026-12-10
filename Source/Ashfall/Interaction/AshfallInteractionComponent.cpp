#include "Interaction/AshfallInteractionComponent.h"
#include "UI/AshfallInventoryWidget.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Inventory/AshfallItemPickup.h"
#include "UI/AshfallPromptWidget.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Audio/AshfallAudioSubsystem.h"
#include "Combat/AshfallWeaponAnimInstance.h"
#include "Combat/AshfallWeaponComponent.h"
#include "Combat/AshfallWeaponDefinition.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogFIInventory, Log, All);

FAshfallItemStack FAshfallItemRef::Get() const
{
	if (const UAshfallInventoryComponent* Inventory = Container.Get())
	{
		if (Slot != INDEX_NONE)
		{
			return Inventory->GetSlot(Slot);
		}
		if (const FAshfallItemStack* Stack = Inventory->Find(Id))
		{
			return *Stack;
		}
	}
	return FAshfallItemStack();
}

UAshfallInteractionComponent::UAshfallInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UAshfallInteractionComponent::BeginPlay()
{
	Super::BeginPlay();
	AActor* Owner = GetOwner();
	Backpack = Owner->FindComponentByClass<UAshfallInventoryComponent>();
	Ground = NewObject<UAshfallInventoryComponent>(Owner, TEXT("AshfallGround"));
	Ground->GridSize = GroundGrid;
	Ground->bLocalView = true;          // a display list on this machine only
	Ground->SetIsReplicated(false);
	Ground->RegisterComponent();
	if (!KneelAnim)
	{
		KneelAnim = LoadObject<UAnimSequence>(nullptr,
			TEXT("/Game/Ashfall/Characters/Player/Animations/AS_Hero_Craft_Kneel_v2.AS_Hero_Craft_Kneel_v2"), nullptr, LOAD_NoWarn);
	}
	if (!PickUpMontage)
	{
		PickUpMontage = LoadObject<UAnimMontage>(nullptr,
			TEXT("/Game/Ashfall/Characters/Player/Animations/AM_Hero_Gather_PickUp.AM_Hero_Gather_PickUp"), nullptr, LOAD_NoWarn);
	}
	if (UAshfallHealthComponent* Health = Owner->FindComponentByClass<UAshfallHealthComponent>())
	{
		Health->OnDamaged.AddUniqueDynamic(this, &UAshfallInteractionComponent::HandleDamaged);
	}
}

void UAshfallInteractionComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Widget)
	{
		Widget->RemoveFromParent();
	}
	if (Prompt)
	{
		Prompt->RemoveFromParent();
	}
	Super::EndPlay(Reason);
}

UAshfallWeaponComponent* UAshfallInteractionComponent::Weapons() const
{
	return GetOwner()->FindComponentByClass<UAshfallWeaponComponent>();
}

void UAshfallInteractionComponent::SetupInput()
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	APlayerController* Controller = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	if (!Controller || !Controller->IsLocalController() || !Character->InputComponent)
	{
		return;
	}
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(Character->InputComponent);
	UEnhancedInputLocalPlayerSubsystem* Subsystem =
		ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Controller->GetLocalPlayer());
	if (!Input || !Subsystem)
	{
		return;
	}
	InteractAction = NewObject<UInputAction>(this, TEXT("IA_Interact"));
	InventoryAction = NewObject<UInputAction>(this, TEXT("IA_Inventory"));
	Context = NewObject<UInputMappingContext>(this);
	Context->MapKey(InteractAction, InteractKey);
	Context->MapKey(InteractAction, GamepadInteractKey);
	Context->MapKey(InventoryAction, InventoryKey);
	Context->MapKey(InventoryAction, GamepadInventoryKey);
	Subsystem->AddMappingContext(Context, 6);
	Input->BindAction(InteractAction, ETriggerEvent::Started, this, &UAshfallInteractionComponent::Interact);
	Input->BindAction(InventoryAction, ETriggerEvent::Started, this, &UAshfallInteractionComponent::ToggleInventory);

	Prompt = CreateWidget<UAshfallPromptWidget>(Controller, UAshfallPromptWidget::StaticClass());
	if (Prompt)
	{
		Prompt->Interaction = this;
		Prompt->SetVisibility(ESlateVisibility::HitTestInvisible);
		Prompt->AddToViewport(18);
	}
	bInputReady = true;
}

void UAshfallInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!bInputReady)
	{
		SetupInput();
	}
	NoticeTime -= DeltaTime;
	BusyTime -= DeltaTime;
	if (bMoveLocked && BusyTime <= 0.f && !bOpen)
	{
		bMoveLocked = false;
		if (APlayerController* Controller = Cast<APlayerController>(Cast<APawn>(GetOwner())->GetController()))
		{
			Controller->SetIgnoreMoveInput(false);
		}
	}
	TickKneel(DeltaTime);
	if (DrawTimer >= 0.f && !bOpen)
	{
		DrawTimer -= DeltaTime;
		if (DrawTimer < 0.f)
		{
			EndKneel();   // the weapon must not remember the kneeling animation as the unarmed one
			if (UAshfallWeaponComponent* Weapon = Weapons(); Weapon && StowedSlot != INDEX_NONE)
			{
				Weapon->EquipAny(StowedSlot);
			}
			StowedSlot = INDEX_NONE;
		}
	}
	FocusTimer -= DeltaTime;
	if (FocusTimer <= 0.f)
	{
		FocusTimer = 0.1f;
		FindFocus();
	}
}

// ---------------------------------------------------------------------------------------------- what is in front
void UAshfallInteractionComponent::FindFocus()
{
	Focus = nullptr;
	FocusLoot = nullptr;
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || bOpen || !UAshfallHealthComponent::IsAliveActor(Pawn))
	{
		return;
	}
	const FVector Here = Pawn->GetActorLocation();
	const FVector Look = FRotator(0.f, Pawn->GetControlRotation().Yaw, 0.f).Vector();
	float Best = BIG_NUMBER;
	auto Consider = [&](AActor* Actor, const FVector& Location, UActorComponent* Loot)
	{
		const float Distance = FVector::Dist2D(Here, Location);
		const float Ahead = FVector::DotProduct(Look, (Location - Here).GetSafeNormal2D());
		if (Distance > Reach || FMath::Abs(Here.Z - Location.Z) > 220.f || (Ahead < 0.1f && Distance > 90.f))
		{
			return;
		}
		const float Score = Distance - Ahead * 120.f;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(AshfallInteract), false, Pawn);
		Params.AddIgnoredActor(Actor);
		if (Score < Best && !GetWorld()->LineTraceTestByObjectType(Pawn->GetPawnViewLocation(),
			Location + FVector(0.f, 0.f, 15.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			Best = Score;
			Focus = Actor;
			FocusLocation = Location;
			FocusLoot = Loot;
		}
	};
	for (TActorIterator<AAshfallItemPickup> It(GetWorld()); It; ++It)
	{
		if (It->Stack.IsValid())
		{
			Consider(*It, It->GetActorLocation(), nullptr);
		}
	}
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		for (UActorComponent* Component : It->GetComponentsByInterface(UAshfallLootSourceInterface::StaticClass()))
		{
			if (*It != Pawn && IAshfallLootSourceInterface::Execute_CanBeLooted(Component))
			{
				Consider(*It, IAshfallLootSourceInterface::Execute_GetLootLocation(Component), Component);
			}
		}
	}
}

FText UAshfallInteractionComponent::GetFocusText() const
{
	if (UActorComponent* Loot = FocusLoot.Get())
	{
		return FText::Format(NSLOCTEXT("FI", "Search", "Search {0}"), IAshfallLootSourceInterface::Execute_GetLootName(Loot));
	}
	if (const AAshfallItemPickup* Pickup = Cast<AAshfallItemPickup>(Focus.Get()); Pickup && Pickup->Stack.IsValid())
	{
		return Pickup->Stack.Count > 1
			? FText::Format(NSLOCTEXT("FI", "PickUpMany", "Pick up {0} ({1})"), Pickup->Stack.Item->DisplayName, Pickup->Stack.Count)
			: FText::Format(NSLOCTEXT("FI", "PickUp", "Pick up {0}"), Pickup->Stack.Item->DisplayName);
	}
	return FText::GetEmpty();
}

void UAshfallInteractionComponent::ShowNotice(const FText& Text)
{
	Notice = Text;
	NoticeTime = 2.f;
	UE_LOG(LogFIInventory, Display, TEXT("[AshfallInv] %s"), *Text.ToString());
}

void UAshfallInteractionComponent::Sound(const UAshfallItemDefinition* Item) const
{
	if (Item && Item->Sound)
	{
		UAshfallAudioSubsystem::Play(this, Item->Sound, GetOwner()->GetActorLocation(), EAshfallSoundCategory::WeaponHandling, 0.6f);
	}
}

// ---------------------------------------------------------------------------------------------- F
void UAshfallInteractionComponent::Interact()
{
	if (bOpen || BusyTime > 0.f)
	{
		return;
	}
	FindFocus();
	if (UActorComponent* Loot = FocusLoot.Get())
	{
		Open(Loot);
	}
	else if (AAshfallItemPickup* Pickup = Cast<AAshfallItemPickup>(Focus.Get()))
	{
		PickUp(Pickup);
	}
}

void UAshfallInteractionComponent::PickUp(AAshfallItemPickup* Pickup)
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character || !Backpack)
	{
		return;
	}
	BusyTime = 0.85f;
	StowWeapon();
	if (APlayerController* Controller = Cast<APlayerController>(Character->GetController()); Controller && !bMoveLocked)
	{
		Controller->SetIgnoreMoveInput(true);
		bMoveLocked = true;
	}
	Character->GetCharacterMovement()->StopMovementImmediately();
	// turn to what is picked up
	Character->SetActorRotation(FRotator(0.f, (Pickup->GetActorLocation() - Character->GetActorLocation()).Rotation().Yaw, 0.f));
	if (UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance(); Anim && PickUpMontage)
	{
		Anim->Montage_Play(PickUpMontage, 1.5f);
	}
	FTimerHandle Handle;
	GetWorld()->GetTimerManager().SetTimer(Handle,
		FTimerDelegate::CreateUObject(this, &UAshfallInteractionComponent::Take, TWeakObjectPtr<AAshfallItemPickup>(Pickup)), 0.45f, false);
	DrawWeapon(0.9f);
}

void UAshfallInteractionComponent::Take(TWeakObjectPtr<AAshfallItemPickup> Pickup)
{
	AAshfallItemPickup* Item = Pickup.Get();
	if (!Item || !Item->Stack.IsValid() || !Backpack)
	{
		return;
	}
	FAshfallItemStack Stack = Item->Stack;
	const int32 Slot = Stack.Item->IsWeapon() ? FreeSlot() : INDEX_NONE;
	if (Slot != INDEX_NONE && Backpack->SetSlot(Slot, Stack))
	{
		Item->Consume();
	}
	else
	{
		const int32 Left = Backpack->Add(Stack);
		if (Left >= Stack.Count)
		{
			ShowNotice(NSLOCTEXT("FI", "NoRoom", "Not enough room"));
			return;
		}
		if (Left > 0)
		{
			Item->Stack.Count = Left;
		}
		else
		{
			Item->Consume();
		}
	}
	Sound(Stack.Item);
	ShowNotice(FText::Format(NSLOCTEXT("FI", "Got", "+ {0}"), Stack.Item->DisplayName));
}

// ---------------------------------------------------------------------------------------------- weapon in and out
void UAshfallInteractionComponent::StowWeapon()
{
	UAshfallWeaponComponent* Weapon = Weapons();
	if (Weapon && Weapon->GetEquippedSlot() != INDEX_NONE)
	{
		StowedSlot = Weapon->GetEquippedSlot();
		Weapon->Holster();
	}
	DrawTimer = -1.f;
}

void UAshfallInteractionComponent::DrawWeapon(float Delay)
{
	DrawTimer = StowedSlot != INDEX_NONE ? Delay : -1.f;
}

// ---------------------------------------------------------------------------------------------- kneeling
void UAshfallInteractionComponent::StartKneel()
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (!Mesh || !KneelAnim)
	{
		return;
	}
	if (!StandAnim)
	{
		if (const UAshfallWeaponComponent* Weapon = Weapons(); Weapon && Weapon->Loadout.Num())
		{
			for (const UAshfallWeaponDefinition* Definition : Weapon->Loadout)
			{
				if (Definition && Definition->CharRelaxedIdle)
				{
					StandAnim = Definition->CharRelaxedIdle;
					break;
				}
			}
		}
	}
	if (!bKneeling)
	{
		SavedAnimClass = Mesh->GetAnimClass();
		Mesh->SetAnimInstanceClass(UAshfallWeaponAnimInstance::StaticClass());
		bKneeling = true;
		Kneel = 0.f;
	}
}

void UAshfallInteractionComponent::TickKneel(float DeltaTime)
{
	if (!bKneeling)
	{
		return;
	}
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	UAshfallWeaponAnimInstance* Anim = Cast<UAshfallWeaponAnimInstance>(Character->GetMesh()->GetAnimInstance());
	Kneel = FMath::Clamp(Kneel + (bOpen ? DeltaTime : -DeltaTime) / KneelTime, 0.f, 1.f);
	if (!Anim || (!bOpen && Kneel <= 0.f))
	{
		EndKneel();
		return;
	}
	Anim->State.KneelPose = KneelAnim;
	Anim->State.StandPose = StandAnim;
	Anim->State.Kneel = Kneel;
}

void UAshfallInteractionComponent::EndKneel()
{
	if (!bKneeling)
	{
		return;
	}
	bKneeling = false;
	if (ACharacter* Character = Cast<ACharacter>(GetOwner()); Character && SavedAnimClass)
	{
		Character->GetMesh()->SetAnimInstanceClass(SavedAnimClass);
	}
}

// ---------------------------------------------------------------------------------------------- inventory screen
void UAshfallInteractionComponent::ToggleInventory()
{
	if (bOpen)
	{
		Close();
	}
	else
	{
		Open(nullptr);
	}
}

void UAshfallInteractionComponent::Open(UActorComponent* Source)
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	APlayerController* Controller = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	if (bOpen || !Controller || !Backpack || !UAshfallHealthComponent::IsAliveActor(Character))
	{
		return;
	}
	LootSource = Source;
	LootContainer = Source ? IAshfallLootSourceInterface::Execute_GetLootContainer(Source) : nullptr;
	FillGround();
	bOpen = true;
	Focus = nullptr;

	StowWeapon();
	Character->GetCharacterMovement()->StopMovementImmediately();
	if (Source)
	{
		const FVector To = IAshfallLootSourceInterface::Execute_GetLootLocation(Source) - Character->GetActorLocation();
		Character->SetActorRotation(FRotator(0.f, To.Rotation().Yaw, 0.f));
	}
	StartKneel();

	Widget = CreateWidget<UAshfallInventoryWidget>(Controller, UAshfallInventoryWidget::StaticClass());
	Widget->Interaction = this;
	Widget->AddToViewport(30);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Widget->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
	Controller->SetInputMode(Mode);
	Controller->SetShowMouseCursor(true);
	Controller->FlushPressedKeys();
	UE_LOG(LogFIInventory, Display, TEXT("[AshfallInv] open: %s, %d item(s) on the other side"), *GetOtherSideName().ToString(),
		GetOtherSide()->GetItems().Num());
}

void UAshfallInteractionComponent::Close()
{
	if (!bOpen)
	{
		return;
	}
	bOpen = false;
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (Widget)
	{
		Widget->RemoveFromParent();
		Widget = nullptr;
	}
	if (APlayerController* Controller = Cast<APlayerController>(Character->GetController()))
	{
		Controller->SetInputMode(FInputModeGameOnly());
		Controller->SetShowMouseCursor(false);
		Controller->FlushPressedKeys();
	}
	BusyTime = KneelTime;   // getting up
	DrawWeapon(KneelTime + 0.05f);
	Ground->Clear();
	Shown.Reset();
	LootContainer = nullptr;
	LootSource = nullptr;
	UE_LOG(LogFIInventory, Display, TEXT("[AshfallInv] closed"));
}

void UAshfallInteractionComponent::HandleDamaged(const FAshfallDamageInfo& Info)
{
	const UAshfallHealthComponent* Health = GetOwner()->FindComponentByClass<UAshfallHealthComponent>();
	if (bOpen && (bCloseWhenHurt || (Health && Health->IsDead())))
	{
		Close();
	}
}

UAshfallInventoryComponent* UAshfallInteractionComponent::GetOtherSide() const
{
	return LootContainer.IsValid() ? LootContainer.Get() : Ground.Get();
}

FText UAshfallInteractionComponent::GetOtherSideName() const
{
	return LootSource.IsValid()
		? FText::Format(NSLOCTEXT("FI", "Body", "{0} (body)"), IAshfallLootSourceInterface::Execute_GetLootName(LootSource.Get()))
		: NSLOCTEXT("FI", "Ground", "Ground");
}

void UAshfallInteractionComponent::FillGround()
{
	Ground->Clear();
	Shown.Reset();
	TArray<AAshfallItemPickup*> Near;
	const FVector Here = GetOwner()->GetActorLocation();
	for (TActorIterator<AAshfallItemPickup> It(GetWorld()); It; ++It)
	{
		if (It->Stack.IsValid() && FVector::Dist2D(Here, It->GetActorLocation()) < VicinityRadius
			&& FMath::Abs(Here.Z - It->GetActorLocation().Z) < 250.f)
		{
			Near.Add(*It);
		}
	}
	Near.Sort([&Here](const AAshfallItemPickup& A, const AAshfallItemPickup& B)
	{
		return FVector::DistSquared(Here, A.GetActorLocation()) < FVector::DistSquared(Here, B.GetActorLocation());
	});
	for (AAshfallItemPickup* Pickup : Near)
	{
		FAshfallItemStack Stack = Pickup->Stack;
		Stack.World = Pickup;
		bool bRotated = false;
		FIntPoint Cell;
		if (Ground->FindSpace(Stack.Item, Cell, bRotated) && Ground->Place(Stack, Cell, bRotated))
		{
			Shown.Add(Pickup);
		}
	}
}

void UAshfallInteractionComponent::SyncGround()
{
	for (int32 i = Shown.Num() - 1; i >= 0; --i)
	{
		AAshfallItemPickup* Pickup = Shown[i].Get();
		const FAshfallItemStack* Entry = Pickup ? Ground->GetItems().FindByPredicate(
			[Pickup](const FAshfallItemStack& Stack) { return Stack.World.Get() == Pickup; }) : nullptr;
		if (Entry)
		{
			Pickup->Stack.Count = Entry->Count;
			Pickup->Stack.Loaded = Entry->Loaded;
			continue;
		}
		if (Pickup)
		{
			Pickup->Consume();
		}
		Shown.RemoveAt(i);
	}
	// new on the ground: lay it down in front of the player
	TArray<FAshfallItemStack> Added = Ground->GetItems().FilterByPredicate([](const FAshfallItemStack& Stack) { return !Stack.World.IsValid(); });
	const AActor* Owner = GetOwner();
	for (const FAshfallItemStack& Stack : Added)
	{
		const FVector Offset = Owner->GetActorForwardVector() * FMath::FRandRange(55.f, 105.f)
			+ Owner->GetActorRightVector() * FMath::FRandRange(-55.f, 55.f);
		if (AAshfallItemPickup* Pickup = AAshfallItemPickup::SpawnAt(GetWorld(), Stack, Owner->GetActorLocation() + Offset,
			FMath::FRandRange(0.f, 360.f)))
		{
			Ground->SetWorld(Stack.Id, Pickup);
			Shown.Add(Pickup);
		}
	}
}

// ---------------------------------------------------------------------------------------------- moving things
int32 UAshfallInteractionComponent::FreeSlot() const
{
	for (int32 i = 0; Backpack && i < Backpack->WeaponSlots; ++i)
	{
		if (!Backpack->GetSlot(i).IsValid())
		{
			return i;
		}
	}
	return INDEX_NONE;
}

bool UAshfallInteractionComponent::Remove(const FAshfallItemRef& From, FAshfallItemStack& Out)
{
	if (!From.IsValid())
	{
		return false;
	}
	return From.Slot != INDEX_NONE ? From.Container->TakeSlot(From.Slot, Out) : From.Container->Remove(From.Id, Out);
}

void UAshfallInteractionComponent::PutBack(const FAshfallItemRef& From, const FAshfallItemStack& Stack)
{
	if (From.Slot != INDEX_NONE)
	{
		From.Container->SetSlot(From.Slot, Stack);
	}
	else if (!From.Container->Place(Stack, Stack.Cell, Stack.bRotated))
	{
		From.Container->Add(Stack);
	}
}

bool UAshfallInteractionComponent::Insert(const FAshfallItemStack& Stack, UAshfallInventoryComponent* To)
{
	if (!To || !Stack.IsValid())
	{
		return false;
	}
	if (To == Ground)
	{
		// never merged: every entry on the ground is one pickup
		FIntPoint Cell;
		bool bRotated = false;
		FAshfallItemStack Entry = Stack;
		Entry.World = nullptr;
		return To->FindSpace(Entry.Item, Cell, bRotated) && To->Place(Entry, Cell, bRotated);
	}
	FIntPoint Cell;
	bool bRotated = false;
	const bool bTopsUp = To->GetItems().ContainsByPredicate([&Stack](const FAshfallItemStack& Other)
	{
		return Other.Item == Stack.Item && Other.Count + Stack.Count <= Stack.Item->MaxStack;
	});
	if (!bTopsUp && !To->FindSpace(Stack.Item, Cell, bRotated))
	{
		return false;
	}
	FAshfallItemStack Entry = Stack;
	Entry.World = nullptr;
	return To->Add(Entry) == 0;
}

bool UAshfallInteractionComponent::MoveToCell(const FAshfallItemRef& From, UAshfallInventoryComponent* To, const FIntPoint& Cell, bool bRotated)
{
	const FAshfallItemStack Stack = From.Get();
	if (!Stack.IsValid() || !To)
	{
		return false;
	}
	bool bDone = false;
	if (From.Slot == INDEX_NONE && From.Container == To)
	{
		bDone = To->Move(From.Id, Cell, bRotated);
	}
	else
	{
		FAshfallItemStack Turned = Stack;
		Turned.bRotated = bRotated;
		const FAshfallItemStack* Under = To->FindAt(Cell);
		const bool bMerge = Under && Under->Item == Stack.Item && Under->Count < Stack.Item->MaxStack;
		if (!bMerge && !To->IsFree(Cell, Turned.Footprint()))
		{
			return false;
		}
		const int32 UnderId = bMerge ? Under->Id : 0;
		const int32 Room = bMerge ? Stack.Item->MaxStack - Under->Count : 0;
		FAshfallItemStack Taken;
		if (!Remove(From, Taken))
		{
			return false;
		}
		Taken.World = nullptr;
		if (bMerge)
		{
			const int32 Moved = FMath::Min(Room, Taken.Count);
			To->Consume(UnderId, -Moved);   // a negative amount pours into the stack
			Taken.Count -= Moved;
			if (Taken.Count > 0)
			{
				Taken.World = Stack.World;
				PutBack(From, Taken);
			}
			bDone = true;
		}
		else
		{
			bDone = To->Place(Taken, Cell, bRotated);
			if (!bDone)
			{
				PutBack(From, Taken);
			}
		}
	}
	if (bDone)
	{
		SyncGround();
		Sound(Stack.Item);
	}
	return bDone;
}

bool UAshfallInteractionComponent::MoveToSlot(const FAshfallItemRef& From, int32 Slot)
{
	const FAshfallItemStack Stack = From.Get();
	if (!Stack.IsValid() || !Stack.Item->IsWeapon() || !Backpack || Slot < 0 || Slot >= Backpack->WeaponSlots
		|| (From.Container == Backpack && From.Slot == Slot))
	{
		return false;
	}
	FAshfallItemStack Taken;
	if (!Remove(From, Taken))
	{
		return false;
	}
	// swap: what was in the slot goes where the new one came from
	FAshfallItemStack Old;
	if (Backpack->TakeSlot(Slot, Old))
	{
		const bool bPlaced = From.Slot != INDEX_NONE ? From.Container->SetSlot(From.Slot, Old)
			: From.Container->Place(Old, Taken.Cell, Taken.bRotated) || Insert(Old, From.Container.Get())
				|| Insert(Old, Backpack) || Insert(Old, Ground);
		if (!bPlaced)
		{
			Backpack->SetSlot(Slot, Old);
			PutBack(From, Taken);
			return false;
		}
	}
	Backpack->SetSlot(Slot, Taken);
	SyncGround();
	Sound(Stack.Item);
	return true;
}

bool UAshfallInteractionComponent::QuickMove(const FAshfallItemRef& From)
{
	const FAshfallItemStack Stack = From.Get();
	if (!Stack.IsValid() || !Backpack)
	{
		return false;
	}
	const bool bMine = From.Container == Backpack;
	if (!bMine && Stack.Item->IsWeapon() && FreeSlot() != INDEX_NONE)
	{
		return MoveToSlot(From, FreeSlot());
	}
	UAshfallInventoryComponent* To = bMine ? GetOtherSide() : Backpack.Get();
	FAshfallItemStack Taken;
	if (!Remove(From, Taken))
	{
		return false;
	}
	if (!Insert(Taken, To))
	{
		PutBack(From, Taken);
		ShowNotice(NSLOCTEXT("FI", "NoRoom", "Not enough room"));
		return false;
	}
	SyncGround();
	Sound(Stack.Item);
	return true;
}

bool UAshfallInteractionComponent::DropToGround(const FAshfallItemRef& From)
{
	const FAshfallItemStack Stack = From.Get();
	if (!Stack.IsValid() || From.Container == Ground)
	{
		return false;
	}
	FAshfallItemStack Taken;
	if (!Remove(From, Taken))
	{
		return false;
	}
	if (!Insert(Taken, Ground))
	{
		PutBack(From, Taken);
		return false;
	}
	SyncGround();
	Sound(Stack.Item);
	return true;
}

bool UAshfallInteractionComponent::Use(const FAshfallItemRef& From)
{
	const FAshfallItemStack Stack = From.Get();
	if (!Stack.IsValid())
	{
		return false;
	}
	if (Stack.Item->IsWeapon())
	{
		return From.Slot == INDEX_NONE && MoveToSlot(From, FreeSlot() != INDEX_NONE ? FreeSlot() : 0);
	}
	UAshfallHealthComponent* Health = GetOwner()->FindComponentByClass<UAshfallHealthComponent>();
	if (Stack.Item->GetEffectAmount(EAshfallItemStat::Health) <= 0.f || !Health || Health->GetHealth() >= Health->MaxHealth)
	{
		return false;
	}
	Health->Heal(Stack.Item->GetEffectAmount(EAshfallItemStat::Health));
	From.Container->Consume(From.Id, 1);
	SyncGround();
	Sound(Stack.Item);
	ShowNotice(FText::Format(NSLOCTEXT("FI", "Used", "Used {0}"), Stack.Item->DisplayName));
	return true;
}

bool UAshfallInteractionComponent::Rotate(const FAshfallItemRef& From)
{
	const FAshfallItemStack Stack = From.Get();
	if (!Stack.IsValid() || From.Slot != INDEX_NONE || Stack.Item->Size.X == Stack.Item->Size.Y)
	{
		return false;
	}
	// at the edge it slides inwards instead of refusing
	const FIntPoint Turned(Stack.Footprint().Y, Stack.Footprint().X);
	const FIntPoint Cell(FMath::Max(0, FMath::Min(Stack.Cell.X, From.Container->GridSize.X - Turned.X)),
		FMath::Max(0, FMath::Min(Stack.Cell.Y, From.Container->GridSize.Y - Turned.Y)));
	if (!From.Container->IsFree(Cell, Turned, From.Id) || !From.Container->Move(From.Id, Cell, !Stack.bRotated))
	{
		return false;
	}
	Sound(Stack.Item);
	return true;
}
