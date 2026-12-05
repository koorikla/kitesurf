#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "KiteLinesComponent.generated.h"

/** The four flying lines, in the order the kite gives their ends. */
enum class EKiteLine : uint8
{
	SteerLeft,	// bar's left end to the left wingtip (back line)
	SteerRight,	// bar's right end to the right wingtip
	PowerLeft,	// chicken loop, bar centre or leash to the bridle's left pigtail (front line)
	PowerRight,
	Count
};

/** What the kite tells the lines each frame. The lines read nothing else: no physics is done here. */
struct FKiteLinesInput
{
	static constexpr int32 NumLines = static_cast<int32>(EKiteLine::Count);

	/** Where each line leaves the bar, the chicken loop or the leash (world, cm). */
	FVector Start[NumLines] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector };
	/** Where each line meets the kite (world, cm). */
	FVector End[NumLines] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector };
	/** The rig's line length (cm): fixed. A line never gets longer or shorter than the rig makes it. */
	float LineLengthCm = 2400.0f;
	/**
	 * Each line's own rest length (cm), from its start to the kite: what the rig cut it to. A line is never
	 * drawn longer, and shows no more slack than this less the chord between its ends. 0 is a line whose
	 * length is not known: it is as long as its chord plus the rig's slack.
	 */
	float RestLengthCm[NumLines] = { 0.0f, 0.0f, 0.0f, 0.0f };
	/** How far the kite is from the rider (cm), measured as the kite's own tether measures it. Less than LineLengthCm is slack. */
	float KiteDistanceCm = 2400.0f;
	/** Total line tension (N). */
	float TensionN = 0.0f;
	/** The air past the middle of the lines (cm/s): the wind less the lines' own motion. It blows a loose line downwind. */
	FVector AirVelocity = FVector::ZeroVector;
};

/** The shape of one line: a parabola on the straight chord between its ends. Pure functions, so tests can check them. */
namespace KiteLineShape
{
	/** Sag (cm) at the middle of a line of ChordCm under TensionN carrying LoadNPerM across it: load * L^2 / (8 * tension). */
	KITESURF_API float TensionSagCm(float ChordCm, float TensionN, float LoadNPerM);

	/** Length (cm) of a parabola with SagCm at its middle on a chord of ChordCm. */
	KITESURF_API float ArcLengthCm(float ChordCm, float SagCm);

	/** Sag (cm) at the middle of a line that is SlackCm longer than the ChordCm between its ends: the parabola whose length is ChordCm + SlackCm. */
	KITESURF_API float SlackSagCm(float ChordCm, float SlackCm);

	/** The point at T (0 at Start, 1 at End) of a line bowed by Sag (cm, the offset of its middle from the chord). */
	KITESURF_API FVector Point(const FVector& Start, const FVector& End, const FVector& Sag, float T);

	/**
	 * A critically damped spring from Value towards Target over DeltaSeconds, in closed form: the same
	 * result however the time is cut into frames while the target stands still, no overshoot from rest,
	 * and stable for any step, so a frame hitch only lands nearer the target.
	 */
	KITESURF_API void SpringTo(FVector& Value, FVector& Velocity, const FVector& Target, float AngularFrequency, float DeltaSeconds);
}

/**
 * Draws the kite's four flying lines as hair-thin tubes in one mesh section with one material.
 *
 * The lines are not simulated, and they do not stretch: each has a rest length (FKiteLinesInput::RestLengthCm)
 * and is never drawn longer, whatever its sag, the water or its spring would make of it. The rig gives the line length, and the only
 * slack there is, is that length less the kite's distance from the rider. With none, a line is the
 * straight chord between its ends, bowed a few centimetres by load * L^2 / (8 * tension) as the tension
 * falls. With slack, the same length of line hangs between the ends as a parabola exactly that much
 * longer than the chord, down and blown downwind. The sag follows its target through a critically
 * damped spring solved in closed form, so the shape is the same at any frame rate and cannot wiggle,
 * overshoot or blow up in a hitch. A sagging line lies on the water instead of passing through it.
 *
 * UKiteComponent creates this, gives it the ends in UpdateVisuals (SetInput), and it rebuilds the mesh in
 * its own tick, after the pawn has placed the kite and the bar for the frame.
 */
UCLASS(ClassGroup = (KiteSurf), meta = (BlueprintSpawnableComponent))
class KITESURF_API UKiteLinesComponent : public UProceduralMeshComponent
{
	GENERATED_BODY()

public:
	UKiteLinesComponent(const FObjectInitializer& ObjectInitializer);

	static constexpr int32 NumLines = FKiteLinesInput::NumLines;
	/** Straight pieces per line. */
	static constexpr int32 NumSegments = 16;
	/** Sides of each line's tube. */
	static constexpr int32 NumSides = 3;
	/** Triangles in all four lines. */
	static constexpr int32 NumTriangles = NumLines * NumSegments * NumSides * 2;
	/**
	 * A line's own radius (cm): a 1.2 mm line. From where the camera sits that is a small fraction of a pixel, so
	 * M_KiteLines (its Radius parameter) draws it MinPixels wide and as faint as the share of that width the line
	 * really covers: opacity = clamp(OpacityGain * true width in pixels / MinPixels, OpacityFloor, OpacityMax).
	 */
	static constexpr float LineRadiusCm = 0.06f;
	/** The steering lines are red (left) and blue (right) for this far up from the bar (cm), then fade to the line colour over ColourFadeCm. */
	static constexpr float ColouredLengthCm = 150.0f;
	static constexpr float ColourFadeCm = 150.0f;

