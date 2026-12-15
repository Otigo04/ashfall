#include "Crafting/AshfallCraftingComponent.h"

#include "Building/AshfallBuildPiece.h"
#include "Building/AshfallBuildSupplies.h"
#include "Combat/AshfallHealthComponent.h"
#include "Core/AshfallLog.h"
#include "Core/AshfallNoise.h"
#include "Crafting/AshfallCraftingSettings.h"
#include "Crafting/AshfallRecipe.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Player/AshfallPlayerController.h"

#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "AshfallCrafting"

namespace
{
	constexpr float StepSeconds = 0.2f;
}

UAshfallCraftingComponent::UAshfallCraftingComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UAshfallCraftingComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UAshfallCraftingComponent, ActiveRecipe, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UAshfallCraftingComponent, FinishesAt, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UAshfallCraftingComponent, ActiveSeconds, COND_OwnerOnly);
}

void UAshfallCraftingComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
	}
	Super::EndPlay(Reason);
}

void UAshfallCraftingComponent::ListRecipes(TArray<const UAshfallRecipe*>& Out)
{
	for (const TSoftObjectPtr<UAshfallRecipe>& Entry : UAshfallCraftingSettings::Get()->Recipes)
	{
		if (const UAshfallRecipe* Recipe = Entry.LoadSynchronous())
		{
			Out.Add(Recipe);
		}
	}
}

double UAshfallCraftingComponent::ServerNow() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* State = World ? World->GetGameState() : nullptr;
	return State ? State->GetServerWorldTimeSeconds() : (World ? World->GetTimeSeconds() : 0.0);
}

float UAshfallCraftingComponent::GetProgress() const
{
	return ActiveRecipe && ActiveSeconds > 0.f ? FMath::Clamp(1.f - static_cast<float>(FinishesAt - ServerNow()) / ActiveSeconds, 0.f, 1.f) : 0.f;
}

int32 UAshfallCraftingComponent::CountCarried(const UAshfallItemDefinition* Item) const
{
	return AshfallBuildSupplies::CountCarried(GetOwner(), Item);
}

bool UAshfallCraftingComponent::IsNearStation(const FGameplayTag& Station) const
{
	if (!Station.IsValid())
	{
		return true;
	}
	const AActor* Owner = GetOwner();
	return Owner && AAshfallBuildPiece::IsStationNear(GetWorld(), Station, Owner->GetActorLocation(), UAshfallCraftingSettings::Get()->StationReachCm);
}

EAshfallCraftCheck UAshfallCraftingComponent::Check(const UAshfallRecipe* Recipe, bool bIgnoreBusy) const
{
	const UAshfallCraftingSettings* Settings = UAshfallCraftingSettings::Get();
	const bool bListed = Recipe && Settings->Recipes.ContainsByPredicate([Recipe](const TSoftObjectPtr<UAshfallRecipe>& Entry)
	{
		return Entry.Get() == Recipe || Entry.ToSoftObjectPath() == FSoftObjectPath(Recipe);
	});
	if (!bListed || !Recipe->OutputItem)
	{
		return EAshfallCraftCheck::NotListed;
	}
	if (!UAshfallHealthComponent::IsAliveActor(GetOwner()))
	{
		return EAshfallCraftCheck::CannotAct;
	}
	if (!bIgnoreBusy && IsCrafting())
	{
		return EAshfallCraftCheck::Busy;
	}
	if (!IsNearStation(Recipe->StationTag))
	{
		return EAshfallCraftCheck::NoStation;
	}
	if (!AshfallBuildSupplies::CarriesTool(GetOwner(), Recipe->ToolTag))
	{
		return EAshfallCraftCheck::NoTool;
	}
	if (AshfallBuildSupplies::FindMissing(GetOwner(), Recipe->Inputs))
	{
		return EAshfallCraftCheck::NoMaterial;
	}
	return EAshfallCraftCheck::Ok;
}

FText UAshfallCraftingComponent::Describe(EAshfallCraftCheck Result)
{
	switch (Result)
	{
	case EAshfallCraftCheck::Busy: return LOCTEXT("Busy", "Already working on something");
	case EAshfallCraftCheck::CannotAct: return LOCTEXT("CannotAct", "You cannot work now");
	case EAshfallCraftCheck::NotListed: return LOCTEXT("NotListed", "Unknown recipe");
	case EAshfallCraftCheck::NoStation: return LOCTEXT("NoStation", "You need to be at the workbench");
	case EAshfallCraftCheck::NoTool: return LOCTEXT("NoTool", "You need the right tool");
	case EAshfallCraftCheck::NoMaterial: return LOCTEXT("NoMaterial", "Not enough material");
	default: return FText::GetEmpty();
	}
}

void UAshfallCraftingComponent::Server_Craft_Implementation(UAshfallRecipe* Recipe)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	const EAshfallCraftCheck Result = Check(Recipe);
	if (Result != EAshfallCraftCheck::Ok)
	{
		AAshfallPlayerController::SendNotice(GetOwner(), Describe(Result));
		return;
	}
	ActiveRecipe = Recipe;
	ActiveSeconds = Recipe->CraftSeconds;
	FinishesAt = ServerNow() + Recipe->CraftSeconds;
	NoiseCountdown = 0.f;
	GetWorld()->GetTimerManager().SetTimer(StepTimer, this, &UAshfallCraftingComponent::Step, StepSeconds, true);
	UE_LOG(LogAshfall, Log, TEXT("%s starts to make %s (%.1f s)."), *GetNameSafe(GetOwner()), *GetNameSafe(Recipe), Recipe->CraftSeconds);
}

