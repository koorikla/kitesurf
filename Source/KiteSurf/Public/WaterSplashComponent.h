#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WaterSplashComponent.generated.h"

class UBoardMovementComponent;
class UInstancedStaticMeshComponent;

/** Foam a splash leaves on the surface: a ring that widens and fades, or the patch of froth in its middle. */
struct FSplashFoam
{
	FVector2D Position = FVector2D::ZeroVector;
	float Age = 0.0f;
	float Lifetime = 1.0f;
	float StartRadiusCm = 0.0f;
	float EndRadiusCm = 0.0f;
	float Opacity = 0.0f;
	/** A ring has a hole in its middle; the froth has none. */
	bool bRing = false;

	/** Radius now: fast at first, slowing as the ring runs out. */
	float GetRadiusCm() const;
};

/**
 * The water's answer to the board leaving it and coming back: a burst off the tail on take-off, and
 * on landing a crown of spray with a ring of foam left on the surface, both scaled by the landing's
 * load in g. A crash and the kite hitting the water splash too. It listens to the board's and the
 * kite's events and reads their state; it adds nothing to the simulation. Two small CPU-simulated
 * pools drawn as instanced meshes, sized from WaterFxBudget.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class KITESURF_API UWaterSplashComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWaterSplashComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Ages the drops and the foam; called from TickComponent, public so tests can step it. */
	void Simulate(float DeltaTime);

	/** A splash's size for a landing of this many g: SoftLandingG and below is the smallest, HardLandingG and above the largest. */
	UFUNCTION(BlueprintPure, Category = "Splash")
	float GetIntensityForLandingG(float LandingG) const;

	/** The landing splash: a crown of spray round the board and a ring of foam, for a landing of LandingG. */
	UFUNCTION(BlueprintCallable, Category = "Splash")
	void EmitLandingSplash(float LandingG);

	/** The take-off burst: water thrown back and up off the tail, more of it when the rider popped. */
	UFUNCTION(BlueprintCallable, Category = "Splash")
	void EmitTakeoffBurst(bool bPopped);

	/** A round splash of the given intensity (1 is an ordinary landing) at a place on the water. */
	UFUNCTION(BlueprintCallable, Category = "Splash")
	void EmitSplashAt(FVector Location, float Intensity);

	int32 GetNumDrops() const { return Drops.Num(); }
	const TArray<FSplashFoam>& GetFoam() const { return Foam; }
	/** Splashes thrown since the game began, by kind: what the tests and the capture log read. */
	int32 GetNumLandingSplashes() const { return NumLandingSplashes; }
	int32 GetNumTakeoffBursts() const { return NumTakeoffBursts; }
	/** The intensity of the last landing splash. */
	float GetLastLandingIntensity() const { return LastLandingIntensity; }

	/** A landing of this many g or fewer throws the smallest splash. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Splash")
	float SoftLandingG;

	/** A landing of this many g or more throws the largest. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Splash")
	float HardLandingG;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Splash")
	float MinIntensity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Splash")
	float MaxIntensity;

	/** Drops in a splash of intensity 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Splash")
	int32 DropsPerSplash;

	/** How long the ring of foam stays on the water (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Splash")
	float RingLifetime;

	/** The ring's final radius for a splash of intensity 1 (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Splash")
	float RingRadiusCm;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Splash", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DropOpacity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Splash", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FoamOpacity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Splash")
	int32 MaxDrops;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Splash")
	int32 MaxFoam;

protected:
	virtual void BeginPlay() override;

private:
	struct FDrop
	{
		FVector Position;
		FVector Velocity;
		float Age;
		float Lifetime;
		float SizeCm;
	};

	UFUNCTION()
	void HandleBoardLanding(float LandingG);

	UFUNCTION()
	void HandleBoardTakeoff(bool bPopped);

	UFUNCTION()
	void HandleBoardCrash(float Intensity);

	UFUNCTION()
	void HandleKiteCrashed(FVector WaterLocation);

	/** Finds the board if it has not been found yet (a pawn made in a test has not begun play). */
	void ResolveBoard();
	/** The splash itself: Carry is the board's speed over the water, which the spray keeps part of. */
	void EmitSplash(const FVector& Location, const FVector& Carry, float Intensity);
	void AddDrop(const FVector& Position, const FVector& Velocity, float SizeCm, float Lifetime);
	void AddFoam(const FVector2D& Position, float StartRadiusCm, float EndRadiusCm, float Lifetime, float Opacity, bool bRing);
	void UpdateInstances();

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> DropInstances;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> FoamInstances;

	UPROPERTY(Transient)
	TObjectPtr<UBoardMovementComponent> BoardMovement;

	TArray<FDrop> Drops;
	TArray<FSplashFoam> Foam;
	FRandomStream Random;
	int32 NumLandingSplashes = 0;
	int32 NumTakeoffBursts = 0;
	float LastLandingIntensity = 0.0f;
};
