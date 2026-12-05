#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BoardWakeComponent.generated.h"

class UBoardMovementComponent;
class UInstancedStaticMeshComponent;

/**
 * The board's wake and the spray off its rail. The wake is a V: a core of foam behind the tail that
 * breaks up within a couple of seconds, and two arms that drift apart as they fade, wider and longer
 * the faster the board goes and narrower when it is held on its edge. The spray is a fan of soft,
 * stretched puffs thrown off the loaded rail, which overlap into a sheet. Both are small
 * CPU-simulated pools drawn as instanced meshes (sizes from WaterFxBudget), so the effect needs no
 * Niagara assets and can be checked in headless tests. Splashes are UWaterSplashComponent's.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class KITESURF_API UBoardWakeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBoardWakeComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Advance the foam and spray pools; called from TickComponent, public so tests can step it. */
	void Simulate(float DeltaTime);

	int32 GetNumFoamPatches() const { return FoamPatches.Num(); }
	int32 GetNumSprayDrops() const { return SprayDrops.Num(); }

	/** Half the angle between the wake's arms at the given edge input (-1..1), in degrees: narrower on an edge. */
	UFUNCTION(BlueprintPure, Category = "Wake")
	float GetWakeHalfAngleDeg(float EdgeInput) const;

	/** How far apart the two arms' patches are across the track, at their widest (cm). For tests. */
	float GetWakeSpreadCm() const;

	/** Board speed below which the board leaves no wake (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wake")
	float MinWakeSpeedCmS;

	/** Distance travelled between foam patches (cm); more at speed, where FoamMinInterval sets the pace. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wake|Foam")
	float FoamSpacingCm;

	/** The shortest time between foam patches (s): what keeps a fast wake inside its pool. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wake|Foam")
	float FoamMinInterval;

	/** How long an arm of the V stays on the water (s): the longest-lived foam. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wake|Foam")
	float FoamLifetime;

	/** How long the core behind the tail lasts before it has broken up (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wake|Foam")
	float CoreLifetime;

	/** Half the angle between the arms with the board flat (deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wake|Foam")
	float WakeHalfAngleDeg;

	/** How much of that angle a full edge takes away, 0..1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wake|Foam", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float EdgeNarrowing;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wake|Foam")
	float FoamOpacity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wake|Foam")
	int32 MaxFoamPatches;

	/** Spray puffs per second at 20 kn with the board fully loaded. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wake|Spray")
	float SprayRatePerSec;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wake|Spray")
	int32 MaxSprayDrops;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wake|Spray", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SprayOpacity;

protected:
	virtual void BeginPlay() override;

private:
	struct FFoamPatch
	{
		FVector2D Position;
		/** Drift across the track (cm/s): what opens the arms into a V. Zero for the core. */
		FVector2D Velocity;
		float YawDeg;
		float Age;
		float Lifetime;
		float Strength;
		/** Along the track and across it at birth, and how much it has grown by the end (cm). */
		float LengthCm;
		float StartWidthCm;
		float EndWidthCm;
		/** -1 and 1 for the arms, 0 for the core. */
		int8 Side;
	};

	struct FSprayDrop
	{
		FVector Position;
		FVector Velocity;
		float Age;
		float Lifetime;
		float SizeCm;
	};

	UInstancedStaticMeshComponent* CreateInstances(const TCHAR* Name, const TCHAR* MeshPath, const TCHAR* MaterialPath, int32 Count, int32 NumCustomFloats);
	void UpdateInstances();
	void AddFoamPatch(const FVector2D& Position, const FVector2D& Velocity, float YawDeg, float Lifetime, float Strength, float LengthCm, float StartWidthCm, float EndWidthCm, int8 Side);
	void AddSprayDrop(const FVector& Position, const FVector& Velocity);

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> FoamInstances;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> SprayInstances;

	UPROPERTY(Transient)
	TObjectPtr<UBoardMovementComponent> BoardMovement;

	TArray<FFoamPatch> FoamPatches;
	TArray<FSprayDrop> SprayDrops;
	float DistanceSinceFoamCm;
	float TimeSinceFoam;
	float SprayDebt;
	FRandomStream Random;
};