void UAshfallCraftingComponent::Server_CancelCraft_Implementation()
{
	if (IsCrafting())
	{
		Stop(LOCTEXT("Stopped", "Stopped"));
	}
}

void UAshfallCraftingComponent::Step()
{
	if (!ActiveRecipe)
	{
		GetWorld()->GetTimerManager().ClearTimer(StepTimer);
		return;
	}
	if (!UAshfallHealthComponent::IsAliveActor(GetOwner()))
	{
		Stop(FText::GetEmpty());
		return;
	}
	if (!IsNearStation(ActiveRecipe->StationTag))
	{
		Stop(LOCTEXT("WalkedAway", "You left the workbench"));
		return;
	}
	const float NoiseEvery = UAshfallCraftingSettings::Get()->NoiseIntervalSeconds;
	NoiseCountdown -= StepSeconds;
	if (NoiseEvery > 0.f && NoiseCountdown <= 0.f)
	{
		NoiseCountdown = NoiseEvery;
		AshfallNoise::Report(this, GetOwner()->GetActorLocation(), AshfallNoise::Hammer(), GetOwner());
	}
	if (ServerNow() >= FinishesAt)
	{
		Finish();
	}
}

void UAshfallCraftingComponent::Finish()
{
	const UAshfallRecipe* Recipe = ActiveRecipe;
	if (!Recipe)
	{
		return;
	}
	if (Check(Recipe, true) != EAshfallCraftCheck::Ok)
	{
		Stop(LOCTEXT("MaterialGone", "The material is gone"));   // it was used for something else meanwhile
		return;
	}
	AshfallBuildSupplies::Take(GetOwner(), Recipe->Inputs);
	FAshfallBuildCost Result;
	Result.Item = Recipe->OutputItem;
	Result.Count = Recipe->OutputCount;
	AshfallBuildSupplies::Refund(GetOwner(), { Result }, 1.f);   // into the bag, what does not fit lies in front of the player
	UE_LOG(LogAshfall, Log, TEXT("%s made %s x%d."), *GetNameSafe(GetOwner()), *GetNameSafe(Recipe->OutputItem), Recipe->OutputCount);
	AAshfallPlayerController::SendNotice(GetOwner(), FText::Format(LOCTEXT("Made", "Made {0}"), Recipe->DisplayName));
	Stop(FText::GetEmpty());
}

void UAshfallCraftingComponent::Stop(const FText& Reason)
{
	GetWorld()->GetTimerManager().ClearTimer(StepTimer);
	ActiveRecipe = nullptr;
	ActiveSeconds = 0.f;
	FinishesAt = 0.0;
	if (!Reason.IsEmpty())
	{
		AAshfallPlayerController::SendNotice(GetOwner(), Reason);
	}
}

#undef LOCTEXT_NAMESPACE

#if !UE_BUILD_SHIPPING
#include "HAL/IConsoleManager.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"

// Ashfall.DebugCraft <PlayerIndex> <RecipeNamePart|Cancel>   (server only)
static FAutoConsoleCommandWithWorldAndArgs CmdDebugCraft(
	TEXT("Ashfall.DebugCraft"), TEXT("Ashfall.DebugCraft <PlayerIndex> <RecipeNamePart|Cancel>: the player starts to make a recipe (all rules apply) or stops (server only)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || World->GetNetMode() == NM_Client || Args.Num() < 2 || !World->GetGameState())
		{
			return;
		}
		const TArray<TObjectPtr<APlayerState>>& Players = World->GetGameState()->PlayerArray;
		const int32 Index = FCString::Atoi(*Args[0]);
		const APawn* Body = Players.IsValidIndex(Index) && Players[Index] ? Players[Index]->GetPawn() : nullptr;
		UAshfallCraftingComponent* Crafting = Body ? Body->FindComponentByClass<UAshfallCraftingComponent>() : nullptr;
		if (!Crafting)
		{
			return;
		}
		if (Args[1].Equals(TEXT("Cancel"), ESearchCase::IgnoreCase))
		{
			Crafting->Server_CancelCraft_Implementation();
			return;
		}
		TArray<const UAshfallRecipe*> All;
		UAshfallCraftingComponent::ListRecipes(All);
		for (const UAshfallRecipe* Recipe : All)
		{
			if (Recipe->GetName().Contains(Args[1], ESearchCase::IgnoreCase))
			{
				UE_LOG(LogAshfall, Display, TEXT("DebugCraft: %s check %s"), *Recipe->GetName(), *UAshfallCraftingComponent::Describe(Crafting->Check(Recipe)).ToString());
				Crafting->Server_Craft_Implementation(const_cast<UAshfallRecipe*>(Recipe));
				return;
			}
		}
		UE_LOG(LogAshfall, Warning, TEXT("DebugCraft: no recipe matches '%s' (%d listed)."), *Args[1], All.Num());
	}));

// Ashfall.DebugCraftMenu: the local player opens the crafting menu of the workbench as if it had used one.
static FAutoConsoleCommandWithWorld CmdDebugCraftMenu(
	TEXT("Ashfall.DebugCraftMenu"), TEXT("Opens the crafting menu for the local player."),
	FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
	{
		if (AAshfallPlayerController* Controller = World ? Cast<AAshfallPlayerController>(World->GetFirstPlayerController()) : nullptr)
		{
			Controller->OpenCraftMenu(FGameplayTag::RequestGameplayTag(TEXT("Station.Workbench")));
		}
	}));
#endif
