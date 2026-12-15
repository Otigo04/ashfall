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
#include "Building/AshfallBarricadeSlot.h"
#include "Building/AshfallBuildPiece.h"
#include "Building/AshfallBuildPieceDefinition.h"
#include "Inventory/AshfallContainerComponent.h"
#include "Inventory/AshfallItemPickup.h"
#include "Inventory/AshfallLootContainer.h"
#include "EngineUtils.h"
#include "Save/AshfallSaveable.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "AI/AshfallEnemyCharacter.h"
#include "Zombie/AshfallZombieCharacter.h"
#include "Zombie/AshfallZombieDefinition.h"
#include "Zombie/AshfallZombiePopulation.h"
#include "GameplayTagContainer.h"
#include "Components/CapsuleComponent.h"

#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "AshfallSave"

namespace
{
	FAshfallSavedItem ToSaved(const FAshfallItemStack& Stack, int32 EquipSlot = -1)
	{
		FAshfallSavedItem Saved;
		Saved.Item = FSoftObjectPath(Stack.Item);
		Saved.Count = Stack.Count;
		Saved.Loaded = Stack.Loaded;
		Saved.Cell = Stack.Cell;
		Saved.bRotated = Stack.bRotated;
		Saved.EquipSlot = EquipSlot;
		return Saved;
	}

	/** An invalid stack (Item null) if the definition cannot be loaded any more. */
	FAshfallItemStack FromSaved(const FAshfallSavedItem& Saved)
	{
		FAshfallItemStack Stack;
		Stack.Item = Cast<UAshfallItemDefinition>(Saved.Item.TryLoad());
		if (Stack.Item)
		{
			Stack.Count = Saved.Count;
			Stack.Loaded = Saved.Loaded;
			Stack.Cell = Saved.Cell;
			Stack.bRotated = Saved.bRotated;
		}
		return Stack;
	}

	TArray<FAshfallSavedItem> SaveGrid(const UAshfallInventoryComponent* Bag)
	{
		TArray<FAshfallSavedItem> Out;
		if (Bag)
		{
			for (const FAshfallItemStack& Stack : Bag->GetItems())
			{
				if (Stack.IsValid())
				{
					Out.Add(ToSaved(Stack));
				}
			}
		}
		return Out;
	}

	void LoadGrid(UAshfallInventoryComponent* Bag, const TArray<FAshfallSavedItem>& Saved)
	{
		if (!Bag)
		{
			return;
		}
		TArray<FAshfallItemStack> Grid;
		for (const FAshfallSavedItem& Item : Saved)
		{
			const FAshfallItemStack Stack = FromSaved(Item);
			if (Stack.IsValid())
			{
				Grid.Add(Stack);
			}
		}
		Bag->SetContent(Grid, TArray<FAshfallItemStack>());
	}
}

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
	if (UWorld* World = GetWorld())
	{
		SpawnHandle = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &UAshfallSaveSubsystem::OnActorSpawned));
	}
}

void UAshfallSaveSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldBeginTearDown.Remove(TearDownHandle);
	if (UWorld* World = GetWorld())
	{
		World->RemoveOnActorSpawnedHandler(SpawnHandle);
	}
	Super::Deinitialize();
}

void UAshfallSaveSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!IsServer())
	{
		return;
	}
	if (EnsureLoaded())
	{
		// one tick later: while the world is still starting, a piece that is spawned has not begun play yet (no chest, no boards)
		InWorld.GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]() { RestoreWorld(); }));
	}
	const float Minutes = UAshfallSaveSettings::Get()->AutosaveMinutes;
	if (Minutes > 0.f)
	{
		InWorld.GetTimerManager().SetTimer(AutosaveTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
			{
				if (SaveNow(TEXT("autosave")))
				{
					Tell(LOCTEXT("Autosaved", "Game saved"));
				}
			}),
			Minutes * 60.f, true);
	}
}

