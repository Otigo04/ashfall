#pragma once

#include "CoreMinimal.h"
#include "AshfallLifeState.generated.h"

/** Coarse life state of a player. Per-player data: lives on the PlayerState, replicated to everybody. */
UENUM(BlueprintType)
enum class EAshfallLifeState : uint8
{
	Alive,
	Downed,
	Dead
};
