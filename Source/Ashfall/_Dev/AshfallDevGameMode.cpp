#include "_Dev/AshfallDevGameMode.h"
#include "_Dev/AshfallDevCharacter.h"

AAshfallDevGameMode::AAshfallDevGameMode()
{
	DefaultPawnClass = AAshfallDevCharacter::StaticClass();
}
