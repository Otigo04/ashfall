#include "Save/AshfallSaveSubsystem.h"

#include "Combat/AshfallHealthComponent.h"
#include "Core/AshfallGameState.h"
#include "Core/AshfallLog.h"
#include "Inventory/AshfallInventoryComponent.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Player/AshfallCharacter.h"
#include "Player/AshfallLifeState.h"
#include "Player/AshfallPlayerController.h"
#include "Player/AshfallPlayerState.h"
#include "Save/AshfallSaveGame.h"
#include "Save/AshfallSaveSettings.h"
#include "Survival/AshfallSurvivalStatsComponent.h"

#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "AshfallSave"

UAshfallSaveSubsystem* UAshfallSaveSubsystem::Get(const UWorld* World)
{
	return World ? World->GetSubsystem<UAshfallSaveSubsystem>() : nullptr;
}

bool UAshfallSaveSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

bool UAshfallSaveSubsystem::IsServer() const
{
	const UWorld* World = GetWorld();
	return World && World->GetNetMode() != NM_Client;
}

void UAshfallSaveSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	TearDownHandle = FWorldDelegates::OnWorldBeginTearDown.AddUObject(this, &UAshfallSaveSubsystem::OnTearDown);
}

void UAshfallSaveSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldBeginTearDown.Remove(TearDownHandle);
	Super::Deinitialize();
}

void UAshfallSaveSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!IsServer())
	{
		return;
	}
	EnsureLoaded();
	const float Minutes = UAshfallSaveSettings::Get()->AutosaveMinutes;
	if (Minutes > 0.f)
	{
		InWorld.GetTimerManager().SetTimer(AutosaveTimer, FTimerDelegate::CreateWeakLambda(this, [this]() { SaveNow(TEXT("autosave")); }),
			Minutes * 60.f, true);
	}
}

void UAshfallSaveSubsystem::OnTearDown(UWorld* InWorld)
{
	if (InWorld == GetWorld() && IsServer())
	{
		SaveNow(TEXT("world closes"));   // the host quits or travels: the bodies still exist
	}
}

// ---------------------------------------------------------------- slot

UAshfallSaveGame* UAshfallSaveSubsystem::EnsureLoaded()
{
	if (bLoadTried)
	{
		return Save;
	}
	bLoadTried = true;
	const FString Slot = UAshfallSaveSettings::Get()->SlotName;
	if (!UGameplayStatics::DoesSaveGameExist(Slot, 0))
	{
		UE_LOG(LogAshfall, Log, TEXT("Save: no slot '%s', this is a new world."), *Slot);
		return nullptr;
	}
	UAshfallSaveGame* Found = Cast<UAshfallSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
	if (!Found)
	{
		UE_LOG(LogAshfall, Error, TEXT("Save: slot '%s' exists but cannot be read; it is left alone and not used."), *Slot);
		bWritesBlocked = true;   // never overwrite what we could not read
		return nullptr;
	}
	if (Found->Version != AshfallSave::CurrentVersion)
	{
		UE_LOG(LogAshfall, Error, TEXT("Save: slot '%s' has version %d, this game reads version %d; it is left alone and not used."), *Slot, Found->Version, AshfallSave::CurrentVersion);
		bWritesBlocked = true;
		return nullptr;
	}
	const FString Map = UGameplayStatics::GetCurrentLevelName(GetWorld(), true);
	if (!Found->MapName.IsEmpty() && Found->MapName != Map)
	{
		UE_LOG(LogAshfall, Warning, TEXT("Save: slot '%s' was made in level '%s', this is '%s'; it is not used."), *Slot, *Found->MapName, *Map);
		return nullptr;
	}
	Save = Found;
	UE_LOG(LogAshfall, Log, TEXT("Save: loaded slot '%s' (%s)."), *Slot, *Describe());
	return Save;
}

FString UAshfallSaveSubsystem::Describe() const
{
	if (!Save)
	{
		return TEXT("nothing");
	}
	FString Players;
	for (const TPair<FString, FAshfallPlayerProfile>& Pair : Save->Profiles)
	{
		Players += FString::Printf(TEXT("%s%s %s %d items"), Players.IsEmpty() ? TEXT("") : TEXT(", "), *Pair.Key, Pair.Value.bAlive ? TEXT("alive") : TEXT("dead"), Pair.Value.Items.Num());
	}
	return FString::Printf(TEXT("saved %s, level %s, players: %s"), *Save->SavedAt.ToString(), *Save->MapName, Players.IsEmpty() ? TEXT("none") : *Players);
}

