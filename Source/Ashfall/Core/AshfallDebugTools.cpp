// Test helpers that need no keyboard or visible window (start the game with -RenderOffscreen or -nullrhi and -ExecCmds):
//   Ashfall.DebugShots <DelaySeconds> <Count> <IntervalSeconds> <PathPrefix> [ui]   timed screenshots
//   Ashfall.DebugAfter <DelaySeconds> <Command ...>                            any console command, later
// Both use the core ticker, so they also survive a client's travel to the host.
#if !UE_BUILD_SHIPPING
#include "Containers/Ticker.h"
#include "Core/AshfallLog.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/IConsoleManager.h"
#include "UnrealClient.h"

static FAutoConsoleCommand CmdDebugShots(
	TEXT("Ashfall.DebugShots"), TEXT("Ashfall.DebugShots <DelaySeconds> <Count> <IntervalSeconds> <PathPrefix> [ui]: timed screenshots, with 'ui' including the widgets."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		if (Args.Num() < 4)
		{
			return;
		}
		const float Delay = FCString::Atof(*Args[0]);
		const int32 Count = FCString::Atoi(*Args[1]);
		const float Interval = FCString::Atof(*Args[2]);
		const FString Prefix = Args[3];
		const bool bShowUI = Args.Num() > 4 && Args[4] == TEXT("ui");
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Prefix, Index, bShowUI](float)
			{
				FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s_%02d.png"), *Prefix, Index), bShowUI, false);
				return false;   // once
			}), Delay + Interval * Index);
		}
	}));

static FAutoConsoleCommand CmdDebugAfter(
	TEXT("Ashfall.DebugAfter"), TEXT("Ashfall.DebugAfter <DelaySeconds> <Command ...>: runs the console command later."),
	FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
	{
		if (Args.Num() < 2)
		{
			return;
		}
		TArray<FString> Rest = Args;
		Rest.RemoveAt(0);
		const FString Command = FString::Join(Rest, TEXT(" "));
		UE_LOG(LogAshfall, Display, TEXT("DebugAfter: in %s s: %s"), *Args[0], *Command);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Command](float)
		{
			UE_LOG(LogAshfall, Display, TEXT("DebugAfter: %s"), *Command);
			if (GEngine && GEngine->GameViewport)
			{
				GEngine->GameViewport->ConsoleCommand(Command);
			}
			return false;   // once
		}), FCString::Atof(*Args[0]));
	}));
#endif
