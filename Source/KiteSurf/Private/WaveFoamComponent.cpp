#include "WaveFoamComponent.h"
#include "BoardMovementComponent.h"
#include "WaterFxBudget.h"
#include "WaterFxCommon.h"

UWaveFoamComponent::UWaveFoamComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;

	MaxPatches = WaterFxBudget::CrestFoam;
	FieldRadiusCm = 9500.0f; // 95 m
	ClearRadiusCm = 500.0f;
	SamplesPerSecond = 420.0f;
	CalmWaveHeightCm = 18.0f;
	HeavyWaveHeightCm = 220.0f;
	FoamLifetime = 4.0f;
	MinLengthCm = 350.0f;
	MaxLengthCm = 1100.0f;
	MaxOpacity = 0.85f;

	Random.Initialize(90210);
}

void UWaveFoamComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* Owner = GetOwner();
	BoardMovement = Owner ? Owner->FindComponentByClass<UBoardMovementComponent>() : nullptr;
	if (BoardMovement)
	{
		AddTickPrerequisiteActor(Owner);
	}
	Instances = WaterFx::CreatePool(Owner, TEXT("CrestFoam"), WaterFx::PlaneMeshPath, WaterFx::FoamMaterialPath, MaxPatches, WaterFx::FoamCustomFloats);
}

void UWaveFoamComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const bool bShow = WaterFx::IsEnabled();
	WaterFx::SetPoolVisible(Instances, bShow);
	if (!bShow)
	{
		return;
	}
	Simulate(DeltaTime);
	UpdateInstances();
}

float UWaveFoamComponent::GetSeaState() const
{
	return FMath::Clamp((CrestHeightCm - CalmWaveHeightCm) / FMath::Max(HeavyWaveHeightCm - CalmWaveHeightCm, 1.0f), 0.0f, 1.0f);
}

void UWaveFoamComponent::Simulate(float DeltaTime)
{
	for (int32 Index = Foam.Num() - 1; Index >= 0; --Index)
	{
		Foam[Index].Age += DeltaTime;
		if (Foam[Index].Age >= Foam[Index].Lifetime)
		{
			Foam.RemoveAtSwap(Index, EAllowShrinking::No);
		}
	}

	const AActor* Owner = GetOwner();
	if (!BoardMovement && Owner)
	{
		BoardMovement = Owner->FindComponentByClass<UBoardMovementComponent>();
	}
	if (!Owner || !BoardMovement || DeltaTime <= 0.0f)
	{
		return;
	}

	const FVector2D Centre(Owner->GetActorLocation());
	// The crest height follows the sea down slowly (a spot's waves do not change; a reset far away might).
	CrestHeightCm *= FMath::Exp(-DeltaTime / 20.0f);

	SampleDebt = FMath::Min(SampleDebt + SamplesPerSecond * DeltaTime, 64.0f);
	while (SampleDebt >= 1.0f)
	{
		SampleDebt -= 1.0f;

		// Even over the ring between the clear radius and the field's edge.
		const float Radius = FMath::Sqrt(FMath::Lerp(FMath::Square(ClearRadiusCm), FMath::Square(FieldRadiusCm), Random.FRand()));
		const FVector2D Position = Centre + FVector2D(Radius, 0.0f).GetRotated(Random.FRandRange(0.0f, 360.0f));
		float Height = 0.0f;
		FVector Normal = FVector::UpVector;
		BoardMovement->SampleWaterSurface(FVector(Position, 0.0f), Height, Normal);

		if (!bHasMean)
		{
			MeanHeightCm = Height;
			bHasMean = true;
		}
		MeanHeightCm += (Height - MeanHeightCm) * 0.004f;
		const float Above = Height - MeanHeightCm;
		CrestHeightCm = FMath::Max(CrestHeightCm, Above);

		// Which way the crests run: across the slope. Averaged as a doubled angle, weighted by the slope.
		const FVector2D Slope(Normal.X, Normal.Y);
		if (Slope.SizeSquared() > 1.e-6f)
		{
			const float Angle2 = 2.0f * FMath::Atan2(Slope.Y, Slope.X);
			CrestAxis2 += (FVector2D(FMath::Cos(Angle2), FMath::Sin(Angle2)) * Slope.Size() - CrestAxis2) * 0.02f;
		}

		const float SeaState = GetSeaState();
		if (SeaState <= 0.0f || Foam.Num() >= MaxPatches)
		{
			continue;
		}
		// A storm whitens every crest from well down its back; a light sea only the tops of the highest.
		const float Crest = Above / FMath::Max(CrestHeightCm, 1.0f);
		const float Threshold = FMath::Lerp(0.82f, 0.5f, SeaState);
		if (Crest < Threshold || Random.FRand() > FMath::Lerp(0.03f, 1.0f, FMath::Pow(SeaState, 1.5f)))
		{
			continue;
		}

		FCrestFoam& Patch = Foam.AddDefaulted_GetRef();
		Patch.Position = Position;
		// Along the crest: a quarter turn from the way the slope faces, with a little scatter.
		Patch.YawDeg = FMath::RadiansToDegrees(0.5f * FMath::Atan2(CrestAxis2.Y, CrestAxis2.X)) + 90.0f + Random.FRandRange(-14.0f, 14.0f);
		Patch.Age = 0.0f;
		Patch.Lifetime = FoamLifetime * Random.FRandRange(0.7f, 1.0f);
		Patch.LengthCm = FMath::Lerp(MinLengthCm, MaxLengthCm, SeaState) * Random.FRandRange(0.7f, 1.3f);
		// A light sea's whitecaps are small flecks; a storm's are long streaks along the crest.
		Patch.WidthCm = Patch.LengthCm * FMath::Lerp(0.55f, 0.3f, SeaState) * Random.FRandRange(0.8f, 1.2f);
		Patch.Opacity = MaxOpacity * FMath::Lerp(0.45f, 1.0f, SeaState) * FMath::Clamp((Crest - Threshold) / 0.15f, 0.4f, 1.0f);
		Patch.BirthHeightCm = Above;
	}
}

void UWaveFoamComponent::UpdateInstances()
{
	if (!Instances)
	{
		return;
	}
	const int32 Count = Instances->GetInstanceCount();
	TArray<FTransform> Transforms;
	Transforms.Init(WaterFx::HiddenTransform(), Count);
	for (int32 Index = 0; Index < FMath::Min(Count, Foam.Num()); ++Index)
	{
		const FCrestFoam& Patch = Foam[Index];
		const float Life = FMath::Clamp(Patch.Age / Patch.Lifetime, 0.0f, 1.0f);
		// It spreads a little down the back of the wave as it ages.
		Transforms[Index] = WaterFx::FoamTransform(BoardMovement, Patch.Position, Patch.YawDeg, Patch.LengthCm, Patch.WidthCm * (1.0f + 0.6f * Life));
		// In over a few frames, so a whitecap breaks rather than pops; out slowly, breaking up as it goes.
		Instances->SetCustomDataValue(Index, 0, Patch.Opacity * FMath::Min(Patch.Age / 0.3f, 1.0f) * (1.0f - Life), false);
		Instances->SetCustomDataValue(Index, 1, 0.9f * Life, false);
		Instances->SetCustomDataValue(Index, 2, 0.0f, false);
	}
	Instances->BatchUpdateInstancesTransforms(0, Transforms, true, true, false);
}
