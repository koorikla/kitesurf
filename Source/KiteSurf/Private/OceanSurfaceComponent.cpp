#include "OceanSurfaceComponent.h"
#include "BoardMovementComponent.h"
#include "KiteComponent.h"
#include "KiteSurfUnits.h"
#include "WindComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PostProcessComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "WaterBodyActor.h"
#include "WaterBodyComponent.h"
#include "HAL/IConsoleManager.h"

namespace
{
	// For before and after pictures: 0 lets the shoreline foam fringe the board and kite again.
	TAutoConsoleVariable<int32> CVarFoamExclusion(TEXT("kitesurf.Ocean.FoamExclusion"), 1,
		TEXT("1 keeps M_Ocean's shoreline foam off the board and the kite (default); 0 does not."));
	// For tuning: a fixed WindFoam (0..1) in place of the wind's.
	TAutoConsoleVariable<float> CVarWindFoam(TEXT("kitesurf.Ocean.WindFoam"), -1.0f,
		TEXT("Far whitecaps: below 0 (default) from the wind; 0..1 a fixed amount."));
}

UOceanSurfaceComponent::UOceanSurfaceComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;

	BoardFoamExclusionCm = 260.0f;
	KiteFoamExclusionCm = 650.0f;
	FoamExclusionMaxHeightCm = 250.0f;
	WindFoamStartKnots = 14.0f;
	WindFoamFullKnots = 40.0f;
	UnderwaterFadeCm = 35.0f;
}

float UOceanSurfaceComponent::GetUnderwaterWeight(float CameraZ, float WaterZ, float FadeCm)
{
	return FMath::Clamp((WaterZ - CameraZ) / FMath::Max(FadeCm, 1.0f), 0.0f, 1.0f);
}

float UOceanSurfaceComponent::GetWindFoamForWind(float WindKnots) const
{
	return FMath::Clamp((WindKnots - WindFoamStartKnots) / FMath::Max(WindFoamFullKnots - WindFoamStartKnots, 1.0f), 0.0f, 1.0f);
}

FLinearColor UOceanSurfaceComponent::MakeFoamExclusion(const FVector& Location, float WaterZ, float RadiusCm, float MaxHeightCm)
{
	const bool bInWater = Location.Z - WaterZ <= MaxHeightCm;
	return FLinearColor(Location.X, Location.Y, bInWater ? RadiusCm : 0.0f, 0.0f);
}

void UOceanSurfaceComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	BoardMovement = Owner->FindComponentByClass<UBoardMovementComponent>();
	Kite = Owner->FindComponentByClass<UKiteComponent>();
	Wind = Owner->FindComponentByClass<UWindComponent>();

	if (!FApp::CanEverRender())
	{
		return;
	}
	// Unbound: it applies wherever the camera is; its weight alone says how much.
	if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Underwater")))
	{
		Underwater = NewObject<UPostProcessComponent>(Owner, TEXT("UnderwaterPostProcess"));
		Underwater->bUnbound = true;
		Underwater->BlendWeight = 0.0f;
		Underwater->Priority = 10.0f;
		Underwater->Settings.WeightedBlendables.Array.Add(FWeightedBlendable(1.0f, Material));
		Underwater->RegisterComponent();
	}
}

void UOceanSurfaceComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// Only the player's own rider: a stress run's extra riders share the sea's material.
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !Pawn->IsPlayerControlled() || !FApp::CanEverRender())
	{
		return;
	}
	WaterMaterialSearchAge -= DeltaTime;
	if (WaterMaterials.Num() == 0 || WaterMaterialSearchAge <= 0.0f)
	{
		// The Water plugin makes its instances itself and can remake them; look again now and then.
		WaterMaterialSearchAge = 1.0f;
		WaterMaterials.Reset();
		for (TActorIterator<AWaterBody> It(GetWorld()); It; ++It)
		{
			if (UWaterBodyComponent* Body = It->GetWaterBodyComponent())
			{
				for (UMaterialInstanceDynamic* Material : { Body->GetWaterMaterialInstance(), Body->GetWaterStaticMeshMaterialInstance() })
				{
					if (Material)
					{
						WaterMaterials.Add(Material);
					}
				}
			}
		}
	}
	UpdateWaterMaterials();
	UpdateUnderwater();
}

void UOceanSurfaceComponent::UpdateWaterMaterials()
{
	const AActor* Owner = GetOwner();
	if (WaterMaterials.Num() == 0 || !Owner)
	{
		return;
	}
	const FVector Board = Owner->GetActorLocation();
	float WaterZ = Board.Z;
	FVector Normal;
	if (BoardMovement)
	{
		BoardMovement->SampleWaterSurface(Board, WaterZ, Normal);
	}
	const bool bExclude = CVarFoamExclusion.GetValueOnGameThread() != 0;
	const FLinearColor BoardExclusion = MakeFoamExclusion(Board, WaterZ, bExclude ? BoardFoamExclusionCm : 0.0f, FoamExclusionMaxHeightCm);
	FLinearColor KiteExclusion(0.0f, 0.0f, 0.0f, 0.0f);
	if (Kite && bExclude)
	{
		const FVector KiteLocation = Kite->GetKiteWorldPosition();
		float KiteWaterZ = WaterZ;
		if (BoardMovement)
		{
			BoardMovement->SampleWaterSurface(KiteLocation, KiteWaterZ, Normal);
		}
		KiteExclusion = MakeFoamExclusion(KiteLocation, KiteWaterZ, KiteFoamExclusionCm, FoamExclusionMaxHeightCm);
	}
	if (!Wind)
	{
		Wind = Owner->FindComponentByClass<UWindComponent>();
	}
	const float WindKnots = Wind ? KiteUnits::CmSToKnots(FVector2D(Wind->GetWindAt(Board)).Size()) : 0.0f;
	const float FixedWindFoam = CVarWindFoam.GetValueOnGameThread();
	const float WindFoam = FixedWindFoam >= 0.0f ? FMath::Min(FixedWindFoam, 1.0f) : GetWindFoamForWind(WindKnots);
	for (UMaterialInstanceDynamic* Material : WaterMaterials)
	{
		if (Material)
		{
			Material->SetVectorParameterValue(TEXT("FoamExclude"), BoardExclusion);
			Material->SetVectorParameterValue(TEXT("FoamExclude2"), KiteExclusion);
			Material->SetScalarParameterValue(TEXT("WindFoam"), WindFoam);
		}
	}
}

void UOceanSurfaceComponent::UpdateUnderwater()
{
	if (!Underwater)
	{
		return;
	}
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Camera)
	{
		return;
	}
	const FVector Eye = Camera->GetCameraLocation();
	float WaterZ = GetOwner()->GetActorLocation().Z;
	FVector Normal;
	if (BoardMovement)
	{
		BoardMovement->SampleWaterSurface(Eye, WaterZ, Normal);
	}
	UnderwaterBlend = GetUnderwaterWeight(Eye.Z, WaterZ, UnderwaterFadeCm);
	Underwater->BlendWeight = UnderwaterBlend;
	Underwater->bEnabled = UnderwaterBlend > 0.0f;
}
