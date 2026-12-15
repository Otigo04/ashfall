#include "Save/AshfallSaveProbe.h"

#include "Core/AshfallLog.h"
#include "Engine/World.h"
#include "Inventory/AshfallItemDefinition.h"
#include "Serialization/Archive.h"

AAshfallSaveProbe::AAshfallSaveProbe()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

void AAshfallSaveProbe::SaveExtra(FArchive& Ar)
{
	Ar << ExtraValue;
}

void AAshfallSaveProbe::LoadExtra(FArchive& Ar)
{
	Ar << ExtraValue;
}

void AAshfallSaveProbe::OnLoadedFromSave()
{
	bLoaded = true;
}

#if !UE_BUILD_SHIPPING
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"

// Ashfall.DebugProbe [<X> <Y> <Counter> <Note> <ExtraValue> <ItemName>]: no arguments lists the probes; with arguments one is spawned (server only).
static FAutoConsoleCommandWithWorldAndArgs CmdProbe(
	TEXT("Ashfall.DebugProbe"), TEXT("Ashfall.DebugProbe [<X> <Y> <Counter> <Note> <ExtraValue> <ItemName>]: lists the save probes, or spawns one."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World)
		{
			return;
		}
		if (Args.Num() >= 4 && World->GetNetMode() != NM_Client)
		{
			AAshfallSaveProbe* Probe = World->SpawnActor<AAshfallSaveProbe>(FVector(FCString::Atof(*Args[0]), FCString::Atof(*Args[1]), 100.f), FRotator::ZeroRotator);
			Probe->Counter = FCString::Atoi(*Args[2]);
			Probe->Note = Args[3];
			Probe->ExtraValue = Args.Num() > 4 ? FCString::Atof(*Args[4]) : 0.f;
			Probe->NotSaved = 99;
			if (Args.Num() > 5)
			{
				for (TObjectIterator<UAshfallItemDefinition> It; It; ++It)
				{
					if (It->GetName().Contains(Args[5]))
					{
						Probe->Item = *It;
						break;
					}
				}
			}
			return;
		}
		for (TActorIterator<AAshfallSaveProbe> It(World); It; ++It)
		{
			UE_LOG(LogAshfall, Display, TEXT("Probe %s at %s: counter %d, note '%s', extra %.2f, item %s, notSaved %d, loadedFromSave %d"), *It->GetName(), *It->GetActorLocation().ToCompactString(),
				It->Counter, *It->Note, It->ExtraValue, *GetNameSafe(It->Item), It->NotSaved, It->bLoaded);
		}
	}));
#endif
