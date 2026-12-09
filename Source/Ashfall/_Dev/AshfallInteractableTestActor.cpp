#include "_Dev/AshfallInteractableTestActor.h"

#include "Components/StaticMeshComponent.h"
#include "Core/AshfallCollision.h"
#include "Core/AshfallLog.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

AAshfallInteractableTestActor::AAshfallInteractableTestActor()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (CubeMesh.Succeeded())
	{
		Mesh->SetStaticMesh(CubeMesh.Object);
	}
	if (BasicMaterial.Succeeded())
	{
		Mesh->SetMaterial(0, BasicMaterial.Object);
	}
	Mesh->SetRelativeScale3D(FVector(0.6f, 0.6f, 1.0f));
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	Mesh->SetCollisionResponseToChannel(ASHFALL_TRACE_INTERACT, ECR_Block);
}

void AAshfallInteractableTestActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAshfallInteractableTestActor, bToggled);
}

void AAshfallInteractableTestActor::BeginPlay()
{
	Super::BeginPlay();
	ApplyToggled();
}

FText AAshfallInteractableTestActor::GetInteractionPrompt_Implementation() const
{
	return FText::FromString(bToggled ? TEXT("Test switch: turn off") : TEXT("Test switch: turn on"));
}

bool AAshfallInteractableTestActor::CanInteract_Implementation(const APawn* /*Interactor*/) const
{
	return true;
}

void AAshfallInteractableTestActor::Interact_Implementation(APawn* Interactor)
{
	if (!HasAuthority())
	{
		return;
	}
	bToggled = !bToggled;
	ApplyToggled();   // host sees it directly, clients through OnRep_Toggled
	UE_LOG(LogAshfall, Log, TEXT("%s toggled to %s by %s"), *GetName(), bToggled ? TEXT("on") : TEXT("off"), *GetNameSafe(Interactor));
}

FGameplayTag AAshfallInteractableTestActor::GetInteractionTag_Implementation() const
{
	return FGameplayTag::RequestGameplayTag(FName(TEXT("Interaction.Test")), false);
}

void AAshfallInteractableTestActor::OnRep_Toggled()
{
	ApplyToggled();
}

void AAshfallInteractableTestActor::ApplyToggled()
{
	if (GetNetMode() == NM_DedicatedServer || !IsValid(Mesh))
	{
		return;
	}
	if (!DynamicMaterial)
	{
		DynamicMaterial = Mesh->CreateAndSetMaterialInstanceDynamic(0);
	}
	if (DynamicMaterial)
	{
		DynamicMaterial->SetVectorParameterValue(TEXT("Color"), bToggled ? OnColor : OffColor);
	}
}
