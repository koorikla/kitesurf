#include "Career/CareerCourse.h"

#include "KiteSurfUnits.h"

// --- CareerCourse ---

namespace CareerCoursePrivate
{
	FVector FlatDownwind(const FVector& Downwind)
	{
		const FVector Flat = FVector(Downwind.X, Downwind.Y, 0.0f).GetSafeNormal();
		return Flat.IsNearlyZero() ? FVector::ForwardVector : Flat;
	}

	/** Bearing of P from the centre C (deg, atan2 in Unreal's frame: increasing clockwise seen from above). */
	float Bearing(const FVector2D& C, const FVector2D& P)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(P.Y - C.Y, P.X - C.X));
	}
}

FVector CareerCourse::ToWorld(const FVector2D& CourseM, const FVector& Origin, const FVector& Downwind)
{
	const FVector D = CareerCoursePrivate::FlatDownwind(Downwind);
	const FVector Right(-D.Y, D.X, 0.0f);
	return FVector(Origin.X, Origin.Y, 0.0f) + (D * CourseM.X + Right * CourseM.Y) * KiteUnits::MToCm(1.0f);
}

FVector2D CareerCourse::ToCourse(const FVector& World, const FVector& Origin, const FVector& Downwind)
{
	const FVector D = CareerCoursePrivate::FlatDownwind(Downwind);
	const FVector Right(-D.Y, D.X, 0.0f);
	const FVector Offset(World.X - Origin.X, World.Y - Origin.Y, 0.0f);
	return FVector2D(FVector::DotProduct(Offset, D), FVector::DotProduct(Offset, Right)) / KiteUnits::MToCm(1.0f);
}

FCareerCourseMark CareerCourse::MakeGate(const FVector2D& A, const FVector2D& B)
{
	FCareerCourseMark Mark;
	Mark.Kind = ECareerMarkKind::Gate;
	Mark.A = A;
	Mark.B = B;
	return Mark;
}

float CareerCourse::SideOf(const FVector2D& A, const FVector2D& B, const FVector2D& P)
{
	return FVector2D::CrossProduct(B - A, P - A);
}

bool CareerCourse::SegmentsCross(const FVector2D& P0, const FVector2D& P1, const FVector2D& A, const FVector2D& B)
{
	const float S0 = SideOf(A, B, P0);
	const float S1 = SideOf(A, B, P1);
	// The track has to leave one side: a start on the line does not count, an end on it does.
	if (S0 == 0.0f || (S1 != 0.0f && (S0 > 0.0f) == (S1 > 0.0f)))
	{
		return false;
	}
	// And the crossing point has to be between the buoys: A and B on opposite sides of the track.
	const float T0 = SideOf(P0, P1, A);
	const float T1 = SideOf(P0, P1, B);
	return (T0 >= 0.0f && T1 <= 0.0f) || (T0 <= 0.0f && T1 >= 0.0f);
}

bool CareerCourse::PassesGate(const FVector2D& P0, const FVector2D& P1, const FVector2D& A, const FVector2D& B)
{
	return SideOf(A, B, P0) < 0.0f && SegmentsCross(P0, P1, A, B);
}

bool CareerCourse::JumpsOver(const FVector2D& TakeOff, const FVector2D& Landing, const FVector2D& A, const FVector2D& B)
{
	const float S0 = SideOf(A, B, TakeOff);
	const float S1 = SideOf(A, B, Landing);
	// Strictly opposite sides: landing on the line is not over it.
	return ((S0 < 0.0f && S1 > 0.0f) || (S0 > 0.0f && S1 < 0.0f)) && SegmentsCross(TakeOff, Landing, A, B);
}

float CareerCourse::RouteLengthM(const TArray<FVector2D>& Route)
{
	float Length = 0.0f;
	for (int32 I = 1; I < Route.Num(); ++I)
	{
		Length += FVector2D::Distance(Route[I - 1], Route[I]);
	}
	return Length;
}

FVector2D CareerCourse::PointAlongRoute(const TArray<FVector2D>& Route, float DistanceM, FVector2D* OutDirection)
{
	if (Route.Num() == 0)
	{
		return FVector2D::ZeroVector;
	}
	FVector2D Direction(1.0f, 0.0f);
	float Left = FMath::Max(DistanceM, 0.0f);
	for (int32 I = 1; I < Route.Num(); ++I)
	{
		const FVector2D Leg = Route[I] - Route[I - 1];
		const float LegLength = Leg.Size();
		if (LegLength <= KINDA_SMALL_NUMBER)
		{
			continue;
		}
		Direction = Leg / LegLength;
		if (Left <= LegLength)
		{
			if (OutDirection)
			{
				*OutDirection = Direction;
			}
			return Route[I - 1] + Direction * Left;
		}
		Left -= LegLength;
	}
	if (OutDirection)
	{
		*OutDirection = Direction;
	}
	return Route.Last();
}

