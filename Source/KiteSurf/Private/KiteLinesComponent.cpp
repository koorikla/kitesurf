#include "KiteLinesComponent.h"
#include "BoardMovementComponent.h"
#include "KiteSurfUnits.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"

namespace
{
	constexpr float CmPerM = KiteUnits::CmPerM;
	// A line is never drawn as carrying less than this (N), so the sag formula has no pole at zero tension.
	constexpr float MinLineTensionN = 0.5f;
	// A line's start moving further than this in a frame (cm) is a respawn or a relaunch, not a ride: no transition.
	constexpr float TeleportCm = 3000.0f;
	// The water is only sampled for a line that comes within this of the water under its start (cm): the tallest swell.
	constexpr float WaterCheckHeightCm = 600.0f;

	const FLinearColor LineColour(0.30f, 0.315f, 0.34f);	// soft grey Dyneema, drawn faint: a shade under the sky and over deep water
	const FLinearColor LeftColour(0.50f, 0.17f, 0.15f);	// muted red: the left steering line
	const FLinearColor RightColour(0.15f, 0.22f, 0.50f);	// muted blue: the right steering line
}

float KiteLineShape::TensionSagCm(float ChordCm, float TensionN, float LoadNPerM)
{
	const float LengthM = FMath::Max(ChordCm, 0.0f) / CmPerM;
	return FMath::Max(LoadNPerM, 0.0f) * LengthM * LengthM / (8.0f * FMath::Max(TensionN, MinLineTensionN)) * CmPerM;
}

float KiteLineShape::ArcLengthCm(float ChordCm, float SagCm)
{
	const float Chord = FMath::Max(ChordCm, 0.0f);
	const float Sag = FMath::Abs(SagCm);
	if (Sag < 1.e-3f * FMath::Max(Chord, 1.0f))
	{
		return Chord + (Chord > 0.0f ? 8.0f * Sag * Sag / (3.0f * Chord) : 2.0f * Sag);
	}
	if (Chord < UE_KINDA_SMALL_NUMBER)
	{
		return 2.0f * Sag;
	}
	// y = 4 s x (1 - x / d) / d: half of sqrt(d^2 + 16 s^2) plus d^2 / (8 s) * asinh(4 s / d).
	const float Slope = 4.0f * Sag / Chord;
	return 0.5f * Chord * (FMath::Sqrt(1.0f + Slope * Slope) + FMath::Loge(Slope + FMath::Sqrt(1.0f + Slope * Slope)) / Slope);
}

float KiteLineShape::SlackSagCm(float ChordCm, float SlackCm)
{
	const float Chord = FMath::Max(ChordCm, 0.0f);
	const float Slack = FMath::Max(SlackCm, 0.0f);
	if (Slack <= 0.0f || Chord <= 0.0f)
	{
		return 0.0f;
	}
	// A shallow parabola of sag s is d + 8 s^2 / (3 d) long: that sag is a little short for a deep one.
	float Low = FMath::Sqrt(3.0f * Chord * Slack / 8.0f);
	float High = Low;
	const float Target = Chord + Slack;
	for (int32 Step = 0; Step < 8 && ArcLengthCm(Chord, High) < Target; ++Step)
	{
		Low = High;
		High *= 1.5f;
	}
	for (int32 Step = 0; Step < 24; ++Step)
	{
		const float Middle = 0.5f * (Low + High);
		(ArcLengthCm(Chord, Middle) < Target ? Low : High) = Middle;
	}
	return 0.5f * (Low + High);
}

FVector KiteLineShape::Point(const FVector& Start, const FVector& End, const FVector& Sag, float T)
{
	return FMath::Lerp(Start, End, T) + Sag * (4.0f * T * (1.0f - T));
}

void KiteLineShape::SpringTo(FVector& Value, FVector& Velocity, const FVector& Target, float AngularFrequency, float DeltaSeconds)
{
	if (DeltaSeconds <= 0.0f || AngularFrequency <= 0.0f)
	{
		return;
	}
	// x'' = -2 w x' - w^2 x about the target: x(t) = (x0 + (v0 + w x0) t) e^(-w t).
	const FVector Offset = Value - Target;
	const FVector Slope = Velocity + Offset * AngularFrequency;
	const float Decay = FMath::Exp(-AngularFrequency * DeltaSeconds);
	Value = Target + (Offset + Slope * DeltaSeconds) * Decay;
	Velocity = (Velocity - Slope * (AngularFrequency * DeltaSeconds)) * Decay;
}

