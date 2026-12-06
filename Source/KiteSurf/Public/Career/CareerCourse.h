#pragma once

#include "CoreMinimal.h"
#include "CareerCourse.generated.h"

/**
 * Courses and the shore (docs/story.md section 3, "Buoys and gates", "Drift line", "Jump over
 * something"; workstream CR7). A course is data: gates, buoys to round, a drift line, the shore rule,
 * obstacles to jump over and a ferry's route, all laid out in the course frame.
 *
 * The course frame is metres from where the run starts: X downwind (along the wind), Y across it,
 * positive to the right looking downwind (Unreal's Y is right of X seen from above). The session
 * director lays it on the water from the rider's start position and the wind's direction, as the spot
 * lays out its islands, so one course fits any map. Pure: no UObject, no world (the actors that draw
 * it are ACareerCourseActor's).
 */

/** What a course mark asks of the track. */
UENUM(BlueprintType)
enum class ECareerMarkKind : uint8
{
	/** A segment between two buoys (A and B), passed by crossing it from its left to its right, as seen standing at A looking at B. */
	Gate,
	/** One buoy (A) rounded on the stated side: the track winds round it by RoundDegrees. */
	Rounding
};

/** Which side of the rider a rounded buoy stays on. */
UENUM(BlueprintType)
enum class ECareerRoundingSide : uint8
{
	/** The buoy stays on the rider's left: round it anticlockwise seen from above. */
	Left,
	/** The buoy stays on the rider's right: round it clockwise seen from above. */
	Right
};

/** One mark of a course, passed in order. */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerCourseMark
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	ECareerMarkKind Kind = ECareerMarkKind::Gate;

	/** A gate's first buoy, or the buoy to round (course frame, m). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	FVector2D A = FVector2D::ZeroVector;

	/** A gate's second buoy (course frame, m); unused by a rounding. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	FVector2D B = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	ECareerRoundingSide Side = ECareerRoundingSide::Left;

	/** A rounding counts the track's turn round the buoy only inside this distance (m). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	float RoundRadiusM = 60.0f;

	/**
	 * How far round the buoy the track has to wind (deg). More than 180: a straight line past a buoy
	 * turns at most 180 deg round it, so only a real turn round it counts. An estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	float RoundDegrees = 270.0f;

	/** The one distinct buoy (Shack Bay's Bob): drawn bigger and yellow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	bool bNamedBuoy = false;
};

/** Something to jump over: take off on one side of the segment, land on the other (docs/story.md, "Jump over something"). */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerCourseObstacle
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	FName Id;

	/** Its two ends (course frame, m). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	FVector2D A = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	FVector2D B = FVector2D::ZeroVector;
};

/** A course: the marks in order, the shore rules, the obstacles and the ferry. */
USTRUCT(BlueprintType)
struct KITESURF_API FCareerCourseDef
{
	GENERATED_BODY()

	/** Unique over the career ("ShackBay.RoundBob"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	FText Title;

	/** Passed in this order; the course time runs from the first to the last. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	TArray<FCareerCourseMark> Marks;

	/** A drift line (the beach flags): the line X = DriftLineDownwindM across the wind. Crossing it ends the run. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	bool bDriftLine = false;

	/** How far downwind of the start the drift line is (m). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	float DriftLineDownwindM = 80.0f;

	/** How far either side of the start the flags are drawn (m); the line itself has no end. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	float DriftLineHalfWidthM = 120.0f;

	/** Running aground (the spot's sand, AKiteSurfSpot) ends the run. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	bool bAgroundEndsRun = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	TArray<FCareerCourseObstacle> Obstacles;

	/** The ferry's route (course frame, m), from the start; empty for no ferry. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	TArray<FVector2D> FerryRoute;

	/** The ferry's speed along its route (m/s). An estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Career|Course")
	float FerrySpeedMS = 6.0f;

	bool HasFerry() const { return FerryRoute.Num() >= 2 && FerrySpeedMS > 0.0f; }
	int32 NumGates() const { return Marks.FilterByPredicate([](const FCareerCourseMark& M) { return M.Kind == ECareerMarkKind::Gate; }).Num(); }
};

/** How a run on a course ended early. */
enum class ECareerCourseFault : uint8
{
	None,
	/** Dragged downwind over the drift line. */
	DriftLine,
	/** Ran aground on the sand. */
	Aground
};

namespace CareerCourse
{
	/** Where a course-frame point (m) is in the world (cm), for a course laid at Origin with the wind blowing along Downwind. */
	KITESURF_API FVector ToWorld(const FVector2D& CourseM, const FVector& Origin, const FVector& Downwind);
	/** The course-frame point (m) of a world location (cm). */
	KITESURF_API FVector2D ToCourse(const FVector& World, const FVector& Origin, const FVector& Downwind);

