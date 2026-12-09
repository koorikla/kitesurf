#pragma once

#include "CoreMinimal.h"
#include "Tricks/JumpRecord.h"
#include "Tricks/TrickScoring.h"
#include "Tricks/TrickSignature.h"
#include "TrickRecognition.generated.h"

/** Thresholds that tell the kite loops apart (docs/tricks.md 6.6, docs/tricks/T2.md T2.4). All estimates, to be tuned once the loops fly true. */
USTRUCT(BlueprintType)
struct FLoopClassifySettings
{
	GENERATED_BODY()

	/** A megaloop starts with the rider at least this high above the take-off (cm)... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning|Tricks")
	float MegaloopMinRiderHeightCm = 800.0f;

	/** ...takes the kite down to this elevation or lower (deg)... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning|Tricks")
	float MegaloopMaxElevationDeg = 20.0f;

	/** ...and pulls at least this many body weights. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning|Tricks")
	float MegaloopMinTensionBodyWeights = 3.0f;

	/** Rider and board mass for the body weight (kg); the board's default MassKg. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning|Tricks")
	float RiderMassKg = 85.0f;

	/**
	 * A loop started after the apex that keeps the kite at or above this elevation (deg)...
	 * Relative, not tricks.md's "55 deg or more", which today's kite cannot fly: a loop starts
	 * about 55 deg up at the window edge and drops some 20 deg (docs/tricks/T2.md section 0 item 1).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning|Tricks")
	float HeliLoopMinElevationDeg = 40.0f;

	/** ...and drops no more than this below where it started (deg) is a heli loop. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning|Tricks")
	float HeliLoopMaxDropDeg = 25.0f;

	/**
	 * A completed loop chained straight after a heli (same way, within ChainMaxGapSeconds, the bar kept
	 * full) is a heli too while the kite stays at or above this (deg): each turn of a held heli starts
	 * where the last one ended and dips a little lower, and it is still the rotor over the rider, not
	 * a power-zone loop. Estimate (KiteSurf.Feel.HeliLoopsDiminish).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning|Tricks")
	float HeliChainMinElevationDeg = 25.0f;

	/** Completed kite or megaloops one way, each starting within this long of the last one ending (s), are one double or triple: they all take the chain's strongest kind. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning|Tricks")
	float ChainMaxGapSeconds = 1.0f;

	/** An S-loop half is an unfinished, uncrashed loop record of at least this turn (deg)... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning|Tricks")
	float SLoopHalfMinDeg = 180.0f;

	/** ...starting within this long of the half before it ending (s), the other way. Two halves are an S-loop, three or more a snake loop. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning|Tricks")
	float SLoopMaxGapSeconds = 0.6f;

	/** A roll starting more than this before the loop's yank is early, more than this after it late (s); in between it is neither. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning|Tricks")
	float RollTimingMarginSeconds = 0.1f;
};

/**
 * Builds a trick signature from what a jump record knows: the kite loops, the rider's rotation
 * (inversions, spin and landing stance, which the recorder's FRotationRecognizer put in the record,
 * T1.6) and the landing. The rider is taken as hooked in, taking off heelside.
 */
namespace TrickRecognition
{
	/**
	 * The kind of one completed loop: heli loop (started after the apex, kite kept at or above
	 * HeliLoopMinElevationDeg and dropped no more than HeliLoopMaxDropDeg from its start), else
	 * megaloop (rider height, kite elevation and pull thresholds), otherwise kiteloop.
	 */
	KITESURF_API ETrickLoopKind ClassifyLoop(const FJumpLoop& Loop, const FLoopClassifySettings& Settings = FLoopClassifySettings());

	/**
	 * The loop turned against the rider's travel: Direction x RiderTravelSide < 0.
	 *
	 * Sign convention: Direction +1 is the kite turning to the rider's right (clockwise seen from
	 * the rider, KiteComponent's Right = Nose x Dir); RiderTravelSide +1 is riding along Up x
	 * Downwind, to the right looking downwind. Riding right, the right hand is the front hand, and
	 * pulling it turns the kite right, towards the travel: the natural loop. Not yet confirmed
	 * against footage (docs/tricks.md section 9). A rider with no travel side (0) is never contra.
	 */
	KITESURF_API bool IsContraLoop(const FKiteLoopRecord& Loop);

	/**
	 * The loops of one jump, in the order they started (docs/tricks/T2.md T2.4):
	 * - each completed loop gives one entry of its ClassifyLoop kind, contra from IsContraLoop;
	 * - completed kite and megaloops chained one way (ChainMaxGapSeconds) all take the chain's
	 *   strongest kind, so two give a double and three a triple when named; a heli loop never
	 *   chains into them, but helis chained one way give a double or triple heli loop (each
	 *   entry with the first heli's contra);
	 * - unfinished halves in alternating directions (SLoopHalfMinDeg, SLoopMaxGapSeconds) give one
	 *   S-loop entry for two halves and one snake loop entry for three or more;
	 * - other unfinished or crashed records give nothing.
	 * Roll timing is left at None here; SignatureFromJump sets it from the record's roll start.
	 */
	KITESURF_API TArray<FTrickLoop> ClassifyLoops(const TArray<FJumpLoop>& Loops, const FLoopClassifySettings& Settings = FLoopClassifySettings());

	/**
	 * Early or late roll: when the roll started against the loop's tension peak, the yank
	 * (docs/tricks.md 6.6). Both times on one clock (s). Early when the roll starts at least
	 * RollTimingMarginSeconds before the yank, late when at least that long after, otherwise None.
	 */
	KITESURF_API ELoopRollTiming LoopRollTiming(float RollStartSeconds, float PeakTensionTimeSeconds,
		const FLoopClassifySettings& Settings = FLoopClassifySettings());

	/** The loop's yank on the jump's clock: time from take-off to the loop's peak tension (s). */
	KITESURF_API float PeakTensionSinceTakeoffSeconds(const FJumpLoop& Loop);

	/**
	 * Hooked, taking off heelside; the loops from ClassifyLoops; the inversions, spin half turns and
	 * sense and the landing stance from the record's rotation fields; the grade from
	 * TrickScoring::GradeLanding on the record's landing facts.
	 *
	 * With an inversion and a roll start (RollStartSinceTakeoffSeconds >= 0), every kite and
	 * megaloop entry gets LoopRollTiming of that start against the yank of the record's first
	 * completed loop that is not a heli loop (PeakTensionSinceTakeoffSeconds).
	 *
	 * Grabs (T2.1): the record's grabs held at least MinGrabHoldSeconds, in order, so a grab let go
	 * too soon is neither named nor scored. The one-footer (T2.2): the record's bOneFooter. The
	 * board-off (T2.3): the record's BoardOff and BoardOffSeconds.
	 */
	KITESURF_API FTrickSignature SignatureFromJump(const FJumpRecord& Record,
		const FLoopClassifySettings& Settings = FLoopClassifySettings(),
		const FLandingGradeSettings& GradeSettings = FLandingGradeSettings(),
		float MinGrabHoldSeconds = 0.3f);
}