UKiteLinesComponent::UKiteLinesComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	// Drawn in world space from wherever the kite says the ends are; never moved by a parent.
	SetUsingAbsoluteLocation(true);
	SetUsingAbsoluteRotation(true);
	SetUsingAbsoluteScale(true);
	Mobility = EComponentMobility::Movable;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	CastShadow = false; // a 1.2 mm line casts none worth its cost
	bUseComplexAsSimpleCollision = false;
	bUseAsyncCooking = false;
}

float UKiteLinesComponent::GetTensionShare(EKiteLine Line)
{
	// A sheeted kite flies mostly on its front lines; the back lines steer and carry the rest.
	return Line == EKiteLine::SteerLeft || Line == EKiteLine::SteerRight ? 0.2f : 0.3f;
}

FLinearColor UKiteLinesComponent::GetLineColour(EKiteLine Line, float DistanceCm)
{
	if (Line != EKiteLine::SteerLeft && Line != EKiteLine::SteerRight)
	{
		return LineColour;
	}
	const float Fade = FMath::Clamp((DistanceCm - ColouredLengthCm) / ColourFadeCm, 0.0f, 1.0f);
	return FMath::Lerp(Line == EKiteLine::SteerLeft ? LeftColour : RightColour, LineColour, Fade);
}

void UKiteLinesComponent::SetInput(const FKiteLinesInput& InInput)
{
	const bool bPlace = !bHasInput;
	Input = InInput;
	bHasInput = true;
	if (bPlace)
	{
		for (int32 Index = 0; Index < NumLines; ++Index)
		{
			FLineState& Line = Lines[Index];
			Line.Sag = GetSagTarget(Index, FVector::ZeroVector);
			Line.LastTarget = Line.Sag;
			Line.bLastSlack = GetSlackCm() > 0.0f;
			Line.SagVelocity = FVector::ZeroVector;
			Line.LastStart = Input.Start[Index];
		}
		RebuildMesh();
	}
}

float UKiteLinesComponent::GetSlackCm() const
{
	return FMath::Max(Input.LineLengthCm - Input.KiteDistanceCm - SlackDeadbandCm, 0.0f);
}

float UKiteLinesComponent::GetRestLengthCm(EKiteLine Line) const
{
	const float RestCm = Input.RestLengthCm[static_cast<int32>(Line)];
	return RestCm > 0.0f ? RestCm : Input.LineLengthCm;
}

float UKiteLinesComponent::GetLineSlackCm(EKiteLine Line) const
{
	const int32 Index = static_cast<int32>(Line);
	const float SlackCm = GetSlackCm();
	if (Input.RestLengthCm[Index] <= 0.0f)
	{
		return SlackCm;
	}
	// No more line than there is: what the rest length leaves over the chord.
	return FMath::Clamp(Input.RestLengthCm[Index] - static_cast<float>(FVector::Dist(Input.Start[Index], Input.End[Index])), 0.0f, SlackCm);
}

FVector UKiteLinesComponent::GetSagTarget(int32 Index, const FVector& PreviousSag) const
{
	const FVector Chord = Input.End[Index] - Input.Start[Index];
	const float ChordCm = Chord.Size();
	if (ChordCm < 1.0f)
	{
		return FVector::ZeroVector;
	}
	const FVector Along = Chord / ChordCm;

	// What pushes the line sideways (N per metre): its weight, and the air across it.
	const FVector AirMS = Input.AirVelocity / CmPerM;
	const FVector AirAcross = AirMS - FVector::DotProduct(AirMS, Along) * Along;
	FVector Load = FVector(0.0f, 0.0f, -LineWeightNPerM) + AirAcross * (LineDragNPerMPerMS2 * AirAcross.Size());
	Load -= FVector::DotProduct(Load, Along) * Along;
	const float LoadNPerM = Load.Size();

	FVector Direction;
	if (LoadNPerM > UE_KINDA_SMALL_NUMBER)
	{
		Direction = Load / LoadNPerM;
	}
	else
	{
		// A line hanging straight down in still air: keep the side it was on.
		Direction = (PreviousSag - FVector::DotProduct(PreviousSag, Along) * Along).GetSafeNormal();
	}

	const float TensionN = FMath::Max(Input.TensionN, 0.0f) * GetTensionShare(static_cast<EKiteLine>(Index));
	float SagCm = FMath::Min(KiteLineShape::TensionSagCm(ChordCm, TensionN, LoadNPerM), MaxTautSagFraction * ChordCm);
	const float SlackCm = GetLineSlackCm(static_cast<EKiteLine>(Index));
	if (SlackCm > 0.0f)
	{
		// The same length of line between ends that are closer: the parabola that is exactly the slack longer than the chord.
		SagCm = FMath::Min(FMath::Max(SagCm, KiteLineShape::SlackSagCm(ChordCm, SlackCm)), MaxSlackSagFraction * ChordCm);
	}
	return Direction * SagCm;
}