	/** A gate mark between the buoys A and B (course frame, m), passed from the left of A-to-B to its right. */
	KITESURF_API FCareerCourseMark MakeGate(const FVector2D& A, const FVector2D& B);

	/** Which side of the line A to B a point is: positive on the right (looking from A to B), negative on the left, 0 on it. */
	KITESURF_API float SideOf(const FVector2D& A, const FVector2D& B, const FVector2D& P);

	/** The segments P0-P1 and A-B cross, ends excluded on P0-P1's start (a track sitting on the line has not crossed it yet). */
	KITESURF_API bool SegmentsCross(const FVector2D& P0, const FVector2D& P1, const FVector2D& A, const FVector2D& B);

	/** A track step from P0 to P1 passes the gate A-B in its direction: it crosses the segment from its left to its right. */
	KITESURF_API bool PassesGate(const FVector2D& P0, const FVector2D& P1, const FVector2D& A, const FVector2D& B);

	/** The jump-over predicate: take-off and landing are on opposite sides of the segment A-B, and the jump's line crosses it between its ends. */
	KITESURF_API bool JumpsOver(const FVector2D& TakeOff, const FVector2D& Landing, const FVector2D& A, const FVector2D& B);

	/** Where along a route a boat is after DistanceM (m); the route's end once past it. */
	KITESURF_API FVector2D PointAlongRoute(const TArray<FVector2D>& Route, float DistanceM, FVector2D* OutDirection = nullptr);
	KITESURF_API float RouteLengthM(const TArray<FVector2D>& Route);

	/** The line a fault ends the run with ("Dragged over the flags. Run over."). */
	KITESURF_API FString FaultLine(ECareerCourseFault Fault);
}

/**
 * One run over a course: fed the board's position each update, it passes the marks in order, times
 * the course from the first mark, and calls the drift line and running aground. Pure, so the gate and
 * rounding rules are tested on synthetic tracks; ACareerSessionDirector owns one per run.
 */
class KITESURF_API FCareerCourseRun
{
public:
	/** Starts a run of Course at board time StartSeconds; the rider is at StartM (course frame, m). */
	void Begin(const FCareerCourseDef& InCourse, const FVector2D& StartM, float StartSeconds);

	/** The rider is at PositionM (course frame, m) at board time Seconds. Ignored before Begin and after the run ends. */
	void AddPosition(const FVector2D& PositionM, float Seconds);

	/** The rider ran aground (the spot's sand). Ends the run when the course says so. */
	void NotifyAground();

	/** A landed jump from TakeOffM to LandingM (course frame, m): counts when it clears one of the obstacles. */
	void AddLandedJump(const FVector2D& TakeOffM, const FVector2D& LandingM);

	bool IsActive() const { return bActive; }
	const FCareerCourseDef& GetCourse() const { return Course; }

	/** Marks passed, in order. */
	int32 GetMarksPassed() const { return NextMark; }
	int32 GetNumMarks() const { return Course.Marks.Num(); }
	/** Gates passed, in order (the roundings between them not counted). */
	int32 GetGatesPassed() const { return GatesPassed; }
	bool IsFinished() const { return NextMark > 0 && NextMark >= Course.Marks.Num(); }

	/** Course time: from the first mark passed to the last (s); 0 before the first mark, running until the finish. */
	float GetCourseSeconds() const;
	/** The ferry's time over its route from the start (s); 0 without a ferry. */
	float GetFerrySeconds() const;
	/** How far the ferry has gone (m) at board time Seconds. */
	float GetFerryDistanceM(float Seconds) const;

	/** The rounding in progress: how far round the next buoy the track has wound, signed (+ clockwise, deg). */
	float GetRoundingDegrees() const { return WoundDeg; }

	ECareerCourseFault GetFault() const { return Fault; }
	int32 GetJumpsOver() const { return JumpsOver; }
	const FVector2D& GetLastPosition() const { return LastPosition; }

private:
	void TryPassNext(const FVector2D& From, const FVector2D& To, float Seconds);

	FCareerCourseDef Course;
	bool bActive = false;
	bool bHasPosition = false;
	FVector2D LastPosition = FVector2D::ZeroVector;
	float StartSeconds = 0.0f;
	float LatestSeconds = 0.0f;
	int32 NextMark = 0;
	int32 GatesPassed = 0;
	float FirstMarkSeconds = 0.0f;
	float FinishSeconds = 0.0f;
	/** Winding round the next rounding buoy (deg, + clockwise seen from above, Unreal's frame) and the bearing it was last measured at. */
	float WoundDeg = 0.0f;
	float LastBearingDeg = 0.0f;
	bool bWinding = false;
	ECareerCourseFault Fault = ECareerCourseFault::None;
	int32 JumpsOver = 0;
};
