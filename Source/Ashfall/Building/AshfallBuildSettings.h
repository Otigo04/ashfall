#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "AshfallBuildSettings.generated.h"

class UAshfallBuildPieceDefinition;
class UMaterialInterface;

/** What can be built and the rules of placing it (Project Settings > Game > Ashfall Building). The host's values count. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Ashfall Building"))
class ASHFALL_API UAshfallBuildSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	static const UAshfallBuildSettings* Get() { return GetDefault<UAshfallBuildSettings>(); }
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** Everything a player can build, in the order of the Q key. */
	UPROPERTY(Config, EditAnywhere, Category = "Pieces")
	TArray<TSoftObjectPtr<UAshfallBuildPieceDefinition>> Pieces;

	/** Translucent material with a "Color" parameter for the preview. */
	UPROPERTY(Config, EditAnywhere, Category = "Preview")
	TSoftObjectPtr<UMaterialInterface> GhostMaterial;

	UPROPERTY(Config, EditAnywhere, Category = "Preview")
	FLinearColor GhostAllowedColor = FLinearColor(0.15f, 0.8f, 0.25f);

	UPROPERTY(Config, EditAnywhere, Category = "Preview")
	FLinearColor GhostRefusedColor = FLinearColor(0.85f, 0.1f, 0.08f);

	/** How far from the body a piece can be placed (cm). */
	UPROPERTY(Config, EditAnywhere, Category = "Placement", meta = (ClampMin = "50"))
	float MaxDistanceCm = 350.f;

	/** A piece that joins another may sit this far above or below the builder's feet (cm): a roof lies on walls 3 m up. */
	UPROPERTY(Config, EditAnywhere, Category = "Placement", meta = (ClampMin = "50"))
	float MaxAttachHeightCm = 380.f;

	/** Extra distance the server accepts, for network lag (cm). */
	UPROPERTY(Config, EditAnywhere, Category = "Placement", meta = (ClampMin = "0"))
	float LagToleranceCm = 75.f;

	/** One press of the rotate key (degrees). */
	UPROPERTY(Config, EditAnywhere, Category = "Placement", meta = (ClampMin = "1", ClampMax = "90"))
	float RotateStepDegrees = 15.f;

	/** A join point this close to one of a standing piece snaps to it (cm). */
	UPROPERTY(Config, EditAnywhere, Category = "Placement", meta = (ClampMin = "0"))
	float SnapDistanceCm = 45.f;

	/** A socket whose finished position is this close to where the player aims pulls the piece in (cm). */
	UPROPERTY(Config, EditAnywhere, Category = "Placement", meta = (ClampMin = "0"))
	float SocketSnapDistanceCm = 130.f;

	/** The server accepts a piece as attached when its socket is this close to the offered one (cm) and the angle this close (degrees). */
	UPROPERTY(Config, EditAnywhere, Category = "Placement", meta = (ClampMin = "0"))
	float AttachToleranceCm = 8.f;

	UPROPERTY(Config, EditAnywhere, Category = "Placement", meta = (ClampMin = "0"))
	float AttachYawToleranceDegrees = 4.f;

	/** A piece that lost its support falls after this long (seconds) plus up to the stagger, so a house comes down in pieces. */
	UPROPERTY(Config, EditAnywhere, Category = "Collapse", meta = (ClampMin = "0"))
	float CollapseDelaySeconds = 1.2f;

	UPROPERTY(Config, EditAnywhere, Category = "Collapse", meta = (ClampMin = "0"))
	float CollapseStaggerSeconds = 0.6f;

	/** How many roof tiles may hang out past the last tile that rests on a wall (1 = one tile, 2 m). More than that falls, and cannot be built. */
	UPROPERTY(Config, EditAnywhere, Category = "Collapse", meta = (ClampMin = "0"))
	int32 MaxOverhangSteps = 1;

	/** How much two pieces may reach into each other, so that joints and corners fit (cm). */
	UPROPERTY(Config, EditAnywhere, Category = "Placement", meta = (ClampMin = "0"))
	float OverlapToleranceCm = 12.f;

	/** The server builds at most one piece per player in this time (seconds). */
	UPROPERTY(Config, EditAnywhere, Category = "Placement", meta = (ClampMin = "0"))
	float SecondsBetweenBuilds = 0.4f;
};