bool UAshfallSaveSubsystem::SaveNow(const TCHAR* Reason)
{
	if (!IsServer() || bWritesBlocked)
	{
		return false;
	}
	const AAshfallGameState* State = GetWorld()->GetGameState<AAshfallGameState>();
	if (State && State->IsGameOver())
	{
		return false;   // the run is over
	}
	if (!GetWorld()->GetGameState() || GetWorld()->GetGameState()->PlayerArray.IsEmpty())
	{
		return false;   // nobody is playing (a loading or entry world): nothing to keep, and an empty file must not replace a real one
	}
	EnsureLoaded();
	if (bWritesBlocked)
	{
		return false;
	}
	if (!Save)
	{
		Save = Cast<UAshfallSaveGame>(UGameplayStatics::CreateSaveGameObject(UAshfallSaveGame::StaticClass()));
	}
	Save->Version = AshfallSave::CurrentVersion;
	Save->SavedAt = FDateTime::Now();
	Save->MapName = UGameplayStatics::GetCurrentLevelName(GetWorld(), true);
	if (const AGameStateBase* Game = GetWorld()->GetGameState())
	{
		for (const APlayerState* PS : Game->PlayerArray)
		{
			const AController* Owner = PS ? Cast<AController>(PS->GetOwner()) : nullptr;
			if (Owner && !WaitingForProfile.Contains(Owner))
			{
				Save->Profiles.Add(GetPlayerKey(PS), CaptureProfile(Owner));
			}
		}
	}
	const FString Slot = UAshfallSaveSettings::Get()->SlotName;
	const bool bOk = UGameplayStatics::SaveGameToSlot(Save, Slot, 0);
	UE_LOG(LogAshfall, Log, TEXT("Save: %s (%s): %s"), bOk ? TEXT("written") : TEXT("FAILED"), Reason, *Describe());
	return bOk;
}

void UAshfallSaveSubsystem::DeleteSave()
{
	if (!IsServer())
	{
		return;
	}
	const FString Slot = UAshfallSaveSettings::Get()->SlotName;
	if (UGameplayStatics::DoesSaveGameExist(Slot, 0))
	{
		UGameplayStatics::DeleteGameInSlot(Slot, 0);
	}
	Save = nullptr;
	bLoadTried = true;
	UE_LOG(LogAshfall, Log, TEXT("Save: slot '%s' deleted."), *Slot);
}

void UAshfallSaveSubsystem::OnPlayerLeaving(AController* Player)
{
	if (!IsServer() || !Player)
	{
		return;
	}
	SaveNow(TEXT("a player leaves"));   // the leaver's body still exists and is part of the pass over all players
}

void UAshfallSaveSubsystem::OnGroupWiped()
{
	if (!IsServer())
	{
		return;
	}
	bWritesBlocked = true;
	if (UAshfallSaveSettings::Get()->bDeleteSaveOnGroupWipe)
	{
		DeleteSave();
	}
}

void UAshfallSaveSubsystem::Tell(const FText& Message) const
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AAshfallPlayerController* Controller = Cast<AAshfallPlayerController>(It->Get()))
		{
			Controller->Client_ShowNotice(Message);
		}
	}
}

// ---------------------------------------------------------------- profiles

FString UAshfallSaveSubsystem::GetPlayerKey(const APlayerState* Player) const
{
	if (!Player)
	{
		return FString();
	}
	const FUniqueNetIdRepl& Id = Player->GetUniqueId();
	if (Id.IsValid() && Id.GetType() != FName(TEXT("NULL")))
	{
		return Id.ToString();   // a real service (Steam): stable across sessions
	}
	// the NULL subsystem hands out a new random id every run; the guest name (Survivor1 ...) follows the join order
	return UAshfallSaveSettings::Get()->bKeyGuestsByName ? Player->GetPlayerName() : Id.ToString();
}