	/** Each line's share of the kite's total tension: the front lines carry most of it. */
	static float GetTensionShare(EKiteLine Line);
	/** The colour of a line at DistanceCm from its start (linear): a soft grey, with the steering lines' muted coloured ends. */
	static FLinearColor GetLineColour(EKiteLine Line, float DistanceCm);

	/** The ends and the kite's state for this frame. The first call places the lines without a transition. */
	void SetInput(const FKiteLinesInput& InInput);
	const FKiteLinesInput& GetInput() const { return Input; }

	/** Moves the sag towards its target over DeltaSeconds and rebuilds the mesh; the tick calls this. */
	void Advance(float DeltaSeconds);

	/** The line's points as drawn, from its start to the kite (world, cm): NumSegments + 1 of them. */
	void GetLinePoints(EKiteLine Line, TArray<FVector>& OutPoints) const;
	/** Where the line starts and ends as drawn (world, cm). */
	FVector GetLineStart(EKiteLine Line) const;
	FVector GetLineEnd(EKiteLine Line) const;
	/** The offset of the line's middle from the straight chord (cm), across the line. */
	FVector GetLineSag(EKiteLine Line) const;
	/** The furthest any drawn point of the line is from the straight chord (cm). */
	float GetMaxDeviationCm(EKiteLine Line) const;
	/** The slack the rig has now (cm): its line length less the kite's distance, past SlackDeadbandCm. 0 with the kite at full length. */
	float GetSlackCm() const;
	/** The line's length now (cm): the chord between its ends plus the slack it shows. */
	float GetLineLengthCm(EKiteLine Line) const;
	/** The line's rest length (cm): what the rig cut it to (the rig's line length where the kite gave none). It is never drawn longer. */
	float GetRestLengthCm(EKiteLine Line) const;
	/** The slack this line shows now (cm): the rig's, and no more than its rest length leaves over its chord. */
	float GetLineSlackCm(EKiteLine Line) const;
	/** The length of the line as drawn (cm): along its points. */
	float GetDrawnLengthCm(EKiteLine Line) const;

	/** The kite counts its lines as at full length within this (cm, TautSlackCm in KiteComponent.cpp), and so do the lines. */
	static constexpr float SlackDeadbandCm = 5.0f;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Weight of a line (N per metre). Heavier than real Dyneema, so a lightly loaded line shows a curve. */
	UPROPERTY(EditAnywhere, Category = "Kite Lines", meta = (ClampMin = "0"))
	float LineWeightNPerM = 0.03f;

	/** Air drag on a line (N per metre, per (m/s)^2 of air across it): about half the air density times a 2 mm line's width, a little under so a riding load reads as straight. */
	UPROPERTY(EditAnywhere, Category = "Kite Lines", meta = (ClampMin = "0"))
	float LineDragNPerMPerMS2 = 0.0008f;

	/** The most a line at full length sags, as a fraction of its length, however little tension it has. */
	UPROPERTY(EditAnywhere, Category = "Kite Lines", meta = (ClampMin = "0", ClampMax = "0.2"))
	float MaxTautSagFraction = 0.01f;

	/** The most a slack line sags, as a fraction of the distance between its ends: a kite nearer than about half its lines' length shows no more. */
	UPROPERTY(EditAnywhere, Category = "Kite Lines", meta = (ClampMin = "0", ClampMax = "1"))
	float MaxSlackSagFraction = 0.75f;

	/** How fast a line falls into its sag (rad/s, critically damped): about 4.7 / rate seconds to settle. */
	UPROPERTY(EditAnywhere, Category = "Kite Lines", meta = (ClampMin = "0.1"))
	float SagRate = 6.0f;

	/** How fast a line pulls straight when the load comes back (rad/s). */
	UPROPERTY(EditAnywhere, Category = "Kite Lines", meta = (ClampMin = "0.1"))
	float TightenRate = 22.0f;

	/** A sagging line stays this far above the water (cm). */
	UPROPERTY(EditAnywhere, Category = "Kite Lines")
	float WaterClearanceCm = 2.0f;

private:
	struct FLineState
	{
		FVector Sag = FVector::ZeroVector;
		FVector SagVelocity = FVector::ZeroVector;
		/** The sag the line was heading for at the end of the last frame. */
		FVector LastTarget = FVector::ZeroVector;
		FVector LastStart = FVector::ZeroVector;
		bool bLastSlack = false;
	};

	FVector GetSagTarget(int32 Index, const FVector& PreviousSag) const;
	void ComputePoints(int32 Index, FVector* OutPoints) const;
	void ComputeShape(int32 Index, FVector* OutPoints) const;
	void LimitToRestLength(int32 Index, FVector* Points) const;
	void RebuildMesh();

	FKiteLinesInput Input;
	FLineState Lines[NumLines];
	bool bHasInput = false;
	bool bSectionCreated = false;

	/** Scratch buffers kept between frames. */
	TArray<FVector> MeshVertices;
	TArray<FVector> MeshNormals;
};