FString CareerCourse::FaultLine(ECareerCourseFault Fault)
{
	switch (Fault)
	{
	case ECareerCourseFault::DriftLine: return TEXT("Dragged downwind past the flags. Run over.");
	case ECareerCourseFault::Aground:   return TEXT("Dragged onto the sand. Run over.");
	default:                            return FString();
	}
}

// --- FCareerCourseRun ---

void FCareerCourseRun::Begin(const FCareerCourseDef& InCourse, const FVector2D& StartM, float InStartSeconds)
{
	Course = InCourse;
	bActive = true;
	bHasPosition = true;
	LastPosition = StartM;
	StartSeconds = InStartSeconds;
	LatestSeconds = InStartSeconds;
	NextMark = 0;
	GatesPassed = 0;
	FirstMarkSeconds = 0.0f;
	FinishSeconds = 0.0f;
	WoundDeg = 0.0f;
	bWinding = false;
	Fault = ECareerCourseFault::None;
	JumpsOver = 0;
}

void FCareerCourseRun::AddPosition(const FVector2D& PositionM, float Seconds)
{
	if (!bActive)
	{
		return;
	}
	LatestSeconds = FMath::Max(Seconds, LatestSeconds);
	const FVector2D From = bHasPosition ? LastPosition : PositionM;
	LastPosition = PositionM;
	bHasPosition = true;
	if (NextMark < Course.Marks.Num())
	{
		TryPassNext(From, PositionM, Seconds);
	}
	if (Course.bDriftLine && From.X < Course.DriftLineDownwindM && PositionM.X >= Course.DriftLineDownwindM)
	{
		Fault = ECareerCourseFault::DriftLine;
		bActive = false;
	}
}

void FCareerCourseRun::NotifyAground()
{
	if (bActive && Course.bAgroundEndsRun)
	{
		Fault = ECareerCourseFault::Aground;
		bActive = false;
	}
}

void FCareerCourseRun::AddLandedJump(const FVector2D& TakeOffM, const FVector2D& LandingM)
{
	if (!bActive)
	{
		return;
	}
	for (const FCareerCourseObstacle& Obstacle : Course.Obstacles)
	{
		if (CareerCourse::JumpsOver(TakeOffM, LandingM, Obstacle.A, Obstacle.B))
		{
			++JumpsOver;
			return;
		}
	}
}

void FCareerCourseRun::TryPassNext(const FVector2D& From, const FVector2D& To, float Seconds)
{
	const FCareerCourseMark& Mark = Course.Marks[NextMark];
	bool bPassed = false;
	if (Mark.Kind == ECareerMarkKind::Gate)
	{
		bPassed = CareerCourse::PassesGate(From, To, Mark.A, Mark.B);
	}
	else
	{
		// Wind up the turn round the buoy while the track is near it; leaving the circle starts it again.
		const bool bNear = FVector2D::Distance(To, Mark.A) <= Mark.RoundRadiusM;
		const float Bearing = CareerCoursePrivate::Bearing(Mark.A, To);
		if (!bNear)
		{
			bWinding = false;
			WoundDeg = 0.0f;
		}
		else if (!bWinding)
		{
			bWinding = true;
			WoundDeg = 0.0f;
			LastBearingDeg = Bearing;
		}
		else
		{
			WoundDeg += FMath::FindDeltaAngleDegrees(LastBearingDeg, Bearing);
			LastBearingDeg = Bearing;
		}
		// Clockwise seen from above (the bearing growing in Unreal's frame) keeps the buoy on the right.
		const float Wanted = Mark.Side == ECareerRoundingSide::Right ? WoundDeg : -WoundDeg;
		bPassed = Wanted >= Mark.RoundDegrees;
	}
	if (!bPassed)
	{
		return;
	}
	if (NextMark == 0)
	{
		FirstMarkSeconds = Seconds;
	}
	GatesPassed += Mark.Kind == ECareerMarkKind::Gate ? 1 : 0;
	++NextMark;
	bWinding = false;
	WoundDeg = 0.0f;
	if (IsFinished())
	{
		FinishSeconds = Seconds;
	}
}

float FCareerCourseRun::GetCourseSeconds() const
{
	if (NextMark == 0)
	{
		return 0.0f;
	}
	return (IsFinished() ? FinishSeconds : LatestSeconds) - FirstMarkSeconds;
}

float FCareerCourseRun::GetFerrySeconds() const
{
	return Course.HasFerry() ? CareerCourse::RouteLengthM(Course.FerryRoute) / Course.FerrySpeedMS : 0.0f;
}

float FCareerCourseRun::GetFerryDistanceM(float Seconds) const
{
	return Course.HasFerry() ? FMath::Max(Seconds - StartSeconds, 0.0f) * Course.FerrySpeedMS : 0.0f;
}
