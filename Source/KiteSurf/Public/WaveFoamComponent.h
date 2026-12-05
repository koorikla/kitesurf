#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WaveFoamComponent.generated.h"

class UBoardMovementComponent;
class UInstancedStaticMeshComponent;

/** One whitecap: a streak of foam left where a crest passed. */
struct FCrestFoam
{
	FVector2D Position = FVector2D::ZeroVector;
	float YawDeg = 0.0f;
	float Age = 0.0f;
	float Lifetime = 1.0f;
	float LengthCm = 0.0f;
	float WidthCm = 0.0f;
	float Opacity = 0.0f;
	/** How high the water stood above its mean where the foam was laid (cm). */
	float BirthHeightCm = 0.0f;
};

/**
 * Whitecaps: foam on the crests of the swell round the rider. Heavy in a storm, the odd one on open
 * water, none on a lagoon. It asks the water the board rides for its height at a few random places
 * a frame (the same query, read only; the waves are not touched) and lays a streak of foam along the
 * crest where the water stands high. The foam stays where it was laid and fades, as real foam is
 * left behind by the crest that made it. A CPU-simulated pool drawn as instanced meshes, sized from
 * WaterFxBudget.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class KITESURF_API UWaveFoamComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWaveFoamComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Samples the water, lays and ages the foam; called from TickComponent, public so tests can step it. */
	void Simulate(float DeltaTime);

	const TArray<FCrestFoam>& GetFoam() const { return Foam; }

	/** How rough the sea is, 0..1, from the wave height seen: 0 below CalmWaveHeightCm, 1 from HeavyWaveHeightCm. */
	UFUNCTION(BlueprintPure, Category = "Wave Foam")
	float GetSeaState() const;

	/** The height of the highest crests seen lately above the mean water level (cm). */
	UFUNCTION(BlueprintPure, Category = "Wave Foam")
	float GetCrestHeightCm() const { return CrestHeightCm; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave Foam")
	int32 MaxPatches;

	/** Foam is laid within this distance of the rider (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave Foam")
	float FieldRadiusCm;

	/** And no nearer than this, so a whitecap never covers the rider (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave Foam")
	float ClearRadiusCm;

	/** Places asked about each second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave Foam")
	float SamplesPerSecond;

	/** Crests lower than this carry no foam: a lagoon (cm above the mean level). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave Foam")
	float CalmWaveHeightCm;

	/** Crests this high are a storm's: foam on every one (cm above the mean level). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave Foam")
	float HeavyWaveHeightCm;

	/** How long a whitecap lasts (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave Foam")
	float FoamLifetime;

	/** A whitecap's length along the crest in a light sea and in a storm (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave Foam")
	float MinLengthCm;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave Foam")
	float MaxLengthCm;

	/** Opacity of a fresh whitecap in a storm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave Foam", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MaxOpacity;

protected:
	virtual void BeginPlay() override;

private:
	void UpdateInstances();

	UPROPERTY(Transient)
	TObjectPtr<UBoardMovementComponent> BoardMovement;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Instances;

	TArray<FCrestFoam> Foam;
	FRandomStream Random;
	float SampleDebt = 0.0f;
	/** Running mean of the water height sampled: the level the crests are measured from. */
	float MeanHeightCm = 0.0f;
	bool bHasMean = false;
	/** The highest crests seen lately above that mean; it decays slowly, so it follows the sea. */
	float CrestHeightCm = 0.0f;
	/** The way the crests lie, as a doubled angle averaged over the samples (a crest has no front or back). */
	FVector2D CrestAxis2 = FVector2D::ZeroVector;
};
