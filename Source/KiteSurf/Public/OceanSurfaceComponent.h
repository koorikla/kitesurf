#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OceanSurfaceComponent.generated.h"

class UBoardMovementComponent;
class UKiteComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPostProcessComponent;
class UWindComponent;

/**
 * What the ocean material needs from the rider each frame, and the view from under the surface.
 * Looks only: it reads the pawn, the wind and the water height and writes material parameters and
 * a post process blend; it adds nothing to the physics.
 *
 * - Foam exclusion: M_Ocean's shoreline foam comes from how close the floor behind the water is
 *   (a depth read), which would also fringe anything floating in it. FoamExclude (x, y, radius)
 *   round the board and FoamExclude2 round the kite when it lies on the water keep that foam to
 *   the sand and rocks; the board shows its own wake and spray instead.
 * - Far whitecaps: WindFoam (0..1 from the wind's strength) scales the far-field whitecaps the
 *   material draws beyond the instanced foam's range (UWaveFoamComponent, about 95 m).
 * - Underwater: when the camera is under the surface, an unbound post process with M_Underwater
 *   (turquoise tint and fog with distance) fades in over the first UnderwaterFadeCm, so there is
 *   no hard cut at the waterline.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class KITESURF_API UOceanSurfaceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UOceanSurfaceComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 0 above the surface, 1 from FadeCm under it: how much of the underwater look to blend in. */
	static float GetUnderwaterWeight(float CameraZ, float WaterZ, float FadeCm);

	/** 0..1, how much far-field whitecap the wind makes: none below WindFoamStartKnots, full from WindFoamFullKnots. */
	float GetWindFoamForWind(float WindKnots) const;

	/**
	 * The FoamExclude parameter for something at Location on water at WaterZ: (x, y, radius, 0),
	 * with a radius of 0 (nothing excluded) when it is more than MaxHeightCm above the water.
	 */
	static FLinearColor MakeFoamExclusion(const FVector& Location, float WaterZ, float RadiusCm, float MaxHeightCm);

	/** The underwater look's current blend weight (0..1). */
	float GetUnderwaterBlend() const { return UnderwaterBlend; }

	/** The shoreline foam is kept off the water this far round the board (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ocean")
	float BoardFoamExclusionCm;

	/** ...and round the kite when it is down on the water (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ocean")
	float KiteFoamExclusionCm;

	/** The board or kite counts as in the water up to this height above it (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ocean")
	float FoamExclusionMaxHeightCm;

	/** Below this wind there are no far whitecaps (knots). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ocean")
	float WindFoamStartKnots;

	/** Wind at which the far whitecaps are at their fullest (knots). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ocean")
	float WindFoamFullKnots;

	/** The underwater look fades in over this depth of the camera under the surface (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ocean", meta = (ClampMin = "1.0"))
	float UnderwaterFadeCm;

protected:
	virtual void BeginPlay() override;

private:
	void UpdateWaterMaterials();
	void UpdateUnderwater();

	UPROPERTY(Transient)
	TObjectPtr<UBoardMovementComponent> BoardMovement;

	UPROPERTY(Transient)
	TObjectPtr<UKiteComponent> Kite;

	UPROPERTY(Transient)
	TObjectPtr<UWindComponent> Wind;

	UPROPERTY(Transient)
	TObjectPtr<UPostProcessComponent> Underwater;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> WaterMaterials;

	float UnderwaterBlend = 0.0f;
	float WaterMaterialSearchAge = 0.0f;
};