void UKiteLinesComponent::Advance(float DeltaSeconds)
{
	if (!bHasInput)
	{
		return;
	}
	const bool bSlack = GetSlackCm() > 0.0f;
	for (int32 Index = 0; Index < NumLines; ++Index)
	{
		FLineState& Line = Lines[Index];
		const FVector Target = GetSagTarget(Index, Line.Sag);
		if (FVector::DistSquared(Input.Start[Index], Line.LastStart) > FMath::Square(TeleportCm))
		{
			Line.Sag = Target;
			Line.SagVelocity = FVector::ZeroVector;
		}
		else
		{
			// Over the frame the target went from the last one to this one: aiming at the middle keeps the
			// result the same whether the time came in few long frames or many short ones. A line that went
			// slack or came tight did so at the end of the frame, whatever its length.
			const FVector FrameTarget = bSlack == Line.bLastSlack ? (Line.LastTarget + Target) * 0.5f : Line.LastTarget;
			// Falling into a sag is slow; a line that takes load again pulls straight at once.
			const float Rate = Line.bLastSlack ? SagRate : TightenRate;
			KiteLineShape::SpringTo(Line.Sag, Line.SagVelocity, FrameTarget, Rate, DeltaSeconds);
		}
		// A line cannot be longer than it is: as its ends move apart the sag is gone at once, not eased out.
		const double TargetSize = Target.Size();
		const double SagSize = Line.Sag.Size();
		if (SagSize > TargetSize && SagSize > UE_KINDA_SMALL_NUMBER)
		{
			Line.Sag *= TargetSize / SagSize;
			Line.SagVelocity *= TargetSize / SagSize;
		}
		Line.bLastSlack = bSlack;
		Line.LastTarget = Target;
		Line.LastStart = Input.Start[Index];
	}
	RebuildMesh();
}

void UKiteLinesComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Advance(DeltaTime);
}

void UKiteLinesComponent::ComputePoints(int32 Index, FVector* OutPoints) const
{
	ComputeShape(Index, OutPoints);
	// A line cannot be longer than it is, whatever its sag, its spring or the water made of it.
	LimitToRestLength(Index, OutPoints);
}

void UKiteLinesComponent::ComputeShape(int32 Index, FVector* OutPoints) const
{
	const FVector& Start = Input.Start[Index];
	const FVector& End = Input.End[Index];
	// The sag is kept across the line as its ends move.
	const FVector Along = (End - Start).GetSafeNormal();
	const FVector Sag = Lines[Index].Sag - FVector::DotProduct(Lines[Index].Sag, Along) * Along;

	float LowestZ = FMath::Min(Start.Z, End.Z);
	for (int32 Point = 0; Point <= NumSegments; ++Point)
	{
		OutPoints[Point] = KiteLineShape::Point(Start, End, Sag, static_cast<float>(Point) / NumSegments);
		LowestZ = FMath::Min(LowestZ, OutPoints[Point].Z);
	}

	// A sagging line lies on the water. Only a line that hangs below both its ends near the water is checked.
	if (LowestZ >= FMath::Min(Start.Z, End.Z) - 1.0f)
	{
		return;
	}
	const AActor* Owner = GetOwner();
	const UBoardMovementComponent* Board = Owner ? Owner->FindComponentByClass<UBoardMovementComponent>() : nullptr;
	if (!Board)
	{
		return;
	}
	float WaterZ = 0.0f;
	FVector WaterNormal;
	Board->SampleWaterSurface(Start, WaterZ, WaterNormal);
	if (LowestZ > WaterZ + WaterCheckHeightCm)
	{
		return;
	}
	for (int32 Point = 1; Point < NumSegments; ++Point)
	{
		// Never lifted above the straight line between the ends, which may themselves be in the water.
		const float ChordZ = FMath::Lerp(Start.Z, End.Z, static_cast<float>(Point) / NumSegments);
		Board->SampleWaterSurface(OutPoints[Point], WaterZ, WaterNormal);
		OutPoints[Point].Z = FMath::Max(OutPoints[Point].Z, FMath::Min(WaterZ + WaterClearanceCm, ChordZ));
	}
}