FAshfallPlayerProfile UAshfallSaveSubsystem::CaptureProfile(const AController* Player) const
{
	FAshfallPlayerProfile Profile;
	const AAshfallPlayerState* PS = Player ? Player->GetPlayerState<AAshfallPlayerState>() : nullptr;
	const AAshfallCharacter* Body = Player ? Cast<AAshfallCharacter>(Player->GetPawn()) : nullptr;
	Profile.Name = PS ? PS->GetPlayerName() : FString();
	Profile.bAlive = Body && PS && PS->GetLifeState() != EAshfallLifeState::Dead;
	if (!Profile.bAlive)
	{
		return Profile;
	}
	Profile.Location = Body->GetActorLocation();
	Profile.Yaw = Player->GetControlRotation().Yaw;
	if (const UAshfallHealthComponent* Health = Body->FindComponentByClass<UAshfallHealthComponent>())
	{
		Profile.Health = Health->GetHealth();
	}
	if (const UAshfallSurvivalStatsComponent* Stats = Body->FindComponentByClass<UAshfallSurvivalStatsComponent>())
	{
		Profile.Hunger = Stats->GetHunger();
		Profile.Thirst = Stats->GetThirst();
		Profile.Stamina = Stats->GetStamina();
	}
	if (const UAshfallInventoryComponent* Bag = Body->FindComponentByClass<UAshfallInventoryComponent>())
	{
		auto Store = [&Profile](const FAshfallItemStack& Stack, int32 EquipSlot)
		{
			if (Stack.IsValid())
			{
				FAshfallSavedItem Saved;
				Saved.Item = FSoftObjectPath(Stack.Item);
				Saved.Count = Stack.Count;
				Saved.Loaded = Stack.Loaded;
				Saved.Cell = Stack.Cell;
				Saved.bRotated = Stack.bRotated;
				Saved.EquipSlot = EquipSlot;
				Profile.Items.Add(Saved);
			}
		};
		for (const FAshfallItemStack& Stack : Bag->GetItems())
		{
			Store(Stack, -1);
		}
		for (int32 Slot = 0; Slot < Bag->GetEquipment().Num(); ++Slot)
		{
			Store(Bag->GetEquipment()[Slot], Slot);
		}
	}
	return Profile;
}

bool UAshfallSaveSubsystem::ApplyProfile(APlayerController* Player, const FAshfallPlayerProfile& Profile)
{
	AAshfallCharacter* Body = Player ? Cast<AAshfallCharacter>(Player->GetPawn()) : nullptr;
	if (!Body)
	{
		return false;
	}
	Body->SetActorLocation(Profile.Location, false, nullptr, ETeleportType::TeleportPhysics);
	Player->SetControlRotation(FRotator(0.f, Profile.Yaw, 0.f));
	if (UAshfallHealthComponent* Health = Body->FindComponentByClass<UAshfallHealthComponent>())
	{
		Health->RestoreHealth(Profile.Health);
	}
	if (UAshfallSurvivalStatsComponent* Stats = Body->FindComponentByClass<UAshfallSurvivalStatsComponent>())
	{
		Stats->RestoreVitals(Profile.Hunger, Profile.Thirst, Profile.Stamina);
	}
	if (UAshfallInventoryComponent* Bag = Body->FindComponentByClass<UAshfallInventoryComponent>())
	{
		TArray<FAshfallItemStack> Grid;
		TArray<FAshfallItemStack> Equipped;
		Equipped.SetNum(static_cast<int32>(EAshfallEquipSlot::Count));
		for (const FAshfallSavedItem& Saved : Profile.Items)
		{
			FAshfallItemStack Stack;
			Stack.Item = Cast<UAshfallItemDefinition>(Saved.Item.TryLoad());
			if (!Stack.Item)
			{
				UE_LOG(LogAshfall, Warning, TEXT("Save: item %s of %s cannot be loaded, skipped."), *Saved.Item.ToString(), *Profile.Name);
				continue;
			}
			Stack.Count = Saved.Count;
			Stack.Loaded = Saved.Loaded;
			Stack.Cell = Saved.Cell;
			Stack.bRotated = Saved.bRotated;
			if (Saved.EquipSlot >= 0)
			{
				if (Equipped.IsValidIndex(Saved.EquipSlot))
				{
					Equipped[Saved.EquipSlot] = Stack;
				}
			}
			else
			{
				Grid.Add(Stack);
			}
		}
		Bag->SetContent(Grid, Equipped);
	}
	UE_LOG(LogAshfall, Log, TEXT("Save: '%s' is back at %s with %d items."), *Profile.Name, *Profile.Location.ToCompactString(), Profile.Items.Num());
	return true;
}

void UAshfallSaveSubsystem::RestoreProfileWhenReady(APlayerController* Player)
{
	if (IsServer() && Player)
	{
		WaitingForProfile.Add(Player);
		TryRestore(Player, 0);
	}
}

