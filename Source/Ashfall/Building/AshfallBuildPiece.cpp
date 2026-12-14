#include "Building/AshfallBuildPiece.h"

#include "Core/AshfallCollision.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

AAshfallBuildPiece::AAshfallBuildPiece()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicatingMovement(false);   // it never moves; the spawn carries the transform
	NetDormancy = DORM_DormantAll;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetMobility(EComponentMobility::Movable);   // the mesh is only known at run time
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Mesh->SetCollisionObjectType(ASHFALL_OBJECT_BUILDPIECE);
	Mesh->SetCollisionResponseToChannel(ASHFALL_TRACE_INTERACT, ECR_Block);   // no looting through walls
	Mesh->SetCollisionResponseToChannel(ASHFALL_TRACE_WEAPON, ECR_Block);
	Mesh->SetCanEverAffectNavigation(true);
	SetRootComponent(Mesh);
}

void AAshfallBuildPiece::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAshfallBuildPiece, Definition);
}

void AAshfallBuildPiece::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyDefinition();
}

void AAshfallBuildPiece::BeginPlay()
{
	Super::BeginPlay();
	ApplyDefinition();
}

void AAshfallBuildPiece::OnRep_Definition()
{
	ApplyDefinition();
}

void AAshfallBuildPiece::ApplyDefinition()
{
	if (!Definition || !Definition->Mesh)
	{
		return;
	}
	Mesh->SetStaticMesh(Definition->Mesh);
	Mesh->SetCollisionResponseToChannel(ECC_Camera, Definition->bBlocksCamera ? ECR_Block : ECR_Ignore);
}

AAshfallBuildPiece* AAshfallBuildPiece::Spawn(UWorld* World, UAshfallBuildPieceDefinition* Definition, const FTransform& Transform)
{
	if (!World || World->GetNetMode() == NM_Client || !Definition)
	{
		return nullptr;
	}
	AAshfallBuildPiece* Piece = World->SpawnActorDeferred<AAshfallBuildPiece>(StaticClass(), Transform, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Piece)
	{
		Piece->Definition = Definition;
		Piece->FinishSpawning(Transform);
	}
	return Piece;
}
