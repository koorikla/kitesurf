#include "Career/CareerCourseActor.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "KiteSurfUnits.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace CareerCourseActorPrivate
{
	// The game's soft cartoon palette (docs/graphics-epic.md): warm, saturated, never pure.
	const FLinearColor BuoyOrange(1.0f, 0.36f, 0.12f);
	const FLinearColor BobYellow(1.0f, 0.82f, 0.10f);
	const FLinearColor NextGreen(0.30f, 1.0f, 0.45f);
	const FLinearColor PassedWhite(0.85f, 0.88f, 0.90f);
	const FLinearColor FlagRed(0.95f, 0.15f, 0.20f);
	const FLinearColor PoleWhite(0.92f, 0.92f, 0.88f);
	/** Engine shapes are 100 cm across. */
	constexpr float ShapeCm = 100.0f;
	/** Drift line flags this far apart (m). */
	constexpr float DriftFlagSpacingM = 20.0f;
}

ACareerCourseActor::ACareerCourseActor()
{
	PrimaryActorTick.bCanEverTick = false;
	SetCanBeDamaged(false);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere"));
	SphereMesh = SphereFinder.Succeeded() ? SphereFinder.Object : nullptr;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder"));
	CylinderMesh = CylinderFinder.Succeeded() ? CylinderFinder.Object : nullptr;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube"));
	CubeMesh = CubeFinder.Succeeded() ? CubeFinder.Object : nullptr;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BoatFinder(TEXT("/Game/Meshes/SM_Boat"));
	BoatMesh = BoatFinder.Succeeded() ? BoatFinder.Object : nullptr;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> PropFinder(TEXT("/Game/Materials/M_WorldProp"));
	PropMaterial = PropFinder.Succeeded() ? PropFinder.Object : nullptr;
}

UMaterialInstanceDynamic* ACareerCourseActor::MakeColour(const FLinearColor& Colour)
{
	if (!PropMaterial)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(PropMaterial, this);
	MID->SetVectorParameterValue(TEXT("Color"), Colour);
	return MID;
}

UStaticMeshComponent* ACareerCourseActor::AddShape(UStaticMesh* Mesh, const FVector& Location, const FVector& ScaleM, UMaterialInstanceDynamic* Material)
{
	UStaticMeshComponent* Shape = NewObject<UStaticMeshComponent>(this);
	Shape->SetStaticMesh(Mesh);
	Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shape->SetGenerateOverlapEvents(false);
	Shape->SetCastShadow(false);
	Shape->SetupAttachment(RootComponent);
	Shape->RegisterComponent();
	Shape->SetWorldLocation(Location);
	Shape->SetWorldScale3D(ScaleM * KiteUnits::MToCm(1.0f) / CareerCourseActorPrivate::ShapeCm);
	if (Material)
	{
		Shape->SetMaterial(0, Material);
	}
	Shapes.Add(Shape);
	return Shape;
}

void ACareerCourseActor::AddBuoy(const FVector& Location, bool bNamed, int32 MarkIndex)
{
	using namespace CareerCourseActorPrivate;
	const float D = bNamed ? NamedBuoyDiameterM : BuoyDiameterM;
	const float Cm = KiteUnits::MToCm(1.0f);
	// The float, half under the water; the pole from its top, the flag at the pole's top.
	AddShape(SphereMesh, Location, FVector(D), MakeColour(bNamed ? BobYellow : BuoyOrange));
	const FVector PoleBase = Location + FVector(0.0f, 0.0f, 0.4f * D * Cm);
	AddShape(CylinderMesh, PoleBase + FVector(0.0f, 0.0f, 0.5f * PoleHeightM * Cm), FVector(0.12f, 0.12f, PoleHeightM), MakeColour(PoleWhite));
	if (MarkFlagMaterials.IsValidIndex(MarkIndex))
	{
		const float FlagW = 1.6f;
		const float FlagH = 1.1f;
		AddShape(CubeMesh, PoleBase + FVector(0.0f, 0.5f * FlagW * Cm, (PoleHeightM - 0.5f * FlagH) * Cm), FVector(0.06f, FlagW, FlagH), MarkFlagMaterials[MarkIndex]);
	}
	++NumBuoys;
}