void UAshfallSaveSubsystem::TryRestore(TWeakObjectPtr<APlayerController> Player, int32 Attempt)
{
	APlayerController* Controller = Player.Get();
	if (!Controller || !GetWorld())
	{
		return;
	}
	struct FDone
	{
		TSet<TWeakObjectPtr<const AController>>& Set;
		APlayerController* Who;
		bool bFinished = true;
		~FDone() { if (bFinished) { Set.Remove(Who); } }
	} Done{ WaitingForProfile, Controller };
	const APawn* Body = Controller->GetPawn();
	if (!Body || !Body->HasActorBegunPlay() || !Controller->PlayerState)
	{
		// the body is spawned during the login and starts play a little later (its start items are given then): wait for that
		if (Attempt < 100)
		{
			Done.bFinished = false;   // still waiting
			GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, Player, Attempt]() { TryRestore(Player, Attempt + 1); }));
		}
		return;
	}
	if (!EnsureLoaded())
	{
		return;
	}
	const FString Key = GetPlayerKey(Controller->PlayerState);
	const FAshfallPlayerProfile* Profile = Save->Profiles.Find(Key);
	if (!Profile)
	{
		UE_LOG(LogAshfall, Log, TEXT("Save: no profile for '%s', a new survivor."), *Key);
		return;
	}
	if (!Profile->bAlive)
	{
		UE_LOG(LogAshfall, Log, TEXT("Save: '%s' was dead when saved: starts again without gear."), *Key);
		return;
	}
	ApplyProfile(Controller, *Profile);
}

// ---------------------------------------------------------------- debug commands

#if !UE_BUILD_SHIPPING
#include "HAL/IConsoleManager.h"

static FAutoConsoleCommandWithWorld CmdSave(
	TEXT("Ashfall.Save"), TEXT("Server: writes the save now."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (UAshfallSaveSubsystem* Saves = UAshfallSaveSubsystem::Get(World))
		{
			Saves->SaveNow(TEXT("console"));
		}
	}));

static FAutoConsoleCommandWithWorld CmdDeleteSave(
	TEXT("Ashfall.DeleteSave"), TEXT("Server: deletes the save (the next start is a new world)."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (UAshfallSaveSubsystem* Saves = UAshfallSaveSubsystem::Get(World))
		{
			Saves->DeleteSave();
		}
	}));

static FAutoConsoleCommandWithWorld CmdDumpPlayers(
	TEXT("Ashfall.DumpPlayers"), TEXT("Logs what would be saved for every player right now."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		UAshfallSaveSubsystem* Saves = UAshfallSaveSubsystem::Get(World);
		if (!Saves || !World->GetGameState())
		{
			return;
		}
		for (const APlayerState* PS : World->GetGameState()->PlayerArray)
		{
			const AController* Owner = PS ? Cast<AController>(PS->GetOwner()) : nullptr;
			if (!Owner)
			{
				continue;
			}
			const FAshfallPlayerProfile Profile = Saves->CaptureProfile(Owner);
			UE_LOG(LogAshfall, Display, TEXT("DumpPlayers: %s key '%s' %s at %s health %.0f hunger %.0f thirst %.0f stamina %.0f, %d items"), *Profile.Name,
				*Saves->GetPlayerKey(PS), Profile.bAlive ? TEXT("alive") : TEXT("dead"), *Profile.Location.ToCompactString(), Profile.Health, Profile.Hunger,
				Profile.Thirst, Profile.Stamina, Profile.Items.Num());
			for (const FAshfallSavedItem& Item : Profile.Items)
			{
				UE_LOG(LogAshfall, Display, TEXT("DumpPlayers:   %s x%d loaded %d cell %d,%d%s slot %d"), *FPaths::GetBaseFilename(Item.Item.ToString()), Item.Count, Item.Loaded,
					Item.Cell.X, Item.Cell.Y, Item.bRotated ? TEXT(" rotated") : TEXT(""), Item.EquipSlot);
			}
		}
	}));

static FAutoConsoleCommandWithWorld CmdDumpSave(
	TEXT("Ashfall.DumpSave"), TEXT("Logs what the loaded save holds."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (UAshfallSaveSubsystem* Saves = UAshfallSaveSubsystem::Get(World))
		{
			UE_LOG(LogAshfall, Display, TEXT("DumpSave: %s"), *Saves->Describe());
		}
	}));
#endif

#undef LOCTEXT_NAMESPACE
