#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "AshfallDevGameMode.generated.h"

/**
 * TEMPORARY M1 game mode: spawns AAshfallDevCharacter. Replaced by AAshfallGameMode in M2.
 */
UCLASS()
class ASHFALL_API AAshfallDevGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AAshfallDevGameMode();
};
