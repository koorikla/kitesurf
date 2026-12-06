#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Career/CareerCourse.h"
#include "CareerCourseActor.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Draws a course on the water (CR7): a buoy with a pole and a flag at each gate end and each buoy to
 * round, a row of beach flags along the drift line, and the ferry, which the session director moves
 * along its route. Placeholders until graphics stream F's buoys and boats: engine shapes in the props'
 * cartoon material (M_WorldProp, coloured per instance), sized to read from the kite view and on a
 * phone. Takes no part in the ride: nothing collides.
 */
UCLASS()
class KITESURF_API ACareerCourseActor : public AActor
{
	GENERATED_BODY()

public:
	ACareerCourseActor();

	/** Lays Course out at Origin with the wind blowing along Downwind (CareerCourse::ToWorld), at the water's height WaterZ (cm). */
	void Build(const FCareerCourseDef& Course, const FVector& Origin, const FVector& Downwind, float WaterZ = 0.0f);

	/** Colours the marks: passed ones white, the next one bright, the rest orange. */
	void SetNextMark(int32 NextMark);

	/** Puts the ferry DistanceM along its route (m). */
	void SetFerryDistance(float DistanceM);

	/** Buoys drawn (gate ends and roundings), for tests. */
	int32 GetNumBuoys() const { return NumBuoys; }
	int32 GetNumFlags() const { return NumDriftFlags; }
	/** The ferry's world location (cm), or zero without a ferry. */
	FVector GetFerryLocation() const;
	/** Where a buoy of a mark stands in the world (cm): End 0 is A, 1 is B. */
	FVector GetMarkBuoyLocation(int32 MarkIndex, int32 End = 0) const;

	/** A gate's or rounding buoy's float diameter (m), and Bob's. Estimates for reading on a phone. */
	UPROPERTY(EditAnywhere, Category = "Course")
	float BuoyDiameterM = 1.6f;
	UPROPERTY(EditAnywhere, Category = "Course")
	float NamedBuoyDiameterM = 2.6f;
	/** The pole and its flag: tall enough to see over the swell from the kite view (m). */
	UPROPERTY(EditAnywhere, Category = "Course")
	float PoleHeightM = 4.0f;
	/** The ferry: the spot's boat drawn this much bigger. */
	UPROPERTY(EditAnywhere, Category = "Course")
	float FerryScale = 3.0f;

private:
	UStaticMeshComponent* AddShape(UStaticMesh* Mesh, const FVector& Location, const FVector& ScaleM, UMaterialInstanceDynamic* Material);
	UMaterialInstanceDynamic* MakeColour(const FLinearColor& Colour);
	void AddBuoy(const FVector& Location, bool bNamed, int32 MarkIndex);

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> SphereMesh;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CylinderMesh;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> BoatMesh;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> PropMaterial;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Shapes;
	/** One flag material per mark, recoloured by SetNextMark. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> MarkFlagMaterials;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Ferry;

	FCareerCourseDef Course;
	FVector CourseOrigin = FVector::ZeroVector;
	FVector CourseDownwind = FVector::ForwardVector;
	float CourseWaterZ = 0.0f;
	int32 NumBuoys = 0;
	int32 NumDriftFlags = 0;
};