void ACareerCourseActor::Build(const FCareerCourseDef& InCourse, const FVector& Origin, const FVector& Downwind, float WaterZ)
{
	using namespace CareerCourseActorPrivate;
	for (UStaticMeshComponent* Shape : Shapes)
	{
		if (Shape)
		{
			Shape->DestroyComponent();
		}
	}
	Shapes.Reset();
	MarkFlagMaterials.Reset();
	Ferry = nullptr;
	NumBuoys = 0;
	NumDriftFlags = 0;

	Course = InCourse;
	CourseOrigin = Origin;
	CourseDownwind = Downwind;
	CourseWaterZ = WaterZ;
	SetActorLocation(FVector(Origin.X, Origin.Y, WaterZ));

	auto At = [&](const FVector2D& P) { return CareerCourse::ToWorld(P, Origin, Downwind) + FVector(0.0f, 0.0f, WaterZ); };
	for (int32 I = 0; I < Course.Marks.Num(); ++I)
	{
		MarkFlagMaterials.Add(MakeColour(BuoyOrange));
	}
	for (int32 I = 0; I < Course.Marks.Num(); ++I)
	{
		const FCareerCourseMark& Mark = Course.Marks[I];
		AddBuoy(At(Mark.A), Mark.bNamedBuoy, I);
		if (Mark.Kind == ECareerMarkKind::Gate)
		{
			AddBuoy(At(Mark.B), Mark.bNamedBuoy, I);
		}
	}
	if (Course.bDriftLine)
	{
		const float Cm = KiteUnits::MToCm(1.0f);
		UMaterialInstanceDynamic* Pole = MakeColour(PoleWhite);
		UMaterialInstanceDynamic* Flag = MakeColour(FlagRed);
		for (float Y = -Course.DriftLineHalfWidthM; Y <= Course.DriftLineHalfWidthM + KINDA_SMALL_NUMBER; Y += DriftFlagSpacingM)
		{
			const FVector Base = At(FVector2D(Course.DriftLineDownwindM, Y));
			AddShape(CylinderMesh, Base + FVector(0.0f, 0.0f, 0.5f * PoleHeightM * Cm), FVector(0.12f, 0.12f, PoleHeightM), Pole);
			AddShape(CubeMesh, Base + FVector(0.0f, 0.0f, (PoleHeightM - 0.6f) * Cm), FVector(0.9f, 0.06f, 1.2f), Flag);
			++NumDriftFlags;
		}
	}
	if (Course.HasFerry() && BoatMesh)
	{
		Ferry = AddShape(BoatMesh, At(Course.FerryRoute[0]), FVector(FerryScale), nullptr); // the boat's own size x FerryScale (AddShape's m-to-shape factor is 1)
		SetFerryDistance(0.0f);
	}
	SetNextMark(0);
}

void ACareerCourseActor::SetNextMark(int32 NextMark)
{
	using namespace CareerCourseActorPrivate;
	for (int32 I = 0; I < MarkFlagMaterials.Num(); ++I)
	{
		if (UMaterialInstanceDynamic* MID = MarkFlagMaterials[I])
		{
			MID->SetVectorParameterValue(TEXT("Color"), I < NextMark ? PassedWhite : (I == NextMark ? NextGreen : BuoyOrange));
		}
	}
}

void ACareerCourseActor::SetFerryDistance(float DistanceM)
{
	if (!Ferry || !Course.HasFerry())
	{
		return;
	}
	FVector2D Direction;
	const FVector2D P = CareerCourse::PointAlongRoute(Course.FerryRoute, DistanceM, &Direction);
	const FVector WorldDir = CareerCourse::ToWorld(Direction, FVector::ZeroVector, CourseDownwind) - CareerCourse::ToWorld(FVector2D::ZeroVector, FVector::ZeroVector, CourseDownwind);
	Ferry->SetWorldLocationAndRotation(CareerCourse::ToWorld(P, CourseOrigin, CourseDownwind) + FVector(0.0f, 0.0f, CourseWaterZ), WorldDir.Rotation());
}

FVector ACareerCourseActor::GetFerryLocation() const
{
	return Ferry ? Ferry->GetComponentLocation() : FVector::ZeroVector;
}

FVector ACareerCourseActor::GetMarkBuoyLocation(int32 MarkIndex, int32 End) const
{
	if (!Course.Marks.IsValidIndex(MarkIndex))
	{
		return FVector::ZeroVector;
	}
	const FCareerCourseMark& Mark = Course.Marks[MarkIndex];
	return CareerCourse::ToWorld(End == 0 ? Mark.A : Mark.B, CourseOrigin, CourseDownwind) + FVector(0.0f, 0.0f, CourseWaterZ);
}
