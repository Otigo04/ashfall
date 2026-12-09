// -AshfallTestInventory: pick up with F, the inventory with Tab (drag, turn with R, weapon slots, drop, use), reloading
// out of the backpack, and searching a body. Logs the content after every step.
#include "Combat/AshfallWeaponTestDriver.h"
#include "Combat/AshfallWeaponComponent.h"
#include "Combat/AshfallHealthComponent.h"
#include "Interaction/AshfallInteractionComponent.h"
#include "UI/AshfallInventoryWidget.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Inventory/AshfallItemPickup.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogFIInvTest, Log, All);

void AAshfallWeaponTestDriver::BuildInventory()
{
	ACharacter* Player = Cast<ACharacter>(Weapon->GetOwner());
	UAshfallInteractionComponent* Hands = Player->FindComponentByClass<UAshfallInteractionComponent>();
	ACharacter* Raider = FindEnemy(TEXT("Raider"));
	ACharacter* Marksman = FindEnemy(TEXT("Marksman"));
	if (!Hands || !Raider || !Marksman)
	{
		UE_LOG(LogFIInvTest, Error, TEXT("[AshfallInvTest] missing interaction component or enemies"));
		At(1.f, [] { FPlatformMisc::RequestExit(false); });
		return;
	}
	auto Describe = [](const FAshfallItemStack& Stack)
	{
		return FString::Printf(TEXT("%s x%d%s%s"), *Stack.Item->ShortName.ToString(), Stack.Count,
			Stack.Item->IsWeapon() ? *FString::Printf(TEXT(" [%d]"), Stack.Loaded) : TEXT(""), Stack.bRotated ? TEXT(" turned") : TEXT(""));
	};
	auto List = [Describe](const UAshfallInventoryComponent* Inventory)
	{
		FString Text;
		for (const FAshfallItemStack& Stack : Inventory->GetItems())
		{
			Text += FString::Printf(TEXT(" {%s @%d,%d}"), *Describe(Stack), Stack.Cell.X, Stack.Cell.Y);
		}
		return Text;
	};
	auto Log = [this, Hands, Player, Describe, List](const FString& Step)
	{
		const UAshfallInventoryComponent* Backpack = Hands->GetBackpack();
		int32 Pickups = 0;
		for (TActorIterator<AAshfallItemPickup> It(GetWorld()); It; ++It) { ++Pickups; }
		FString Slots;
		for (int32 i = 0; i < Backpack->WeaponSlots; ++i)
		{
			const FAshfallItemStack& Stack = Backpack->GetSlot(i);
			Slots += Stack.IsValid() ? FString::Printf(TEXT(" [%s]"), *Describe(Stack)) : FString(TEXT(" [-]"));
		}
		UE_LOG(LogFIInvTest, Display, TEXT("[AshfallInvTest] %s | open=%d hp=%.0f equipped=%d ammo=%d/%d pickups=%d\n[AshfallInvTest]    slots:%s\n[AshfallInvTest]    backpack:%s\n[AshfallInvTest]    other:%s"),
			*Step, Hands->IsOpen() ? 1 : 0, Player->FindComponentByClass<UAshfallHealthComponent>()->GetHealth(),
			Weapon->GetEquippedSlot(), Weapon->GetAmmo(), Weapon->GetReserve(), Pickups, *Slots, *List(Backpack),
			Hands->IsOpen() ? *List(Hands->GetOtherSide()) : TEXT(" -"));
	};
	auto Report = [this, Log](float When, const FString& Step) { At(When, [Log, Step] { Log(Step); }); };
	// keys that go through Slate to the focused widget, like a real keyboard
	auto SlateKey = [this](float When, FKey InKey)
	{
		At(When, [InKey]
		{
			const FKeyEvent Event(InKey, FModifierKeysState(), 0, false, 0, 0);
			FSlateApplication::Get().ProcessKeyDownEvent(Event);
			FSlateApplication::Get().ProcessKeyUpEvent(Event);
		});
	};
	// first entry of an item on a side
	auto Find = [Hands](bool bOther, const TCHAR* Short, FAshfallItemStack& Out)
	{
		const UAshfallInventoryComponent* Side = bOther ? Hands->GetOtherSide() : Hands->GetBackpack();
		for (const FAshfallItemStack& Stack : Side->GetItems())
		{
			if (Stack.Item->ShortName.ToString() == Short)
			{
				Out = Stack;
				return true;
			}
		}
		UE_LOG(LogFIInvTest, Warning, TEXT("[AshfallInvTest] no %s there"), Short);
		return false;
	};

	for (ACharacter* Enemy : { Raider, Marksman })
	{
		At(0.2f, [Enemy] { if (AController* AI = Enemy->GetController()) { AI->UnPossess(); } });
	}
	At(0.3f, [Player]
	{
		Player->SetActorLocation(Player->GetActorLocation() + Player->GetActorForwardVector() * 120.f, false, nullptr,
			ETeleportType::TeleportPhysics);
	});
	At(0.4f, [this] { APlayerController* C = GetWorld()->GetFirstPlayerController(); FRotator R = C->GetControlRotation(); R.Pitch = -22.f; C->SetControlRotation(R); });

	// ---- F
	Report(1.4f, TEXT("start"));
	Shot(1.5f, TEXT("inv_01_prompt"));
	View(1.9f, 70.f, 300.f);
	Tap(2.f, EKeys::F);
	Shot(2.45f, TEXT("inv_02_pickup"));
	Shot(2.8f, TEXT("inv_03_pickup"));
	Report(3.4f, TEXT("after first F"));
	Tap(3.5f, EKeys::F);
	Report(4.9f, TEXT("after second F"));
	GameView(5.f);

	// ---- hurt, then Tab
	At(5.2f, [Player] { UGameplayStatics::ApplyDamage(Player, 40.f, nullptr, nullptr, nullptr); });
	Tap(5.6f, EKeys::Tab);
	Report(6.6f, TEXT("Tab"));
	Shot(6.8f, TEXT("inv_04_open"));
	At(6.9f, [Hands, Find]
	{
		FAshfallItemStack Roll;
		if (UAshfallInventoryWidget* Screen = Hands->GetWidget(); Screen && Find(false, TEXT("Bandage"), Roll))
		{
			Screen->UsePressed(Screen->CellCenter(EAshfallZone::Backpack, Roll.Cell));
		}
	});
	Report(6.95f, TEXT("bandage used while hurt"));
	View(7.f, 90.f, 330.f);
	Shot(7.7f, TEXT("inv_05_kneel_side"));
	View(8.f, 160.f, 330.f);
	Shot(8.7f, TEXT("inv_06_kneel_front"));
	Film(9.f, TEXT("kneel"), 8, 0.3f);
	View(8.95f, 90.f, 360.f);
	At(8.96f, [this] { ViewLift = -35.f; });
	GameView(11.5f);
	At(11.5f, [this] { ViewLift = 0.f; });

	// ---- drag the SMG from the ground into the backpack, turning it on the way
	At(12.50f, [Hands, Find]
	{
		FAshfallItemStack Gun;
		if (UAshfallInventoryWidget* Screen = Hands->GetWidget(); Screen && Find(true, TEXT("MP5"), Gun))
		{
			Screen->PointerDown(Screen->CellCenter(EAshfallZone::Other, Gun.Cell), false);
			Screen->PointerMove(Screen->CellCenter(EAshfallZone::Backpack, FIntPoint(2, 4)));
		}
	});
	Shot(12.90f, TEXT("inv_07_drag"));
	SlateKey(13.30f, EKeys::R);
	At(13.50f, [Hands] { if (UAshfallInventoryWidget* Screen = Hands->GetWidget()) { Screen->PointerMove(Screen->CellCenter(EAshfallZone::Backpack, FIntPoint(5, 3))); } });
	Shot(13.80f, TEXT("inv_08_drag_turned"));
	At(14.20f, [Hands] { if (UAshfallInventoryWidget* Screen = Hands->GetWidget()) { Screen->PointerUp(Screen->CellCenter(EAshfallZone::Backpack, FIntPoint(5, 3))); } });
	Report(14.50f, TEXT("SMG dragged in, turned with R"));
	Shot(14.60f, TEXT("inv_09_placed"));
	// R over an item turns it where it lies
	At(14.90f, [Hands, Find]
	{
		FAshfallItemStack Gun;
		if (UAshfallInventoryWidget* Screen = Hands->GetWidget(); Screen && Find(false, TEXT("MP5"), Gun))
		{
			Screen->PointerMove(Screen->CellCenter(EAshfallZone::Backpack, Gun.Cell));
		}
	});
	SlateKey(15.10f, EKeys::R);
	Report(15.40f, TEXT("R on the item"));

	// ---- weapon out of slot 1, the other one from the backpack into it
	At(15.70f, [Hands]
	{
		if (UAshfallInventoryWidget* Screen = Hands->GetWidget())
		{
			Screen->PointerDown(Screen->CellCenter(EAshfallZone::Slot0, FIntPoint::ZeroValue), false);
			Screen->PointerUp(Screen->CellCenter(EAshfallZone::Backpack, FIntPoint(1, 6)));
		}
	});
	Report(16.00f, TEXT("pistol out of weapon slot 1"));
	At(16.30f, [Hands, Find]
	{
		FAshfallItemStack Gun;
		if (UAshfallInventoryWidget* Screen = Hands->GetWidget(); Screen && Find(false, TEXT("MP5"), Gun))
		{
			Screen->PointerDown(Screen->CellCenter(EAshfallZone::Backpack, Gun.Cell), false);
			Screen->PointerUp(Screen->CellCenter(EAshfallZone::Slot0, FIntPoint::ZeroValue));
		}
	});
	Report(16.60f, TEXT("second SMG into weapon slot 1"));
	// ---- drop a stack into the middle, then use the bandage
	At(16.90f, [Hands, Find]
	{
		FAshfallItemStack Rounds;
		if (UAshfallInventoryWidget* Screen = Hands->GetWidget(); Screen && Find(false, TEXT("9x19"), Rounds))
		{
			Screen->PointerDown(Screen->CellCenter(EAshfallZone::Backpack, Rounds.Cell), false);
			Screen->PointerMove(FVector2D(900.f, 500.f));
		}
	});
	Shot(17.20f, TEXT("inv_10_drop"));
	At(17.50f, [Hands] { if (UAshfallInventoryWidget* Screen = Hands->GetWidget()) { Screen->PointerUp(FVector2D(900.f, 500.f)); } });
	Report(17.80f, TEXT("one stack dropped"));
	At(18.10f, [Hands, Find]
	{
		FAshfallItemStack Roll;
		if (UAshfallInventoryWidget* Screen = Hands->GetWidget(); Screen && Find(false, TEXT("Bandage"), Roll))
		{
			Screen->UsePressed(Screen->CellCenter(EAshfallZone::Backpack, Roll.Cell));
		}
	});
	Report(18.40f, TEXT("bandage used"));
	Shot(18.50f, TEXT("inv_11_after"));
	SlateKey(18.90f, EKeys::Tab);
	Report(19.90f, TEXT("closed with Tab"));
	Shot(20.30f, TEXT("inv_12_closed"));

	// ---- shoot and reload: the rounds come out of the backpack
	At(20.50f, [this] { APlayerController* C = GetWorld()->GetFirstPlayerController(); FRotator R = C->GetControlRotation(); R.Pitch = 0.f; C->SetControlRotation(R); });
	At(20.70f, [this] { Weapon->PressFire(); });
	At(21.40f, [this] { Weapon->ReleaseFire(); });
	Report(21.90f, TEXT("fired"));
	At(22.00f, [this] { Weapon->Reload(); });
	Report(25.50f, TEXT("reloaded"));
	At(25.55f, [this] { Weapon->PressFire(); });
	At(25.65f, [this] { Weapon->ReleaseFire(); });

	// ---- a body
	At(25.70f, [Player, Raider]
	{
		Raider->SetActorLocation(Player->GetActorLocation() + Player->GetActorForwardVector() * 230.f, false, nullptr,
			ETeleportType::TeleportPhysics);
	});
	At(26.10f, [Raider] { UGameplayStatics::ApplyDamage(Raider, 100000.f, nullptr, nullptr, nullptr); });
	At(29.00f, [this, Player, Raider]
	{
		// step up to the body
		const FVector Body = Raider->GetMesh()->GetSocketLocation(TEXT("pelvis"));
		const FVector From = Player->GetActorLocation();
		const FVector Towards = (Body - From).GetSafeNormal2D();
		Player->SetActorLocation(FVector(Body.X, Body.Y, From.Z) - Towards * 150.f, false, nullptr, ETeleportType::TeleportPhysics);
		APlayerController* C = GetWorld()->GetFirstPlayerController();
		C->SetControlRotation(FRotator(-30.f, Towards.Rotation().Yaw, 0.f));
	});
	At(29.90f, [Hands] { UE_LOG(LogFIInvTest, Display, TEXT("[AshfallInvTest] prompt at the body: %s"), *Hands->GetFocusText().ToString()); });
	Shot(30.00f, TEXT("inv_13_body_prompt"));
	At(30.50f, [Hands, Raider]
	{
		for (UActorComponent* Component : Raider->GetComponentsByInterface(UAshfallLootSourceInterface::StaticClass()))
		{
			Hands->Open(Component);
		}
	});
	Report(31.50f, TEXT("searching the body"));
	Shot(31.70f, TEXT("inv_14_body"));
	View(31.90f, 90.f, 360.f);
	Shot(32.50f, TEXT("inv_15_body_side"));
	GameView(32.80f);
	for (int32 i = 0; i < 4; ++i)
	{
		At(33.30f + i * 0.3f, [Hands]
		{
			if (UAshfallInventoryWidget* Screen = Hands->GetWidget(); Screen && Hands->GetOtherSide()->GetItems().Num())
			{
				Screen->PointerDown(Screen->CellCenter(EAshfallZone::Other, Hands->GetOtherSide()->GetItems()[0].Cell), true);
			}
		});
	}
	Report(34.70f, TEXT("taken everything"));
	Shot(34.90f, TEXT("inv_16_taken"));
	SlateKey(35.30f, EKeys::Tab);
	// ---- the gun the Raider dropped
	At(36.30f, [this, Player]
	{
		for (TActorIterator<AAshfallItemPickup> It(GetWorld()); It; ++It)
		{
			if (It->GetAttachParentActor())
			{
				const FVector At = It->GetActorLocation();
				const FVector Towards = (At - Player->GetActorLocation()).GetSafeNormal2D();
				Player->SetActorLocation(FVector(At.X, At.Y, Player->GetActorLocation().Z) - Towards * 110.f, false, nullptr,
					ETeleportType::TeleportPhysics);
				GetWorld()->GetFirstPlayerController()->SetControlRotation(FRotator(-30.f, Towards.Rotation().Yaw, 0.f));
				UE_LOG(LogFIInvTest, Display, TEXT("[AshfallInvTest] dropped gun found: %s [%d]"), *It->Stack.Item->ShortName.ToString(), It->Stack.Loaded);
				break;
			}
		}
	});
	Tap(37.10f, EKeys::Tab);
	Report(37.90f, TEXT("Tab next to the dropped gun"));
	Shot(38.00f, TEXT("inv_17_dropped_gun"));
	At(38.50f, [Hands] { Hands->Close(); });
	Report(39.50f, TEXT("end"));
	At(40.00f, [] { FPlatformMisc::RequestExit(false); });
	Steps.StableSort([](const FStep& A, const FStep& B) { return A.Time < B.Time; });
}