void UAshfallSaveSubsystem::OnActorSpawned(AActor* Actor)
{
	if (Actor && Cast<IAshfallSaveable>(Actor))
	{
		SpawnedSaveables.Add(Actor);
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
	return FString::Printf(TEXT("saved %s, level %s, players: %s; world: %s"), *Save->SavedAt.ToString(), *Save->MapName, Players.IsEmpty() ? TEXT("none") : *Players,
		Save->bHasWorld ? *FString::Printf(TEXT("%d pieces, %d boards, %d containers, %d items on the ground, %d zombies, %d enemies, %d other actors, %.1f h"), Save->Pieces.Num(), Save->Slots.Num(), Save->Containers.Num(), Save->Pickups.Num(), Save->Zombies.Num(), Save->Enemies.Num(), Save->Actors.Num(), Save->TimeOfDayHours) : TEXT("not saved"));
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
	CaptureWorld(*Save);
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

// ---------------------------------------------------------------- world

void UAshfallSaveSubsystem::CaptureWorld(UAshfallSaveGame& Into) const
{
	UWorld* World = GetWorld();
	Into.Pieces.Reset();
	Into.Slots.Reset();
	Into.Containers.Reset();
	Into.Pickups.Reset();

	TMap<const AAshfallBuildPiece*, int32> Index;
	TArray<const AAshfallBuildPiece*> Standing;
	for (TActorIterator<AAshfallBuildPiece> It(World); It; ++It)
	{
		if (It->IsStanding() && It->GetDefinition())
		{
			Index.Add(*It, Standing.Num());
			Standing.Add(*It);
		}
	}
	for (const AAshfallBuildPiece* Piece : Standing)
	{
		FAshfallSavedPiece Saved;
		Saved.Definition = FSoftObjectPath(Piece->GetDefinition());
		Saved.LevelName = Piece->WasBuiltInGame() ? FName(NAME_None) : Piece->GetFName();
		Saved.Transform = Piece->GetActorTransform();
		Saved.InwardAngle = Piece->GetInwardAngle();
		Saved.bOnGround = Piece->IsOnGround();
		Saved.Health = Piece->GetHealth();
		Saved.bOpen = Piece->IsOpen();
		const TArray<TWeakObjectPtr<AAshfallBuildPiece>>& Below = Piece->GetSupportedBy();
		for (int32 Joint = 0; Joint < Below.Num(); ++Joint)
		{
			const int32* Found = Below[Joint].IsValid() ? Index.Find(Below[Joint].Get()) : nullptr;
			if (Found)
			{
				Saved.Supports.Add(*Found);
				Saved.SupportSteps.Add(Piece->GetSupportSteps().IsValidIndex(Joint) ? Piece->GetSupportSteps()[Joint] : 0);
			}
		}
		if (const AAshfallLootContainer* Chest = Piece->GetStorage())
		{
			Saved.StorageItems = SaveGrid(Chest->GetContents());
		}
		Into.Pieces.Add(Saved);
	}

	for (TActorIterator<AAshfallBarricadeSlot> It(World); It; ++It)
	{
		FAshfallSavedSlot Saved;
		Saved.Layers = It->GetLayerCount();
		Saved.LayerHealth = It->GetLayerHealth();
		const AAshfallBuildPiece* Owner = Cast<AAshfallBuildPiece>(It->GetOwner());
		if (Owner)
		{
			const int32* PieceIndex = Index.Find(Owner);
			const int32 Opening = Owner->GetOpeningSlots().IndexOfByPredicate([Slot = *It](const TWeakObjectPtr<AActor>& Other) { return Other.Get() == Slot; });
			if (!PieceIndex || Opening == INDEX_NONE)
			{
				continue;
			}
			Saved.PieceIndex = *PieceIndex;
			Saved.OpeningIndex = Opening;
		}
		else
		{
			Saved.LevelName = It->GetFName();
		}
		if (Saved.Layers > 0 || Saved.PieceIndex < 0)
		{
			Into.Slots.Add(Saved);
		}
	}

	for (TActorIterator<AAshfallLootContainer> It(World); It; ++It)
	{
		if (It->IsStorage() || !It->GetContents())
		{
			continue;   // a chest goes with its piece
		}
		FAshfallSavedContainer Saved;
		Saved.bDeathBag = It->IsDeathBag();
		Saved.LevelName = Saved.bDeathBag ? FName(NAME_None) : It->GetFName();
		Saved.Transform = It->GetActorTransform();
		Saved.Items = SaveGrid(It->GetContents());
		Into.Containers.Add(Saved);
	}

	for (TActorIterator<AAshfallItemPickup> It(World); It; ++It)
	{
		if (It->IsCarried() || !It->Stack.IsValid())
		{
			continue;
		}
		FAshfallSavedPickup Saved;
		Saved.LevelName = It->IsLevelPlaced() ? It->GetFName() : FName(NAME_None);
		Saved.Transform = It->GetActorTransform();
		Saved.Item = ToSaved(It->Stack);
		Into.Pickups.Add(Saved);
	}

	// zombies and enemies
	Into.Populations.Reset();
	Into.Zombies.Reset();
	Into.Enemies.Reset();
	for (TActorIterator<AAshfallZombiePopulation> It(World); It; ++It)
	{
		if (It->IsPlanned())
		{
			FAshfallSavedPopulation Saved;
			Saved.LevelName = It->GetFName();
			It->ExportPlan(Saved.Floors, Saved.MixIndices);
			Into.Populations.Add(Saved);
		}
	}
	for (TActorIterator<AAshfallZombieCharacter> It(World); It; ++It)
	{
		const UAshfallHealthComponent* Health = It->FindComponentByClass<UAshfallHealthComponent>();
		if (It->IsZombieDead() || !It->GetDefinition() || !Health || Health->IsDead())
		{
			continue;
		}
		FAshfallSavedZombie Saved;
		Saved.Definition = FSoftObjectPath(It->GetDefinition());
		Saved.Floor = It->GetFloorPoint();
		Saved.Yaw = It->GetActorRotation().Yaw;
		Saved.Health = Health->GetHealth();
		Into.Zombies.Add(Saved);
	}
	for (TActorIterator<AAshfallEnemyCharacter> It(World); It; ++It)
	{
		const UAshfallHealthComponent* Health = It->FindComponentByClass<UAshfallHealthComponent>();
		if (!Health || Health->IsDead())
		{
			continue;
		}
		FAshfallSavedEnemy Saved;
		Saved.LevelName = It->GetFName();
		Saved.Location = It->GetActorLocation();
		Saved.Yaw = It->GetActorRotation().Yaw;
		Saved.Health = Health->GetHealth();
		Into.Enemies.Add(Saved);
	}

	// time, weather, quest
	if (const AAshfallGameState* State = World->GetGameState<AAshfallGameState>())
	{
		Into.TimeOfDayHours = State->GetTimeOfDayHours();
		Into.Weather = State->GetWeatherState().GetTagName();
		Into.QuestStage = State->GetSharedQuestStage();
	}
	Into.bHasWorld = true;
	CaptureActors(Into);
}

void UAshfallSaveSubsystem::RestoreWorld()
{
	UWorld* World = GetWorld();
	if (!Save || !Save->bHasWorld || !World)
	{
		return;
	}

	// pieces: the ones of the level are found by name (and go if they are not in the save: they fell or were taken down)
	TMap<FName, AAshfallBuildPiece*> InLevel;
	for (TActorIterator<AAshfallBuildPiece> It(World); It; ++It)
	{
		if (!It->WasBuiltInGame())
		{
			InLevel.Add(It->GetFName(), *It);
		}
	}
	TArray<AAshfallBuildPiece*> Actors;
	Actors.Init(nullptr, Save->Pieces.Num());
	int32 Spawned = 0;
	for (int32 i = 0; i < Save->Pieces.Num(); ++i)
	{
		const FAshfallSavedPiece& Saved = Save->Pieces[i];
		if (!Saved.LevelName.IsNone())
		{
			AAshfallBuildPiece** Found = InLevel.Find(Saved.LevelName);
			Actors[i] = Found ? *Found : nullptr;
			if (Found)
			{
				InLevel.Remove(Saved.LevelName);
			}
			continue;
		}
		UAshfallBuildPieceDefinition* Definition = Cast<UAshfallBuildPieceDefinition>(Saved.Definition.TryLoad());
		if (!Definition)
		{
			UE_LOG(LogAshfall, Warning, TEXT("Save: piece %s cannot be loaded, skipped."), *Saved.Definition.ToString());
			continue;
		}
		Actors[i] = AAshfallBuildPiece::SpawnRestored(World, Definition, Saved.Transform, Saved.InwardAngle, Saved.bOnGround);
		++Spawned;
	}
	for (const TPair<FName, AAshfallBuildPiece*>& Gone : InLevel)
	{
		Gone.Value->Destroy();
	}
	for (int32 i = 0; i < Save->Pieces.Num(); ++i)
	{
		AAshfallBuildPiece* Piece = Actors[i];
		const FAshfallSavedPiece& Saved = Save->Pieces[i];
		if (!Piece)
		{
			continue;
		}
		if (Saved.LevelName.IsNone())
		{
			TArray<AAshfallBuildPiece*> Below;
			TArray<int32> Steps;
			for (int32 Joint = 0; Joint < Saved.Supports.Num(); ++Joint)
			{
				if (Actors.IsValidIndex(Saved.Supports[Joint]) && Actors[Saved.Supports[Joint]])
				{
					Below.Add(Actors[Saved.Supports[Joint]]);
					Steps.Add(Saved.SupportSteps.IsValidIndex(Joint) ? Saved.SupportSteps[Joint] : 0);
				}
			}
			Piece->RestoreSupports(Below, Steps);
		}
		Piece->RestoreState(Saved.Health, Saved.bOpen);
		if (AAshfallLootContainer* Chest = Piece->GetStorage())
		{
			LoadGrid(Chest->GetContents(), Saved.StorageItems);
		}
	}
	AAshfallBuildPiece::RecheckSupport(World);

	// boards
	TMap<FName, AAshfallBarricadeSlot*> LevelSlots;
	for (TActorIterator<AAshfallBarricadeSlot> It(World); It; ++It)
	{
		if (!Cast<AAshfallBuildPiece>(It->GetOwner()))
		{
			LevelSlots.Add(It->GetFName(), *It);
		}
	}
	for (const FAshfallSavedSlot& Saved : Save->Slots)
	{
		AAshfallBarricadeSlot* Slot = nullptr;
		if (Saved.PieceIndex >= 0)
		{
			const AAshfallBuildPiece* Owner = Actors.IsValidIndex(Saved.PieceIndex) ? Actors[Saved.PieceIndex] : nullptr;
			if (Owner && Owner->GetOpeningSlots().IsValidIndex(Saved.OpeningIndex))
			{
				Slot = Cast<AAshfallBarricadeSlot>(Owner->GetOpeningSlots()[Saved.OpeningIndex].Get());
			}
		}
		else if (AAshfallBarricadeSlot** Found = LevelSlots.Find(Saved.LevelName))
		{
			Slot = *Found;
		}
		if (Slot)
		{
			Slot->RestoreLayers(Saved.Layers, Saved.LayerHealth);
		}
	}

	// containers: what was rolled at the start of this world is replaced by what the save holds
	TMap<FName, AAshfallLootContainer*> Crates;
	for (TActorIterator<AAshfallLootContainer> It(World); It; ++It)
	{
		if (It->IsLevelPlaced())
		{
			Crates.Add(It->GetFName(), *It);
		}
	}
	for (const FAshfallSavedContainer& Saved : Save->Containers)
	{
		if (Saved.bDeathBag)
		{
			if (AAshfallLootContainer* Bag = AAshfallLootContainer::SpawnEmptyDeathBag(World, Saved.Transform))
			{
				LoadGrid(Bag->GetContents(), Saved.Items);
			}
		}
		else if (AAshfallLootContainer** Found = Crates.Find(Saved.LevelName))
		{
			LoadGrid((*Found)->GetContents(), Saved.Items);
		}
	}

	// items on the ground
	TMap<FName, AAshfallItemPickup*> Lying;
	for (TActorIterator<AAshfallItemPickup> It(World); It; ++It)
	{
		if (It->IsLevelPlaced() && !It->IsCarried())
		{
			Lying.Add(It->GetFName(), *It);
		}
	}
	for (const FAshfallSavedPickup& Saved : Save->Pickups)
	{
		const FAshfallItemStack Stack = FromSaved(Saved.Item);
		if (!Stack.IsValid())
		{
			continue;
		}
		if (!Saved.LevelName.IsNone())
		{
			if (AAshfallItemPickup** Found = Lying.Find(Saved.LevelName))
			{
				(*Found)->RestoreStack(Stack);
				Lying.Remove(Saved.LevelName);
			}
		}
		else
		{
			AAshfallItemPickup::SpawnAt(World, Stack, Saved.Transform.GetLocation(), Saved.Transform.Rotator().Yaw);
		}
	}
	for (const TPair<FName, AAshfallItemPickup*>& Taken : Lying)
	{
		Taken.Value->Destroy();   // somebody picked it up
	}
	// zombies: the plan of every population comes back as it was (nothing is rolled again), living zombies stand up where they were
	for (const FAshfallSavedPopulation& Saved : Save->Populations)
	{
		for (TActorIterator<AAshfallZombiePopulation> It(World); It; ++It)
		{
			if (It->GetFName() == Saved.LevelName)
			{
				It->ImportPlan(Saved.Floors, Saved.MixIndices);
			}
		}
	}
	if (Save->Populations.Num() || Save->Zombies.Num())
	{
		for (TActorIterator<AAshfallZombieCharacter> It(World); It; ++It)
		{
			if (!It->IsZombieDead())
			{
				It->Destroy();   // the ones of the new world; the saved ones replace them
			}
		}
		TArray<TWeakObjectPtr<AAshfallZombieCharacter>> Made;
		for (const FAshfallSavedZombie& Saved : Save->Zombies)
		{
			UAshfallZombieDefinition* Definition = Cast<UAshfallZombieDefinition>(Saved.Definition.TryLoad());
			if (Definition && AAshfallZombieCharacter::Spawn(World, Definition, Saved.Floor, Saved.Yaw, Made))
			{
				if (UAshfallHealthComponent* Health = Made.Last()->FindComponentByClass<UAshfallHealthComponent>())
				{
					Health->RestoreHealth(Saved.Health);
				}
			}
		}
	}
	if (Save->Enemies.Num())
	{
		TMap<FName, const FAshfallSavedEnemy*> Alive;
		for (const FAshfallSavedEnemy& Saved : Save->Enemies)
		{
			Alive.Add(Saved.LevelName, &Saved);
		}
		for (TActorIterator<AAshfallEnemyCharacter> It(World); It; ++It)
		{
			const FAshfallSavedEnemy* const* Found = Alive.Find(It->GetFName());
			if (!Found)
			{
				It->Destroy();   // it was killed before the save
				continue;
			}
			It->SetActorLocationAndRotation((*Found)->Location, FRotator(0.f, (*Found)->Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			if (UAshfallHealthComponent* Health = It->FindComponentByClass<UAshfallHealthComponent>())
			{
				Health->RestoreHealth((*Found)->Health);
			}
		}
	}
	if (AAshfallGameState* State = World->GetGameState<AAshfallGameState>())
	{
		State->SetTimeOfDayHours(Save->TimeOfDayHours);
		if (!Save->Weather.IsNone())
		{
			State->SetWeatherState(FGameplayTag::RequestGameplayTag(Save->Weather, false));
		}
		State->SetSharedQuestStage(Save->QuestStage);
	}
	RestoreActors();
	UE_LOG(LogAshfall, Log, TEXT("Save: zombies: %d alive, %d populations; enemies: %d alive; time %.1f h, quest stage %d."),
		Save->Zombies.Num(), Save->Populations.Num(), Save->Enemies.Num(), Save->TimeOfDayHours, Save->QuestStage);
	UE_LOG(LogAshfall, Log, TEXT("Save: world restored: %d pieces (%d built), %d boards entries, %d containers, %d items on the ground."),
		Save->Pieces.Num(), Spawned, Save->Slots.Num(), Save->Containers.Num(), Save->Pickups.Num());
}

// ---------------------------------------------------------------- actors with IAshfallSaveable

namespace
{
	/** The properties marked SaveGame, then whatever the actor adds by itself. */
	void ActorToBytes(AActor* Actor, TArray<uint8>& Bytes)
	{
		FMemoryWriter Writer(Bytes, true);
		FObjectAndNameAsStringProxyArchive Ar(Writer, false);
		Ar.ArIsSaveGame = true;
		Actor->Serialize(Ar);
		if (IAshfallSaveable* Saveable = Cast<IAshfallSaveable>(Actor))
		{
			Saveable->SaveExtra(Ar);
		}
	}

	void BytesToActor(AActor* Actor, const TArray<uint8>& Bytes)
	{
		FMemoryReader Reader(Bytes, true);
		FObjectAndNameAsStringProxyArchive Ar(Reader, true);
		Ar.ArIsSaveGame = true;
		Actor->Serialize(Ar);
		if (IAshfallSaveable* Saveable = Cast<IAshfallSaveable>(Actor))
		{
			Saveable->LoadExtra(Ar);
		}
	}
}

void UAshfallSaveSubsystem::CaptureActors(UAshfallSaveGame& Into) const
{
	Into.Actors.Reset();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		IAshfallSaveable* Saveable = Cast<IAshfallSaveable>(*It);
		if (!Saveable || !IsValid(*It) || !Saveable->ShouldBeSaved())
		{
			continue;
		}
		FAshfallSavedActor Saved;
		Saved.Class = FSoftClassPath(It->GetClass());
		Saved.LevelName = SpawnedSaveables.Contains(*It) ? FName(NAME_None) : It->GetFName();
		Saved.Transform = It->GetActorTransform();
		ActorToBytes(*It, Saved.Data);
		Into.Actors.Add(MoveTemp(Saved));
	}
	Into.bHasActors = true;
}

void UAshfallSaveSubsystem::RestoreActors()
{
	UWorld* World = GetWorld();
	if (!Save || !Save->bHasActors || !World)
	{
		return;
	}
	TSet<UClass*> SavedClasses;
	for (const FAshfallSavedActor& Saved : Save->Actors)
	{
		if (UClass* Class = Saved.Class.ResolveClass())
		{
			SavedClasses.Add(Class);
		}
	}
	// the actors that this world made by itself at its start are replaced by the saved ones (only of the classes the save knows)
	TMap<FName, AActor*> InLevel;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (!Cast<IAshfallSaveable>(*It))
		{
			continue;
		}
		if (SpawnedSaveables.Contains(*It))
		{
			if (SavedClasses.Contains(It->GetClass()))
			{
				It->Destroy();
			}
		}
		else
		{
			InLevel.Add(It->GetFName(), *It);
		}
	}
	int32 Made = 0;
	int32 Found = 0;
	for (const FAshfallSavedActor& Saved : Save->Actors)
	{
		if (!Saved.LevelName.IsNone())
		{
			if (AActor** Actor = InLevel.Find(Saved.LevelName))
			{
				BytesToActor(*Actor, Saved.Data);
				Cast<IAshfallSaveable>(*Actor)->OnLoadedFromSave();
				InLevel.Remove(Saved.LevelName);
				++Found;
			}
			continue;
		}
		UClass* Class = Saved.Class.ResolveClass();
		if (!Class)
		{
			UE_LOG(LogAshfall, Warning, TEXT("Save: actor class %s cannot be loaded, skipped."), *Saved.Class.ToString());
			continue;
		}
		if (AActor* Actor = World->SpawnActorDeferred<AActor>(Class, Saved.Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			BytesToActor(Actor, Saved.Data);
			Actor->FinishSpawning(Saved.Transform);
			if (IAshfallSaveable* Saveable = Cast<IAshfallSaveable>(Actor))
			{
				Saveable->OnLoadedFromSave();
			}
			++Made;
		}
	}
	for (const TPair<FName, AActor*>& Left : InLevel)
	{
		if (Cast<IAshfallSaveable>(Left.Value)->RemoveWhenMissingFromSave())
		{
			Left.Value->Destroy();
		}
	}
	UE_LOG(LogAshfall, Log, TEXT("Save: %d saveable actors found in the level, %d spawned again."), Found, Made);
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
				Profile.Items.Add(ToSaved(Stack, EquipSlot));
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
			const FAshfallItemStack Stack = FromSaved(Saved);
			if (!Stack.Item)
			{
				UE_LOG(LogAshfall, Warning, TEXT("Save: item %s of %s cannot be loaded, skipped."), *Saved.Item.ToString(), *Profile.Name);
				continue;
			}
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

static FAutoConsoleCommandWithWorldAndArgs CmdSetWorld(
	TEXT("Ashfall.DebugSetWorld"), TEXT("Ashfall.DebugSetWorld <Hours> <QuestStage>: sets the shared clock and quest stage (server only)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		AAshfallGameState* State = World && World->GetNetMode() != NM_Client ? World->GetGameState<AAshfallGameState>() : nullptr;
		if (State && Args.Num() >= 2)
		{
			State->SetTimeOfDayHours(FCString::Atof(*Args[0]));
			State->SetSharedQuestStage(FCString::Atoi(*Args[1]));
		}
	}));

static FAutoConsoleCommandWithWorldAndArgs CmdKillAi(
	TEXT("Ashfall.DebugKillAi"), TEXT("Ashfall.DebugKillAi <Zombie|Enemy> [Count]: kills that many living ones (server only)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || Args.IsEmpty())
		{
			return;
		}
		int32 Left = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 1;
		const bool bZombie = Args[0].StartsWith(TEXT("Z"), ESearchCase::IgnoreCase);
		TArray<AActor*> Victims;
		if (bZombie)
		{
			for (TActorIterator<AAshfallZombieCharacter> It(World); It; ++It) { if (!It->IsZombieDead()) { Victims.Add(*It); } }
		}
		else
		{
			for (TActorIterator<AAshfallEnemyCharacter> It(World); It; ++It) { Victims.Add(*It); }
		}
		for (AActor* Victim : Victims)
		{
			const UAshfallHealthComponent* Health = Victim->FindComponentByClass<UAshfallHealthComponent>();
			if (Left > 0 && Health && !Health->IsDead())
			{
				UGameplayStatics::ApplyDamage(Victim, 100000.f, nullptr, nullptr, UDamageType::StaticClass());
				--Left;
			}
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

static FAutoConsoleCommandWithWorld CmdDumpWorld(
	TEXT("Ashfall.DumpWorld"), TEXT("Logs what would be saved of the world right now."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		UAshfallSaveSubsystem* Saves = UAshfallSaveSubsystem::Get(World);
		if (!Saves)
		{
			return;
		}
		UAshfallSaveGame* Now = NewObject<UAshfallSaveGame>();
		Saves->CaptureWorld(*Now);
		auto Items = [](const TArray<FAshfallSavedItem>& List)
		{
			FString Out;
			for (const FAshfallSavedItem& Item : List)
			{
				Out += FString::Printf(TEXT(" %sx%d@%d,%d"), *FPaths::GetBaseFilename(Item.Item.ToString()), Item.Count, Item.Cell.X, Item.Cell.Y);
			}
			return Out;
		};
		UE_LOG(LogAshfall, Display, TEXT("DumpWorld: %d pieces, %d boards, %d containers, %d items on the ground"), Now->Pieces.Num(), Now->Slots.Num(), Now->Containers.Num(), Now->Pickups.Num());
		for (int32 i = 0; i < Now->Pieces.Num(); ++i)
		{
			const FAshfallSavedPiece& P = Now->Pieces[i];
			UE_LOG(LogAshfall, Display, TEXT("DumpWorld: piece %d %s %s at %s health %.0f open %d ground %d supports %d%s"), i, *FPaths::GetBaseFilename(P.Definition.ToString()),
				P.LevelName.IsNone() ? TEXT("built") : *P.LevelName.ToString(), *P.Transform.GetLocation().ToCompactString(), P.Health, P.bOpen, P.bOnGround, P.Supports.Num(),
				P.StorageItems.Num() ? *(FString(TEXT(" chest:")) + Items(P.StorageItems)) : TEXT(""));
		}
		for (const FAshfallSavedSlot& S : Now->Slots)
		{
			UE_LOG(LogAshfall, Display, TEXT("DumpWorld: boards piece %d opening %d level %s layers %d health %.0f"), S.PieceIndex, S.OpeningIndex, *S.LevelName.ToString(), S.Layers, S.LayerHealth);
		}
		for (const FAshfallSavedContainer& C : Now->Containers)
		{
			UE_LOG(LogAshfall, Display, TEXT("DumpWorld: container %s %s at %s:%s"), C.bDeathBag ? TEXT("bag") : *C.LevelName.ToString(), C.bDeathBag ? TEXT("(death bag)") : TEXT(""), *C.Transform.GetLocation().ToCompactString(), *Items(C.Items));
		}
		UE_LOG(LogAshfall, Display, TEXT("DumpWorld: %d zombies alive, %d populations planned (%d places), %d enemies alive, time %.2f h, weather %s, quest stage %d"), Now->Zombies.Num(), Now->Populations.Num(),
			[&Now]() { int32 N = 0; for (const FAshfallSavedPopulation& P : Now->Populations) { N += P.Floors.Num(); } return N; }(), Now->Enemies.Num(), Now->TimeOfDayHours, *Now->Weather.ToString(), Now->QuestStage);
		for (const FAshfallSavedActor& A : Now->Actors)
		{
			UE_LOG(LogAshfall, Display, TEXT("DumpWorld: saveable %s %s at %s, %d bytes"), *A.Class.GetAssetName(), A.LevelName.IsNone() ? TEXT("(spawned)") : *A.LevelName.ToString(), *A.Transform.GetLocation().ToCompactString(), A.Data.Num());
		}
		for (const FAshfallSavedZombie& Z : Now->Zombies)
		{
			UE_LOG(LogAshfall, Display, TEXT("DumpWorld: zombie %s at %s health %.0f"), *FPaths::GetBaseFilename(Z.Definition.ToString()), *Z.Floor.ToCompactString(), Z.Health);
		}
		for (const FAshfallSavedPickup& K : Now->Pickups)
		{
			UE_LOG(LogAshfall, Display, TEXT("DumpWorld: ground %s %s x%d at %s"), K.LevelName.IsNone() ? TEXT("dropped") : *K.LevelName.ToString(), *FPaths::GetBaseFilename(K.Item.Item.ToString()), K.Item.Count, *K.Transform.GetLocation().ToCompactString());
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
