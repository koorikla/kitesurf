#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WindStreakComponent.generated.h"

class UBoardMovementComponent;
class UInstancedStaticMeshComponent;
class UTexture2D;
class UWindComponent;

/** One streak of wind on the water. */
struct FWindStreak
{
	/** Where it is on the water (cm). */
	FVector2D Position = FVector2D::ZeroVector;
	/** 0..1 along its life at the edge of the field: how much of its full opacity it has. */
	float Opacity = 0.0f;
	/** Length against the component's StreakLengthCm, so they are not all alike. */
	float LengthScale = 1.0f;
};

/**
 * Gust ripples on the sea: short, soft, faint streaks lying along the wind and drifting down it, in
 * a field that follows the rider. They are how the wind's direction is read off the water, and they
 * should read as wind on the surface, never as lines drawn on the picture. Like the wake, a small
 * CPU-simulated pool drawn as instanced meshes, sized from WaterFxBudget.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class KITESURF_API UWindStreakComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWindStreakComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Moves the streaks with the wind and keeps the field round the owner; public so tests can step it. */
	void Simulate(float DeltaTime);

	const TArray<FWindStreak>& GetStreaks() const { return Streaks; }

	/** The way the streaks lie: the wind's direction over the water (deg). */
	float GetStreakYawDeg() const { return StreakYawDeg; }

	/** How strongly the streaks show for this wind, 0..1: none in a calm, full from FullStrengthWindKnots. */
	UFUNCTION(BlueprintPure, Category = "Wind Streaks")
	float GetStrengthForWind(float WindKnots) const;

	/**
	 * The gusts round Centre as the sea shows them: Size x Size values, row by row from the corner
	 * the returned square starts at, 255 where a gust is at its strongest and 0 where the wind is at
	 * its mean or in a lull, fading to 0 at the square's edge so the patches do not end in a line.
	 * The square is CellCm * Size across and snapped to whole cells, so it does not swim as its centre
	 * moves. M_Ocean darkens the water by it (GustField, GustRect).
	 */
	static FBox2D FillGustField(const UWindComponent* Wind, const FVector2D& Centre, float TimeSeconds, int32 Size, float CellCm, TArray<uint8>& OutValues);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind Streaks", meta = (ClampMin = "1"))
	int32 StreakCount;

	/** The gust patches on the sea are drawn over a square of this many cells a side round the rider... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind Streaks|Gust Patches", meta = (ClampMin = "4", ClampMax = "128"))
	int32 GustFieldSize;

	/** ...each this wide (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind Streaks|Gust Patches", meta = (ClampMin = "100.0"))
	float GustFieldCellCm;

	/** The gust patches are redrawn this often (s): they move at the wind's speed, slowly against their size. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind Streaks|Gust Patches", meta = (ClampMin = "0.02"))
	float GustFieldInterval;

	/** The field of streaks reaches this far from the rider (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind Streaks")
	float FieldRadiusCm;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind Streaks")
	float StreakLengthCm;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind Streaks")
	float StreakWidthCm;

	/** The streaks drift downwind at this fraction of the wind speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind Streaks")
	float DriftFraction;

	/** Opacity of a streak in the middle of the field at full strength. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind Streaks", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MaxOpacity;

	/** Below this wind there are no streaks; they build from here (knots). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind Streaks")
	float MinWindKnots;

	/** Wind at which the streaks are at their strongest (knots). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind Streaks")
	float FullStrengthWindKnots;

	/** How far above the water surface the streaks are drawn, to stay clear of it (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wind Streaks")
	float HeightAboveWaterCm;

protected:
	virtual void BeginPlay() override;

private:
	void UpdateInstances();
	void UpdateGustField(float DeltaTime);

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> GustTexture;

	TArray<uint8> GustValues;
	float GustFieldAge = 0.0f;
	bool bGustFieldBound = false;

	UPROPERTY(Transient)
	TObjectPtr<UWindComponent> Wind;

	UPROPERTY(Transient)
	TObjectPtr<UBoardMovementComponent> BoardMovement;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Instances;

	TArray<FWindStreak> Streaks;
	FRandomStream Random;
	float StreakYawDeg = 0.0f;
	float Strength = 0.0f;
	bool bSeeded = false;
};