void UKiteLinesComponent::LimitToRestLength(int32 Index, FVector* Points) const
{
	const float RestCm = Input.RestLengthCm[Index];
	if (RestCm <= 0.0f)
	{
		return;
	}
	auto LengthCm = [Points]()
	{
		double Sum = 0.0;
		for (int32 Point = 1; Point <= NumSegments; ++Point)
		{
			Sum += FVector::Dist(Points[Point - 1], Points[Point]);
		}
		return Sum;
	};
	const FVector Start = Points[0];
	const FVector End = Points[NumSegments];
	const double ChordCm = FVector::Dist(Start, End);
	// The bow's extra length goes with the square of its depth: pull the points towards the chord by the root of what is allowed.
	for (int32 Pass = 0; Pass < 4; ++Pass)
	{
		const double Length = LengthCm();
		if (Length <= RestCm)
		{
			return;
		}
		const double Allowed = FMath::Max(RestCm - ChordCm, 0.0);
		const double Keep = Length - ChordCm > UE_KINDA_SMALL_NUMBER ? 0.98 * FMath::Sqrt(Allowed / (Length - ChordCm)) : 0.0;
		for (int32 Point = 1; Point < NumSegments; ++Point)
		{
			const FVector OnChord = FMath::Lerp(Start, End, static_cast<double>(Point) / NumSegments);
			Points[Point] = OnChord + (Points[Point] - OnChord) * Keep;
		}
	}
	if (LengthCm() > RestCm)
	{
		// Whatever shape that was: the straight line between the ends is the shortest there is.
		for (int32 Point = 1; Point < NumSegments; ++Point)
		{
			Points[Point] = FMath::Lerp(Start, End, static_cast<double>(Point) / NumSegments);
		}
	}
}

