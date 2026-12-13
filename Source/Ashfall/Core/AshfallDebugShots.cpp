// Ashfall.DebugShots <DelaySeconds> <Count> <IntervalSeconds> <PathPrefix>: saves screenshots of this instance on a timer, so a
// test can look at host and client without input or a visible window (start with -RenderOffscreen and -ExecCmds).
// Uses the core ticker, so it also survives a client's travel to the host.
#if !UE_BUILD_SHIPPING
#include "Containers/Ticker.h"
#include "HAL/IConsoleManager.h"
#include "UnrealClient.h"

static FAutoConsoleCommand CmdDebugShots(
	TEXT("Ashfall.DebugShots"), TEXT("Ashfall.DebugShots <DelaySeconds> <Count> <IntervalSeconds> <PathPrefix>: timed screenshots."),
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
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Prefix, Index](float)
			{
				FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s_%02d.png"), *Prefix, Index), false, false);
				return false;   // once
			}), Delay + Interval * Index);
		}
	}));
#endif