void UKiteLinesComponent::RebuildMesh()
{
	if (!bHasInput)
	{
		return;
	}
	const int32 NumRings = NumSegments + 1;
	const int32 NumVertices = NumLines * NumRings * NumSides;
	MeshVertices.SetNumUninitialized(NumVertices, EAllowShrinking::No);
	MeshNormals.SetNumUninitialized(NumVertices, EAllowShrinking::No);

	// Vertices are kept relative to the power lines' start, so they stay exact however far the rider has gone.
	const FVector Origin = Input.Start[static_cast<int32>(EKiteLine::PowerLeft)];

	FVector Points[NumSegments + 1];
	for (int32 Index = 0; Index < NumLines; ++Index)
	{
		ComputePoints(Index, Points);
		// One side axis for the whole line, across the chord, so the tube does not twist along it.
		const FVector Along = (Points[NumSegments] - Points[0]).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		FVector Side = FVector::CrossProduct(Along, FVector::UpVector);
		if (Side.SizeSquared() < 0.01f)
		{
			Side = FVector::CrossProduct(Along, FVector::ForwardVector);
		}
		Side.Normalize();

		for (int32 Ring = 0; Ring < NumRings; ++Ring)
		{
			const FVector Tangent = (Points[FMath::Min(Ring + 1, NumSegments)] - Points[FMath::Max(Ring - 1, 0)]).GetSafeNormal(UE_SMALL_NUMBER, Along);
			const FVector AxisA = (Side - FVector::DotProduct(Side, Tangent) * Tangent).GetSafeNormal(UE_SMALL_NUMBER, Side);
			const FVector AxisB = FVector::CrossProduct(Tangent, AxisA);
			const FVector Centre = Points[Ring] - Origin;
			const int32 First = (Index * NumRings + Ring) * NumSides;
			for (int32 SideIndex = 0; SideIndex < NumSides; ++SideIndex)
			{
				float Sin, Cos;
				FMath::SinCos(&Sin, &Cos, UE_TWO_PI * SideIndex / NumSides);
				const FVector Normal = AxisA * Cos + AxisB * Sin;
				MeshVertices[First + SideIndex] = Centre + Normal * LineRadiusCm;
				MeshNormals[First + SideIndex] = Normal;
			}
		}
	}

	SetWorldLocationAndRotation(Origin, FQuat::Identity);

	if (!bSectionCreated)
	{
		TArray<int32> Triangles;
		Triangles.Reserve(NumTriangles * 3);
		TArray<FLinearColor> Colours;
		Colours.SetNumUninitialized(NumVertices);
		for (int32 Index = 0; Index < NumLines; ++Index)
		{
			const float LengthCm = FVector::Dist(Input.Start[Index], Input.End[Index]);
			for (int32 Ring = 0; Ring < NumRings; ++Ring)
			{
				const int32 First = (Index * NumRings + Ring) * NumSides;
				const FLinearColor Colour = GetLineColour(static_cast<EKiteLine>(Index), LengthCm * Ring / NumSegments);
				for (int32 SideIndex = 0; SideIndex < NumSides; ++SideIndex)
				{
					Colours[First + SideIndex] = Colour;
					if (Ring < NumSegments)
					{
						const int32 A = First + SideIndex;
						const int32 B = First + (SideIndex + 1) % NumSides;
						Triangles.Append({ A, A + NumSides, B, B, A + NumSides, B + NumSides });
					}
				}
			}
		}
		// The colours go in as they are (linear): M_KiteLines reads them as the base colour.
		CreateMeshSection_LinearColor(0, MeshVertices, Triangles, MeshNormals, TArray<FVector2D>(), Colours, TArray<FProcMeshTangent>(), false, false);
		if (UMaterialInterface* LineMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_KiteLines.M_KiteLines")))
		{
			SetMaterial(0, LineMaterial);
		}
		bSectionCreated = true;
	}
	else
	{
		UpdateMeshSection_LinearColor(0, MeshVertices, MeshNormals, TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>());
	}
}

void UKiteLinesComponent::GetLinePoints(EKiteLine Line, TArray<FVector>& OutPoints) const
{
	OutPoints.SetNumUninitialized(NumSegments + 1);
	if (bHasInput)
	{
		ComputePoints(static_cast<int32>(Line), OutPoints.GetData());
	}
	else
	{
		for (FVector& Point : OutPoints)
		{
			Point = FVector::ZeroVector;
		}
	}
}

FVector UKiteLinesComponent::GetLineStart(EKiteLine Line) const
{
	return Input.Start[static_cast<int32>(Line)];
}

FVector UKiteLinesComponent::GetLineEnd(EKiteLine Line) const
{
	return Input.End[static_cast<int32>(Line)];
}

FVector UKiteLinesComponent::GetLineSag(EKiteLine Line) const
{
	const int32 Index = static_cast<int32>(Line);
	const FVector Along = (Input.End[Index] - Input.Start[Index]).GetSafeNormal();
	return Lines[Index].Sag - FVector::DotProduct(Lines[Index].Sag, Along) * Along;
}

float UKiteLinesComponent::GetMaxDeviationCm(EKiteLine Line) const
{
	TArray<FVector> Points;
	GetLinePoints(Line, Points);
	const FVector Start = GetLineStart(Line);
	const FVector End = GetLineEnd(Line);
	float MaxCm = 0.0f;
	for (const FVector& Point : Points)
	{
		MaxCm = FMath::Max(MaxCm, static_cast<float>(FMath::PointDistToSegment(Point, Start, End)));
	}
	return MaxCm;
}

float UKiteLinesComponent::GetLineLengthCm(EKiteLine Line) const
{
	const int32 Index = static_cast<int32>(Line);
	return static_cast<float>(FVector::Dist(Input.Start[Index], Input.End[Index])) + GetLineSlackCm(Line);
}

float UKiteLinesComponent::GetDrawnLengthCm(EKiteLine Line) const
{
	TArray<FVector> Points;
	GetLinePoints(Line, Points);
	float LengthCm = 0.0f;
	for (int32 Point = 1; Point < Points.Num(); ++Point)
	{
		LengthCm += static_cast<float>(FVector::Dist(Points[Point - 1], Points[Point]));
	}
	return LengthCm;
}
