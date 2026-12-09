#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "KiteGear.h"
#include "Tricks/KiteLoopTracker.h"
#include "KiteComponent.generated.h"

class UWindComponent;
class UStaticMeshComponent;
class UKiteLinesComponent;

/** What the air did to the kite in its last fixed step, for debug drawing and telemetry. Winds in cm/s, forces in N, world frame. */
struct FKiteStepDebug
{
	/** True wind at the kite. */
	FVector TrueWindCmS = FVector::ZeroVector;
	/** Air flowing past the kite: the true wind minus the kite's own velocity. */
	FVector ApparentWindCmS = FVector::ZeroVector;
	FVector LiftN = FVector::ZeroVector;
	FVector DragN = FVector::ZeroVector;
	/** The side force that resists the kite sliding sideways through the air. */
	FVector SideN = FVector::ZeroVector;
	/** Line tension the step needed, before MaxLineTensionN caps what the rider feels. */
	float TensionN = 0.0f;
	float AlphaDeg = 0.0f;
	float LiftCoefficient = 0.0f;
	float DragCoefficient = 0.0f;
	bool bTaut = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnKiteCrashed, FVector, WaterLocation);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnKiteRelaunched);

/**
 * The kite: a point mass on the end of its lines.
 *
 * It has a position, a velocity and a heading (where its nose points). Each step it feels
 * - lift and drag from the air flowing over it (the true wind minus its own velocity), set by
 *   its angle of attack: the angle the flow makes with the canopy, plus the trim from the bar;
 * - a side force that resists sliding sideways, which is what makes it fly where it points;
 * - gravity; and
 * - the pull of the lines, which only ever pull: they hold the kite at line length while the
 *   forces on it point away from the rider, and go slack when they do not.
 *
 * Line tension is whatever the lines need to hold the kite on its arc, so it rises with the
 * square of the kite's airspeed and falls to nothing in a lull. With slack lines nothing holds
 * the canopy to the wind: the kite stops flying, drifts and falls like a sheet until the lines
 * come tight again or it reaches the water. Too much angle of attack stalls it; air on the wrong
 * side of the canopy (overflying the window, or outrunning the wind) luffs it.
 *
 * Steering turns the nose at a rate proportional to airspeed (turning it down, never less than at
 * MinSteeringFlowMS), so the tightest turn has the same radius at any speed above that. A kite depowered past the bar's
 * middle (FullSteeringSheet) turns more slowly, and the bar reaches the canopy only after a short
 * dead time that grows as the bar goes out past the middle. A slow kite flying across the window
 * drops its nose. Normally an assist flies it: bar over means travel round the window that way; bar
 * centred flies the kite back to the zenith the short way and parks it there, as a real kite does with
 * the bar neutral (ZenithDriftGain; with bParkHoldAssist, the kite school's auto-park, it holds the
 * kite where the bar was centred instead).
 * With the rider in the
 * air (SetRiderAirborne) bar centred flies the kite to the zenith over them and holds it there. The
 * assist judges where the window is from the wind the rider feels across the water: the true wind
 * less their horizontal velocity. With the loop input held the bar turns the kite directly, so
 * holding it flies a loop. In the air a full bar does the same from anywhere in the window, and
 * reversed mid-loop starts a loop the other way (AirLoopFullBarThreshold). For an unhooked rider the
 * low park (SetLowParkAssist) holds the kite at about 45 deg instead, on the water and in the air;
 * RequestFlick dips it briefly for slack, and SetLeashed lets it flag on the leash.
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class KITESURF_API UKiteComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UKiteComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Advances the kite by DeltaTime in sub-steps no longer than MaxStepSeconds. For tests and for a kite nobody else steps. */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	void UpdateKite(float DeltaTime);

	/** One fixed step of the kite, with the rider where they are now. The pawn calls this inside its own step loop. */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	void StepKite(float StepSeconds);

	/** Time the kite's simulation has advanced (s); the wind is sampled at this time. */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	float GetSimTimeSeconds() const { return SimTimeSeconds; }

	/** Places the mesh and lines. Alpha blends from the previous step's position to the current one, for rendering between steps. */
	void UpdateVisuals(float Alpha = 1.0f);

	// Inputs
	UFUNCTION(BlueprintCallable, Category = "Kite")
	void SteerKite(float Axis /* -1..1 */);

	UFUNCTION(BlueprintCallable, Category = "Kite")
	void SheetKite(float Amount /* 0..1 */);

	/**
	 * Forces the bar straight through to the kite wherever it is in the window. Not bound to a
	 * key: the rider loops the kite by holding the bar towards the kite's own side. This is for
	 * scripted input and tests that need raw steering from any position.
	 */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	void SetLoopHeld(bool bHeld);

	UFUNCTION(BlueprintCallable, Category = "Kite")
	bool IsLoopHeld() const { return bLoopHeld; }

	/** True while the rider's bar is going straight to the kite and turning it round: a loop in progress. */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	bool IsLooping() const { return bLooping; }

	/** How far round the window on its own side (deg of clock) the kite must be for the bar held that way to loop it rather than fly it there. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Steering", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float LoopClockDeg;

	/**
	 * On the water the LoopClockDeg rule loops the kite only for a bar at least this far over (of 1,
	 * as it reaches the kite). A smaller bar towards the kite's own side flies it down its side of
	 * the window, where the floor rule (MinElevationDeg) holds it off the water: that is how a tilt
	 * or stick player lowers the kite for power without a half-held bar diving it into the water in
	 * a wide loop. 0 loops for any bar, as before the feel epic. In the air the rule takes any bar.
	 * Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Steering", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WaterLoopFullBarThreshold;

	/**
	 * With the rider in the air (SetRiderAirborne), a bar at least this far over (of 1, the bar as it
	 * reaches the kite after the dead time) loops the kite its way from anywhere in the window, not
	 * only from LoopClockDeg round on its own side; reversed to it mid-loop it ends that loop and
	 * starts one the other way. That is what flies S-loops and contra loops (docs/tricks/T2.md T2.4).
	 * A smaller bar still flies the kite across, and a full bar already held when the rider leaves
	 * the water (the send) does not count until it has been eased under this or pulled the other
	 * way, so a send held through the take-off flies as before. The full bar has to be held for
	 * AirLoopHoldSeconds first. On the water the LoopClockDeg rule alone applies. Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Steering", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float AirLoopFullBarThreshold;

	/**
	 * How long a full bar (AirLoopFullBarThreshold, the bar as it reaches the kite) must be held in
	 * the air before it starts or reverses a loop (s). A shorter tap flies the kite across as any
	 * other bar does, so arrow-key steering (always a full bar) can still fly the kite in the air.
	 * Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Steering", meta = (ClampMin = "0.0", Units = "s"))
	float AirLoopHoldSeconds;

	/** The kite sizes on offer (m^2), smallest first. */
	static TConstArrayView<float> GetKiteSizesM2();

	/** The size from GetKiteSizesM2 a rider of this weight would rig for this wind: about 2.2 x kg / knots. */
	UFUNCTION(BlueprintPure, Category = "Kite")
	static float RecommendKiteSizeM2(float WindKnots, float RiderMassKg = 85.0f);

	/**
	 * Rigs a kite of this area. Its mass, the air it has to push and its turning circle follow the
	 * size: a small kite is light and turns tightly, a big one is slow and powerful.
	 */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	void SetKiteSize(float InAreaM2);

	/** Rigs this kind of kite at the current size: its lift, glide, weight and turning follow the model. */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	void SetKiteModel(EKiteModel InModel);

	UFUNCTION(BlueprintPure, Category = "Kite")
	EKiteModel GetKiteModel() const { return KiteModel; }

	/** Linear size of this kite against the 12 m^2 the mesh and the tuning are built for. */
	UFUNCTION(BlueprintPure, Category = "Kite")
	float GetSizeScale() const { return FMath::Sqrt(FMath::Max(AreaM2, 1.0f) / ReferenceAreaM2); }

	static constexpr float ReferenceAreaM2 = 12.0f;

	/**
	 * The steering actually reaching the kite, -1..1: the rider's bar while looping, otherwise what
	 * the assist asks for to carry out the bar's intent. 0 while the kite is in the water. The
	 * rider's bar reaches the kite GetSteeringDeadTimeSeconds() after it moves.
	 */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	float GetAppliedSteer() const { return AppliedSteer; }

	/** How long the bar takes to reach the canopy at the current sheet (s): SteeringDeadTimeSeconds, plus DepoweredDeadTimeExtraSeconds times GetSteeringDepower()^DepoweredDeadTimeExponent. No more than SteeringDeadTimeSeconds from the bar's middle in. */
	UFUNCTION(BlueprintPure, Category = "Kite")
	float GetSteeringDeadTimeSeconds() const;

	/**
	 * How far the bar is out past FullSteeringSheet, 0..1: 0 from there in (the kite steers at its
	 * best), 1 with the bar right out (it steers at its softest).
	 */
	UFUNCTION(BlueprintPure, Category = "Kite")
	float GetSteeringDepower() const;

	/** The bar's turn rate at the current sheet as a fraction of the turn rate with the bar right in: 1 from FullSteeringSheet in, DepoweredTurnRateFactor with the bar right out. */
	UFUNCTION(BlueprintPure, Category = "Kite")
	float GetSteeringTurnRateScale() const;

	/** True while the kite is lying on the water. */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	bool IsCrashed() const { return bCrashed; }

	/** Seconds until a crashed kite relaunches by itself; 0 when flying. */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	float GetRelaunchSecondsRemaining() const { return bCrashed ? FMath::Max(RelaunchDelaySeconds - CrashedSeconds, 0.0f) : 0.0f; }

	UPROPERTY(BlueprintAssignable, Category = "Kite|Events")
	FOnKiteCrashed OnKiteCrashed;

	UPROPERTY(BlueprintAssignable, Category = "Kite|Events")
	FOnKiteRelaunched OnKiteRelaunched;

	// Outputs
	UFUNCTION(BlueprintCallable, Category = "Kite")
	FVector GetLineForce() const; // Force on rider in kg*cm/s^2 (1 N = 100 kg*cm/s^2)

	UFUNCTION(BlueprintCallable, Category = "Kite")
	float GetLineTensionN() const; // Line tension in Newtons

	UFUNCTION(BlueprintCallable, Category = "Kite")
	FVector GetKiteWorldPosition() const;

	/** Angle of the kite to the right of straight downwind (true wind), -180..180. A fast rider's kite can sit past 90. */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	float GetAzimuthDeg() const;

	/** Angle of the kite above the horizon, 0..90. */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	float GetElevationDeg() const;

	UFUNCTION(BlueprintCallable, Category = "Kite")
	FVector GetKiteVelocity() const;

	UFUNCTION(BlueprintCallable, Category = "Kite")
	FRotator GetKiteRotation() const;

	/** Unit vector along the sphere in the direction the kite's nose points. */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	FVector GetKiteHeading() const { return KiteHeading; }

	/** Speed of the air over the kite (cm/s). */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	float GetAirspeedCmS() const { return AirspeedCmS; }

	/** Angle of the airflow to the canopy, including bar trim (deg). Above StallAngleDeg the kite is stalled; below zero it is luffing. */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	float GetAngleOfAttackDeg() const { return AngleOfAttackDeg; }

	/** The air's forces on the kite in the last fixed step: winds, lift, drag, side force, tension, angle of attack and coefficients. */
	const FKiteStepDebug& GetLastStepDebug() const { return LastStepDebug; }

	/** True while the lines are tight. With slack lines the kite is not flying and the rider feels nothing. */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	bool AreLinesTaut() const { return bLinesTaut; }

	/** Degrees the kite has turned under the current steering input; 360 is one loop. Positive to the right. */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	float GetTurnDeg() const { return TurnDeg; }

	/**
	 * The kite's own heading turn in its last fixed step (deg, + to the right, the sign of GetTurnDeg),
	 * looping or not: the steering, weathercock and gravity turn of the nose, not a difference of
	 * headings. 0 with slack lines and on the water. This is what the loop records are built from.
	 */
	UFUNCTION(BlueprintPure, Category = "Kite|Loops")
	float GetLastStepTurnDeg() const { return LastStepTurnDeg; }

	/** The side the loop in progress is flown to: +1 right, -1 left (the sign of GetTurnDeg); 0 when not looping. */
	UFUNCTION(BlueprintPure, Category = "Kite|Loops")
	float GetLoopSide() const { return bLooping ? LoopSide : 0.0f; }

	/**
	 * The kite's loop records, oldest first (docs/tricks/T0.md section 3): every whole loop and every
	 * unfinished one of at least half a turn, built from GetLastStepTurnDeg each fixed step by an
	 * FKiteLoopTracker, so they do not depend on IsLooping. Times are on the kite's clock
	 * (GetSimTimeSeconds). Placing the kite (a reset, a relaunch) drops the open run, not the records.
	 */
	const TArray<FKiteLoopRecord>& GetLoopRecords() const { return LoopTracker.GetRecords(); }

	/** Loop records made so far, including any no longer kept: goes up by one per record. */
	UFUNCTION(BlueprintPure, Category = "Kite|Loops")
	int32 GetLoopRecordCount() const { return LoopTracker.GetTotalRecorded(); }

	/** The loop being flown now as a provisional, incomplete record (turn since its last whole loop); false when no run is open. */
	UFUNCTION(BlueprintPure, Category = "Kite|Loops")
	bool GetOpenLoop(FKiteLoopRecord& OutLoop) const { return LoopTracker.GetOpenRun(OutLoop); }

	/** Direction of the open loop run: +1 right, -1 left, 0 when none is open. */
	UFUNCTION(BlueprintPure, Category = "Kite|Loops")
	int32 GetLoopDirection() const { return LoopTracker.GetRunDirection(); }

	/** The loop tracker the kite steps, for its settings and the open run's total turn. */
	const FKiteLoopTracker& GetLoopTracker() const { return LoopTracker; }

	/** Place the kite parked at this azimuth (keeps elevation). */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	void SetAzimuthDeg(float InAzimuthDeg);

	/** Place the kite parked at this elevation (keeps azimuth). */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	void SetElevationDeg(float InElevationDeg);

	UFUNCTION(BlueprintCallable, Category = "Kite")
	void SetWindComponent(UWindComponent* InWindComponent);

	/**
	 * Place the kite by clock position and depth in the window the rider feels (see GetWindowAxis).
	 * ClockDeg: angle from the zenith around the window axis, positive to the right looking down it (90 = right horizon).
	 * DepthDeg: angle from the window edge towards the middle of the window.
	 * The kite then settles to the depth its lift and drag give it.
	 */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	void SetWindowPosition(float ClockDeg, float DepthDeg);

	/** Clock position of the kite around the window axis, positive to the right looking downwind. */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	float GetClockDeg() const;

	/** Angle of the kite from the window edge towards the middle of the window. */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	float GetWindowDepthDeg() const;

	/** Horizontal unit vector the true wind blows towards, sampled at the rider (RiderWindHeightCm above their feet). */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	FVector GetDownwindDir() const;

	/** Horizontal unit vector the apparent wind (true wind minus rider velocity) blows towards: the axis of the window the rider feels. */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	FVector GetWindowAxis() const;

	/** Where the rider feels the wind: this far above their feet (cm), about chest height. The window axis and the downwind direction are sampled here. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Config", meta = (ClampMin = "0.0"))
	float RiderWindHeightCm;

	/** Where each line meets the bar, in front of the rider on the kite's side. */
	FVector GetBarEndWorldPosition(bool bLeft) const;

	/** The rider holds the bar: they say where its ends are, and the lines run from there to the kite. */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	void SetBarEnds(const FVector& LeftEnd, const FVector& RightEnd);

	/**
	 * The rider says where the chicken loop hangs (world, cm) and whether it is on the harness hook:
	 * hooked in, the power lines run from it up through the bar; unhooked, it dangles below the bar.
	 */
	void SetChickenLoop(const FVector& InHookPosition, bool bInHookedIn);

	/** Where the four lines meet a kite mesh, in the mesh's frame (cm, at size scale 1). */
	struct FLineAttachPoints
	{
		FVector FrontLeft;
		FVector FrontRight;
		FVector BackLeft;
		FVector BackRight;
	};

	/**
	 * The front (power) lines meet the bridle's pigtails and the back (steering) lines the wingtips'
	 * pigtails: read from the mesh's LineFrontLeft, LineFrontRight, LineBackLeft and LineBackRight
	 * sockets (scripts/editor/kite_meshes.py), so each model's lines meet its own outline. A missing
	 * mesh or socket falls back to where the first kite mesh had them.
	 */
	static FLineAttachPoints GetLineAttachPoints(const UStaticMesh* Mesh);

	/** The flying lines' rest lengths (cm), from the bar to the kite's pigtails: fixed by the rig, the kite's size and its mesh. */
	struct FLineRestLengths
	{
		float Steer = 0.0f;
		float Power = 0.0f;
	};

	/**
	 * What the rig cuts its lines to. The simulation holds the kite's centre LineLengthCm from the rider's
	 * origin; the lines run from the bar, NominalBarReachCm up them from there, to pigtails that hang below
	 * the canopy, so the power lines are the chord between those with the kite square to its lines. The
	 * steering lines are that chord and what the canopy's bank (VisualBankDeg) takes at a wingtip, so the
	 * bank never asks a line for more than it has; the slack this leaves at the other tip is not drawn.
	 */
	FLineRestLengths GetLineRestLengths() const;

	/** How far up the lines from the rider's origin the bar is held, for the rest lengths (cm). */
	static constexpr float NominalBarReachCm = 65.0f;
	/** Half the bar's width, where the steering lines leave it (cm). */
	static constexpr float BarHalfWidthCm = 25.0f;
	/** The canopy's bank at full steer (degrees): drawn only. */
	static constexpr float VisualBankDeg = 25.0f;
	/** The kite is drawn no further than this past where it flies to reach the end of its lines (cm). */
	static constexpr float MaxHangOutCm = 150.0f;

	/**
	 * How far along its lines the kite is drawn from where the simulation has it (cm, positive away from the
	 * bar): it hangs on the lines, so the longest is exactly at its rest length while they are tight.
	 */
	float GetLineHangShiftCm() const { return LineHangShiftCm; }

	/** From the harness hook to where the power lines leave the chicken loop (cm): kite_meshes.CHICKEN_LOOP_LENGTH_CM. */
	static constexpr float ChickenLoopLengthCm = 20.0f;
	/** How far below the bar the chicken loop hangs while unhooked (cm). */
	static constexpr float UnhookedChickenLoopDropCm = 45.0f;

	// Visual Components
	UStaticMeshComponent* GetKiteMesh() const { return KiteMesh; }
	UStaticMeshComponent* GetChickenLoopMesh() const { return ChickenLoopMesh; }
	/** The four flying lines (UKiteLinesComponent): UpdateVisuals gives it their ends and the kite's tension. */
	UKiteLinesComponent* GetLines() const { return Lines; }

private:
	float LineHangShiftCm = 0.0f;

public:

	/** Derived from the kite's position each update; use the setters to place the kite. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Kite|State")
	float AzimuthDeg;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Kite|State")
	float ElevationDeg;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Config", meta = (ClampMin = "100.0"))
	float LineLengthCm; // Default 2400 = 24m

	/** Flat area (m^2): the size a kite is sold by. Mass, added mass, turning circle and the mesh follow it; the air acts on GetProjectedAreaM2(). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Config", meta = (ClampMin = "1.0"))
	float AreaM2; // Default 12 m^2

	/**
	 * Share of the flat area the arched canopy presents to the air: lift, drag and the side force
	 * act on AreaM2 times this (a collapsed canopy drags on its full area, SlackDragCoefficient).
	 * Research: 0.65 to 0.80, typically 0.72 (docs/physics/research.md 1.7); 0.69 puts a 9 m^2 kite
	 * at the zenith in 30 kn at 1.09 kN (research 0.9 to 1.1). 1 flies on the flat area, as the model
	 * did before phase 2.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Aerodynamics", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float ProjectedAreaRatio;

	/** The area the air acts on (m^2): AreaM2 * ProjectedAreaRatio. */
	UFUNCTION(BlueprintPure, Category = "Kite")
	float GetProjectedAreaM2() const { return AreaM2 * ProjectedAreaRatio; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Config", meta = (ClampMin = "0.1"))
	float MassKg; // Default 3 kg

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|State", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Sheet; // 0..1

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|State", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	float Steer; // -1..1

	/** Mass of air the kite has to push around as it accelerates (kg), added to MassKg for inertia. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Aerodynamics")
	float AddedMassKg;

	/**
	 * Lift coefficient at the stall, the most the canopy can make. Research: 1.0 to 1.2 at 16 to 20 deg
	 * (docs/physics/research.md 1.2). SetKiteSize and SetKiteModel re-rig it as 1.1 times the model's
	 * lift scale; before phase 2 it was 1.2.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Aerodynamics")
	float MaxLiftCoefficient;

	/**
	 * Angle of attack at which the kite stalls (deg). 20: the top of the research's 16 to 20, so a
	 * kite overhead in the air keeps flying as the rider's sink raises its angle of attack. Before
	 * phase 2 it was 18.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Aerodynamics")
	float StallAngleDeg;

	/**
	 * Angle of attack at which the canopy makes no lift (deg): attached-flow lift follows the angle
	 * above it, reaching MaxLiftCoefficient at StallAngleDeg. A cambered tube kite still lifts at zero
	 * angle: research puts this at about -3 deg (docs/physics/research.md 1.2). Before phase 2 it was 0
	 * (no camber), with the trims 2 to 3 deg higher doing its job.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Aerodynamics", meta = (ClampMin = "-15.0", ClampMax = "5.0"))
	float ZeroLiftAngleDeg;

	/** How far the force on a stalled canopy leans towards its nose (deg). More recovers from a stall faster. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Aerodynamics")
	float StalledForwardTiltDeg;

	/** Drag coefficient at zero lift: canopy, tubes and lines. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Aerodynamics")
	float ParasiteDragCoefficient;

	/** Drag due to lift: Cd rises by this times Cl squared. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Aerodynamics")
	float InducedDragFactor;

	/**
	 * A kite bent into a turn is draggy, which keeps loop speed down: while the flow is attached the
	 * drag coefficient is multiplied by 1 + this times the steering reaching the canopy (0..1); a
	 * stalled canopy drags the same however it is bent. Research: 0.6 (Fechner et al. 2015,
	 * docs/physics/research.md 1.4).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Aerodynamics", meta = (ClampMin = "0.0"))
	float SteeringDragFactor;

	/** Resistance to sliding sideways through the air; makes the kite fly where it points. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Aerodynamics")
	float SideForceCoefficient;

	/** Drag coefficient of a kite that is not flying (slack lines), on its full area. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Aerodynamics")
	float SlackDragCoefficient;

	/** Slack in the lines (cm) at which the canopy has lost its shape completely and only drags. With less it still flies. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Aerodynamics", meta = (ClampMin = "1.0"))
	float SlackCollapseCm;

	/**
	 * Canopy trim angle with the bar out (deg): depowered. Added to the angle the flow meets the canopy
	 * at; parked at the window edge in 20 kn that is about 10.8 deg, so -15.4 gives -4.6 deg of angle
	 * of attack there, a luff margin rather than a collapse (the kite then settles deeper in the
	 * window at about +2 deg). Before phase 2 it was -22.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Aerodynamics")
	float TrimSheetedOutDeg;

	/**
	 * Canopy trim angle with the bar in (deg): powered. 3.6 gives 14.4 deg of angle of attack parked
	 * at the window edge in 20 kn, 5.6 deg short of the stall, and puts the bar's throw at 19 deg
	 * (research 12 to 20, docs/physics/research.md 1.5). Before phase 2 it was +2.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Aerodynamics")
	float TrimSheetedInDeg;

	/** Radius of the tightest turn, at full steering (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning")
	float MinTurnRadiusCm;

	/** How quickly the kite winds into a turn (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning")
	float TurnResponse;

	/** How strongly the nose swings round to face the air it is flying through (rad/s per m/s of sideways flow). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning")
	float WeathercockGain;

	/**
	 * How hard gravity turns the nose of a slow kite towards the water (rad m/s^2): the heading rate
	 * is this over the airspeed, times how far the kite is flying across the window and how low it
	 * is (sin(heading) cos(elevation)). For the 12 m^2 reference kite; smaller kites get more, by
	 * sqrt(ReferenceAreaM2 / AreaM2), as they turn more tightly. Research: Fechner's c_2, 6.28 for a
	 * 10 m^2 kite (Fechner et al. 2015, docs/physics/research.md 1.4), the value to tune towards. The
	 * default 2.4 is the most the park-hold assist holds its clock position against (within 4 deg);
	 * the old gravity term was 1.5.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Steering", meta = (ClampMin = "0.0"))
	float GravityTurnRadMPerS2;

	/**
	 * Dead time between the bar moving and the canopy answering, with the bar right in (s).
	 * Research: 100 to 150 ms powered (Elfert, Goehlich and Schmehl 2024, docs/research.md "Steering").
	 * The game flies a third of that (0.04 s; it was 0.15 before the feel epic): with the wind-up of
	 * the turn on top, the measured value left the nose 0.28 s behind the bar on the default ride,
	 * which reads as a kite that does not answer (docs/physics/feel.md, target 0.15 s).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Steering", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float SteeringDeadTimeSeconds;

	/**
	 * Extra dead time with the bar right out (s), scaled by how far out past the middle it is
	 * (GetSteeringDepower, DepoweredDeadTimeExponent): a depowered kite is slow to answer the bar.
	 * Research: 400 to 500 ms in all at minimum power (Elfert 2024), 0.15 + 0.3 = 0.45 s with the bar
	 * right out. The game keeps the ends at a third of the size: 0.04 + 0.1 = 0.14 s with the bar
	 * right out (see SteeringDeadTimeSeconds), and none of the extra from the bar's middle in.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Steering", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float DepoweredDeadTimeExtraSeconds;

	/**
	 * Turn rate from the bar with the bar right out, as a fraction of the turn rate with it right in;
	 * between there and FullSteeringSheet it follows the sheet (GetSteeringTurnRateScale). Research:
	 * the steering gain falls from 0.35 to 0.15 rad/m from full to minimum power, about 0.45 (Elfert
	 * 2024, docs/physics/research.md 1.4). The game uses 0.7: the coupling between depower and
	 * steering stays, but a rider who has sheeted out to spill a gust can still steer the kite out of
	 * trouble.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Steering", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DepoweredTurnRateFactor;

	/**
	 * The sheet (0 bar right out, 1 right in) from which the kite steers at its best: from here in
	 * the bar turns the kite as fast and as soon as with the bar right in, and only a bar pushed out
	 * past it softens the steering, down to DepoweredTurnRateFactor and up to
	 * DepoweredDeadTimeExtraSeconds with the bar right out. 0.5 is the bar's middle, where a spring
	 * loaded bar rests (AKiteRiderPawn::BarNeutralSheet) and where a touch player's bar sits whenever
	 * the thumb is off the power stick: resting the bar must not cost steering. 1 is the law before
	 * the feel epic, where the steering softened over the whole throw and the middle turned the kite
	 * 27% slower and 0.075 s later than the bar right in. Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Steering", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float FullSteeringSheet;

	/**
	 * The slowest air over the canopy the bar's turn rate is worked out for when the bar turns the
	 * kite's nose down (m/s). The turn rate is the chordwise airspeed over the turning radius, so a
	 * kite that has lost its airspeed (a big kite in light wind, a kite parked at the window edge, one
	 * that has just been stopped) would barely answer the bar and could not be dived for speed. Below
	 * this a nose-down turn is as quick as at it, so a slow kite turns down tighter than
	 * MinTurnRadiusCm. Turning the nose up is left to the airspeed the kite has: a floor on that turn
	 * points a stalled kite up the window before it can climb and it sinks into the water (a 12 m^2
	 * kite dropped at the window's edge in 15 kn went in with any floor from 6 m/s). 0 is the plain
	 * law. On the default ride the kite is faster than this and nothing changes. Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Steering", meta = (ClampMin = "0.0"))
	float MinSteeringFlowMS;

	/**
	 * How the extra dead time grows as the bar goes out past FullSteeringSheet:
	 * DepoweredDeadTimeExtraSeconds times GetSteeringDepower() to this power. 1 is linear in that
	 * part of the bar's throw. At 2 a bar a quarter of the throw out costs a quarter of the extra
	 * rather than half: the canopy unloads, and its answer to the bar slows, mostly in the last part
	 * of the throw. Estimate: the research gives the ends, not the shape in between.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Steering", meta = (ClampMin = "0.5", ClampMax = "4.0"))
	float DepoweredDeadTimeExponent;

	/** Heading the assist asks for at full steering, measured from nose-out: just past along-the-edge, so the kite also dips into the window and gains power as it travels. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning")
	float TravelHeadingDeg;

	/** Bar the assist applies per radian of heading error. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning")
	float SteerAssistGain;

	/**
	 * With the bar centred the kite flies back to the zenith (12 o'clock) the short way and parks
	 * there, on the water as in the air (AirborneZenithGain): the assist leans its nose towards 12 by
	 * this many degrees per degree of clock it still has to go... (2 and 45 since 2026-12-06, from 1
	 * and 20: clock 65 to within 10 deg of 12 in about 3 s standing in 20 kn, from 7.7 s.)
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning", meta = (ClampMin = "0.0"))
	float ZenithDriftGain;

	/** ...up to this much (deg of nose lean). More climbs faster. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float ZenithDriftMaxHeadingDeg;

	/**
	 * The return to 12 aims from where the kite will be this many seconds on at its present rate round
	 * the clock (up to 45 deg ahead), which eases the nose off before 12: a kite coming up fast out of a
	 * water loop is caught at 12 instead of swinging past it. 0 aims from where the kite is. Estimate,
	 * tuned on KiteSurf.Kite.CentredBarReturnsToTwelve.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ZenithReturnLeadSeconds;

	/**
	 * With the bar centred, hold the kite at the clock position it had when the bar was centred,
	 * instead of flying it back to 12, and after a landing bring it down to LandingParkClockDeg. Off
	 * by default: the owner's decision of 2026-12-06 is one rule everywhere, a centred bar flies the
	 * kite back to 12 and parks it, and riding powered takes a slight steer held (docs/physics/feel.md).
	 * It was on by default from the feel epic's workstream A until then. What is left of it is the kite
	 * school's auto-park (FLessonAssists::bAutoPark) and test fixtures that park a kite to measure it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist")
	bool bParkHoldAssist;

	/**
	 * The kite school's beginner hands (with FLessonAssists::bAutoPark): on the water the LoopClockDeg
	 * rule does not loop the kite, so a bar held over flies it round the window and the floor keeps it
	 * out of the water, instead of a held bar looping a big kite into the water from 35 deg round. In
	 * the air, and with SetLoopHeld, the loop rules are unchanged. Off outside lessons.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist")
	bool bNoWaterLoopAssist;

	/**
	 * With bParkHoldAssist, degrees of heading correction per degree the kite has drifted from where
	 * the bar was centred... 2.5 holds a kite parked low at the edge within 4 deg of its clock; it was
	 * 2 before phase 2, when the kite flew on its flat area and its weight counted for less.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning")
	float ParkHoldGain;

	/** ...up to this much (deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning")
	float ParkHoldMaxDeg;

	/**
	 * With bParkHoldAssist, where a centred bar holds the kite after a landing (deg of clock from 12,
	 * on the side the board is travelling). In the air a centred bar keeps the kite overhead
	 * (AirborneZenithGain); held there on the water it lifts without pulling and the rider stops, so
	 * the hold brings it down to here instead. A kite already lower on that side stays where it is.
	 * 0 holds the kite wherever the landing left it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float LandingParkClockDeg;

	/**
	 * How hard the nose is turned to bring the kite down to LandingParkClockDeg after a landing (deg
	 * of heading off "out"; ParkHoldMaxDeg is the least). It is a redirect: the kite comes down
	 * through the window in front and pulls the rider out of the landing. Within 10 deg of the hold it
	 * is the ordinary park hold again.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning", meta = (ClampMin = "0.0", ClampMax = "120.0"))
	float LandingRedirectHeadingDeg;

	/**
	 * The rider says each step whether they are in the air (the pawn does, from the board). In the air
	 * with the bar centred the assist flies the kite to 12 o'clock over them and holds it there
	 * (AirborneZenithGain), whatever bParkHoldAssist says: a kite overhead is what carries a rider
	 * through a jump. A bar over by less than AirLoopFullBarThreshold still travels, a full bar loops
	 * the kite its way from anywhere in the window (AirLoopFullBarThreshold), bar towards the kite's
	 * own side still loops, and the floor rule still applies.
	 */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	void SetRiderAirborne(bool bAirborne) { bRiderAirborne = bAirborne; }

	UFUNCTION(BlueprintPure, Category = "Kite")
	bool IsRiderAirborne() const { return bRiderAirborne; }

	/**
	 * How high the rider in the air is above the water (cm; the pawn says each step, from the board).
	 * The landing approach is timed from it (LandingApproachSeconds). Negative, the default, is "not
	 * known": a kite flown without it holds 12 all the way down, as before.
	 */
	UFUNCTION(BlueprintCallable, Category = "Kite")
	void SetRiderHeightAboveWaterCm(float InHeightCm) { RiderHeightAboveWaterCm = InHeightCm; }

	/**
	 * The landing approach: with the rider in the air, the bar centred and the water this many seconds
	 * away or less (a fall from their height at their vertical speed under AirHangGravityFactor of
	 * gravity), the hold stops keeping the
	 * kite at 12 and flies it forward and down to LandingParkClockDeg on the side the rider is
	 * travelling, as firmly as a bar held over (LandingRedirectHeadingDeg). That is the redirect a rider
	 * lands a big jump with: the kite speeds up through the window in front, its pull catches the fall
	 * and then drags the board out of the landing instead of sitting overhead or behind. A hop shorter
	 * than this never sends the kite to 12 at all. It needs a take-off with speed across the wind and
	 * the rider's height (SetRiderHeightAboveWaterCm). Once begun it lasts until the landing or until
	 * the bar is moved. 0 turns it off. Estimate, tuned on KiteSurf.Feel.*.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float LandingApproachSeconds;

	/** The share of gravity the landing approach's clock lets the rider fall under: the kite carries the rest. Estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float AirHangGravityFactor;

	/**
	 * Where a centred bar holds the kite through a jump when the rider took off with speed across the
	 * wind: this far from straight overhead towards the side they are travelling to (deg; a point of
	 * the sky in the true wind's frame, not the felt wind's, which swings as the rider drifts). A kite
	 * a little in front pulls the rider on across the wind as it carries them, where a kite at 12 or
	 * behind drags them straight downwind until there is no wind left in the lines to land with. 0, or
	 * a take-off with no speed across, holds 12 in the felt wind as before (AirborneZenithGain).
	 * Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", ClampMax = "80.0"))
	float AirHoldForwardDeg;

	/** Further from the hold's point than this (deg) the nose is flown straight at it; nearer, more and more into the wind. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "1.0", ClampMax = "90.0"))
	float AirHoldCaptureDeg;

	/**
	 * Which way the nose is kept once the kite is at the hold's point: this far upwind (true wind) of
	 * the direction of travel (deg). Under a falling rider the kite glides the way its nose points and
	 * tows them along, so it is kept forward and upwind; into the felt wind, a rider drifting downwind
	 * as fast as the wind has the kite glide downwind and tow them faster still. Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float AirGlideUpwindDeg;

	/**
	 * The hold's point leans upwind by this many degrees for each m/s the rider is drifting downwind,
	 * up to AirDriftBrakeMaxDeg: the kite goes over their head and holds them back. Left downwind of
	 * them it tows them up to the wind's own speed, and they land with no wind in the lines. 0 is no
	 * lean. Estimate, tuned on KiteSurf.Feel.*.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float AirDriftBrakeDegPerMS;

	/** ...up to this much (deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", ClampMax = "80.0"))
	float AirDriftBrakeMaxDeg;

	/**
	 * How far inside the window the landing approach brings the kite down (deg downwind of the line
	 * across the true wind, at LandingParkClockDeg from overhead). Brought down at the very edge, the
	 * kite is left upwind of it when the fall stops feeding it and the lines go slack as the board
	 * touches; inside, it is flying and pulling when they do. Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", ClampMax = "80.0"))
	float LandingApproachDepthDeg;

	/**
	 * The landing approach in a storm: it is flown as above up to this true wind (kn), and from
	 * LandingApproachStormWindKnots it is a flare instead: the kite is flown to
	 * LandingApproachStormClockDeg, back over the rider's head, at the window's edge. In between the point
	 * it flies to slides from the one to the other. In 20 to 35 kn the dive in front carries the rider in
	 * and lands them softly; in 60 kn and over they come down at 50 kn across the water, the dived kite is
	 * low in front of that with nothing left to slow them, and the landing was a crash at 10 to 15 g, in
	 * 60 kn with the kite in the water. Flown back over them it pulls up and against their speed to the
	 * touchdown (3 to 6 g from 12 to 28 m in 50 to 90 kn). Estimates, tuned on KiteSurf.Wind.StormLandings.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float LandingApproachFullWindKnots;

	/** ...the wind (kn) from which the approach is all flare. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float LandingApproachStormWindKnots;

	/** ...and where the flare flies the kite: deg from straight up towards the side of travel, negative behind. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "-60.0", ClampMax = "60.0"))
	float LandingApproachStormClockDeg;

	/** The stall guard (AirStallGuardMarginDeg) stays on this long after a landing (s), while the kite comes back down to ride. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float StallGuardAfterLandingSeconds;

	/**
	 * An arcade assist, not physics: a kite looped with the rider in the air flies in the true wind
	 * plus this share of the rider's drift downwind. A rider in the air has nothing to hold against,
	 * so the kite's pull has them drifting at half the wind's speed or more by the top of a jump, and a
	 * loop flown in what is left over the canopy has no yank (0.7 body weights in 20 kn). 0 is the
	 * plain apparent wind; at 1 the loop feels none of the drift and its pull is hard to bound (7 body
	 * weights and thrown riders in 30 kn). Estimate, tuned on KiteSurf.Feel.AirLoopCompletes.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AirLoopDriftWindShare;

	/**
	 * An arcade assist, not physics: riding on the water with the track well below a beam reach, the
	 * kite flies in the true wind plus this share of the rider's speed downwind. A real rider going
	 * downwind keeps the kite powered by flying it (sine-ing it up and down the window); a player holding
	 * a slight steer parks it at the window's edge, where a kite carried downwind with the rider has
	 * almost no air over it (6 to 7 m/s in 20 kn) and the board falls off the plane. Fades in between
	 * DownwindDriveFromDeg and DownwindDriveFullDeg below the beam, so a beam reach, upwind and the
	 * approach to a jump are not touched, fades out as the kite climbs above DownwindDriveLowElevationDeg
	 * (a send), and is off in the air. 0 is the plain apparent wind.
	 * Estimate, tuned on KiteSurf.Feel.DownwindKeepsPlaning.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DownwindDriveShare;

	/** The rider's track this far below a beam reach (deg) starts the downwind drive (DownwindDriveShare). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float DownwindDriveFromDeg;

	/** At this far below a beam reach (deg) and deeper the downwind drive is whole. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float DownwindDriveFullDeg;

	/** The downwind drive is whole with the kite at or below this elevation (deg): kept low, as a downwinder rides it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float DownwindDriveLowElevationDeg;

	/** And off with the kite at or above this elevation (deg), so a send (which starts higher and climbs) and a kite parked up are flown in the plain wind. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float DownwindDriveHighElevationDeg;

	/** The downwind drive follows the track's angle with this time constant (s), so the yank of a send or a landing does not switch it on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float DownwindDriveSmoothingSeconds;

	/**
	 * The catch, an arcade assist with AirLoopDriftWindShare: a kite looped in the air never feels the
	 * rider drifting downwind faster than this share of the wind's speed, and keeps that wind until
	 * the landing. A loop thrown on the way up yanks the rider's speed across the wind round into
	 * drift (12 m/s of board speed in 30 kn becomes 17 m/s downwind, faster than the wind), and a kite
	 * left in what air remains goes slack and drops them from the top. 0 leaves the drift unbounded
	 * and ends the loop's wind with the loop. Estimate, tuned on KiteSurf.Physics.AirLoopFromClimbCompletes.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AirLoopMaxFeltDriftShare;

	/**
	 * How long after a loop in the air the kite keeps the loop's wind, fading out: the catch. It is
	 * given as the distance the wind blows in that time (m), so it is 2.0 s in 20 kn and 1.4 s in
	 * 30 kn: the 9 m^2 in 20 kn needs 1.75 s or more to land a loop thrown 0.3 s into an 8 m jump,
	 * and in 30 kn more than 1.5 s lands its loops harder (the assisted kite tows the rider downwind;
	 * kept to the landing, 8 s and 175 m). Estimate, tuned on KiteSurf.Physics.AirLoopFromClimbCompletes.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float AirLoopCatchWindM;

	/**
	 * The heli float, an arcade assist (docs/jumping.md, "Heli loops"): a kite looped in the air after
	 * the apex with the kite at HeliFloatMinElevationDeg or more above the rider spins over them like a
	 * rotor and holds their fall. While it turns, the rider's vertical speed is pushed towards
	 * HeliFloatRiseMS (a small rise early in the descent, never above the jump's apex) with at most
	 * this upward acceleration (m/s^2). The physics alone gives the rider nothing for hang time here:
	 * the kite looping across the top is fast but its pull is about what the overhead hold gives. 0
	 * turns the float and the carry off. Estimate, tuned on KiteSurf.Feel.HeliLoopExtendsHangTime.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float HeliFloatMaxAccelMS2;

	/** The least elevation of the kite above the rider (deg) at which a loop after the apex floats them (HeliFloatMaxAccelMS2). Estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float HeliFloatMinElevationDeg;

	/** The vertical speed (m/s, + up) the heli float steers the rider towards while they are more than HeliFloatApexMarginCm under the apex; 0 at and above it. Estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist")
	float HeliFloatRiseMS;

	/** Within this of the jump's apex (cm) the heli float only stops the fall, so a heli never takes the rider above the apex. Estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float HeliFloatApexMarginCm;

	/** How hard the heli float closes the gap to its target vertical speed (1/s): acceleration = this times the gap, up to the cap. Estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float HeliFloatGainPerS;

	/** The heli float builds up over this long (s) once a loop qualifies, so a heli thrown a moment before the water saves little. Estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float HeliFloatRampSeconds;

	/**
	 * Each further heli in the same jump floats this share of the one before (1, 0.65, 0.42, ...): two
	 * helis hang longer than one, the extra is bounded, and there is no endless hover. Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HeliFloatChainShare;

	/**
	 * The heli's carry: for HeliCarrySeconds after a heli turn completes (and fading over
	 * HeliCarryFadeSeconds after that) the rider's sink is held to at most this (m/s), with the same
	 * acceleration cap as the float: a heli finished 1.5 s or less before the water lands softly.
	 * Estimate, tuned on KiteSurf.Feel.HeliLoopSoftLanding.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float HeliCarrySinkMS;

	/** How long the heli's carry holds in full after a heli turn completes (s). Estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float HeliCarrySeconds;

	/** ...and how long it then fades out over (s). Estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float HeliCarryFadeSeconds;

	/** The heli float's and carry's upward acceleration on the rider this step (cm/s^2); the pawn applies it with the rider's mass. 0 when none. */
	UFUNCTION(BlueprintPure, Category = "Kite|Loops")
	float GetHeliFloatAccelCmS2() const { return HeliFloatAccelCmS2; }

	/** Whole heli turns flown in this flight (a loop after the apex with the kite high); 0 on the water. Goes up by one as each turn completes. */
	UFUNCTION(BlueprintPure, Category = "Kite|Loops")
	int32 GetHeliTurns() const { return HeliTurns; }

	/** The heli float is holding the rider this step (a heli turning, or its carry). */
	UFUNCTION(BlueprintPure, Category = "Kite|Loops")
	bool IsHeliFloating() const { return HeliFloatAccelCmS2 > 0.0f; }

	/**
	 * A loop with the rider in the air turns at least as fast as in this much air over the canopy
	 * (m/s; the turn rate is the flow over MinTurnRadiusCm), nose up or down. A loop slower than the
	 * jump has time for ends in the water. 0 is the plain law (MinSteeringFlowMS, nose down only).
	 * Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float AirLoopMinSteeringFlowMS;

	/**
	 * A loop in the air comes round before the water: thrown with less than a whole turn's time left
	 * in the fall, it turns as fast as it takes to bring the nose round this long before touchdown
	 * (s; the fall is timed once, as the loop is thrown, the way the landing approach times it:
	 * AirHangGravityFactor), so the bar is centred and the kite caught as the board touches. It is what lets the size for a light wind
	 * loop: the 10 m^2 in 18 kn is 2.4 s in the air, and its loop from the apex took longer than the
	 * 1.3 s left. 0 is off. Tuned between two failures: at 0.1 s the 18 kn loop from the apex does not
	 * come round, at 0.25 s the 20 kn loop jump is hurried too and pulls 2.33 BW, not 2.52. Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float AirLoopRoundBeforeWaterSeconds;

	/**
	 * The most that hurry turns the loop, as a multiple of its turn rate at AirLoopMinSteeringFlowMS:
	 * a big kite still loops slower than a small one, and a loop thrown too late for this does not
	 * come round. Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "1.0"))
	float AirLoopMaxHurry;

	/**
	 * A loop is pulled out above the water: while the nose points down the loop turns at least as
	 * fast as brings it level this far above the water (cm), from the kite's speed and height. A
	 * small kite's loop fits under it and is not touched; the 17 m^2 in 12 kn turns on a 7 m radius
	 * from 15 m up and went into the water. 0 is off. Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float LoopPullOutClearanceCm;

	/** The most the pull-out turns the loop, as a multiple of the turn rate the bar gives it. Estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "1.0"))
	float LoopPullOutMaxHurry;

	/** The pull-out only helps a loop thrown from this elevation (deg) or higher: looping a low kite still puts it in the water. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float LoopPullOutMinElevationDeg;

	/**
	 * A loop in the air flies in at least this wind (m/s), whole through the loop and fading with the
	 * catch after it (AirLoopCatchWindM): the yank a player feels in 18 kn on the 10 m^2 or 12 kn on the
	 * 17 m^2. From 20 kn (10.3 m/s) up it changes nothing. Arcade assist; 0 is off. Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float AirLoopMinWindMS;

	/** True while the landing approach is flying the kite forward (LandingApproachSeconds). */
	UFUNCTION(BlueprintPure, Category = "Kite")
	bool IsLandingApproach() const { return bLandingApproach; }

	/**
	 * The stall guard in the air: with the rider off the water and hooked in, their hands ease the bar
	 * as the canopy nears the stall, so however far in the bar is the angle of attack stays this many
	 * degrees short of StallAngleDeg (as far as letting the bar right out can take it; a kite slower
	 * and deeper than that still stalls). Without it, pulling the bar in at the pop with the kite slowed
	 * by the send stalls the canopy for the whole flight (40 to 50 deg, 0.2 body weights): no hang, no
	 * loop, a hard landing. On the water the bar is the rider's alone. Negative turns the guard off.
	 * Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist")
	float AirStallGuardMarginDeg;

	/**
	 * With the rider in the air and the bar centred, the assist leans the kite's nose towards 12 by
	 * this many degrees per degree of clock it still has to go... (on the water, ZenithDriftGain). At 2
	 * a kite sent for the timed jump in 30 kn reaches 12 about 1.5 s after take-off and is above 60 deg
	 * by 2.5 s; more gain does not get it there sooner (the rider's climb is what it waits for), and
	 * at 6 it overshoots and stalls. 0 turns the hold off: bar centred then does in the air what it
	 * does on the water (drift to 12, or bParkHoldAssist), as before phase 2.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float AirborneZenithGain;

	/** ...up to this much (deg of nose lean). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float AirborneZenithMaxHeadingDeg;

	// Unhooked freestyle (docs/tricks/T3.md 1.3). Assists, off by default: the pawn switches them.

	/**
	 * The low park, for a rider who has unhooked: with the bar centred the assist flies the kite to
	 * InElevationDeg (LowParkElevationDeg) above the horizon at the window edge and holds it there, on the water and in the
	 * air, instead of letting it drift up to 12. It takes priority over the airborne overhead hold
	 * (AirborneZenithGain) and over bParkHoldAssist, so an unhooked pop stays near ballistic and the
	 * kite pulls the hands, not up. The bar still travels, loops and keeps the floor rule as before.
	 * The kite stays on the side it is on (LowParkSide at exactly 12); steering it across and
	 * centring the bar parks it on the new side. Ignored while leashed.
	 */
	UFUNCTION(BlueprintCallable, Category = "Kite|Assist")
	void SetLowParkAssist(bool bOn, float InElevationDeg = 45.0f);

	UFUNCTION(BlueprintPure, Category = "Kite|Assist")
	bool IsLowParkAssistOn() const { return bLowParkAssist; }

	/** Whether the low park is on; SetLowParkAssist sets it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist")
	bool bLowParkAssist;

	/**
	 * Elevation the low park holds the kite at (deg above the horizon). 45: the freestyle park in
	 * docs/tricks.md 6.4; T3.1 PR 3 may lower it to 35 at most. Estimate. The assist turns it into a
	 * clock position with sin(elevation) = cos(clock) cos(depth) and holds that with ParkHoldGain and
	 * ParkHoldMaxDeg.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "10.0", ClampMax = "85.0", Units = "deg"))
	float LowParkElevationDeg;

	/**
	 * A high unhooked jump is landed like a hooked-in one. Falling with the bar centred, once the touchdown under
	 * the parked kite would come in at this sink or faster (m/s; from the height and the fall's speed under
	 * AirHangGravityFactor of gravity, as the landing approach times itself), the low park gives way for the rest
	 * of the flight to the airborne hold and its landing approach: the kite is flown up over the rider and then
	 * forward and down, and holds them up on the way. 8 m/s is a fall from 6.5 m: the unhooked pops of the trick
	 * list (to 5 m, 7 m/s) stay ballistic under the parked kite; a sent pop in 30 kn (9.6 m, 9.9 m/s) does not.
	 * 0 turns it off. Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", Units = "m/s"))
	float LowParkHighFallSinkMS;

	/** True while a high unhooked fall is flown on the airborne hold instead of the low park (LowParkHighFallSinkMS). */
	UFUNCTION(BlueprintPure, Category = "Kite|Assist")
	bool IsLowParkHighFall() const { return bLowParkHighFall; }

	/** The side (+1 right, -1 left) the low park uses for a kite at exactly 12 o'clock. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	float LowParkSide;

	/**
	 * The flick: dips the kite for Seconds to make line slack for a handle pass. While it runs the
	 * canopy's trim drops by FlickTrimDropDeg (GetTrimOffsetDeg), so it loses its pull at once, and
	 * with the low park on its target clock moves FlickClockDeg further round towards the horizon.
	 * A new request restarts the timer; placing the kite ends it. The flick assist toggle itself
	 * (on by default) belongs to whoever calls this (the pawn, T3.4).
	 */
	UFUNCTION(BlueprintCallable, Category = "Kite|Assist")
	void RequestFlick(float Seconds);

	/** Seconds left of the flick in progress; 0 when none. */
	UFUNCTION(BlueprintPure, Category = "Kite|Assist")
	float GetFlickSecondsLeft() const { return FlickSecondsLeft; }

	/** How long a flick lasts when the pawn asks for one (s). docs/tricks/T3.md 1.3; estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", Units = "s"))
	float FlickSeconds;

	/** Trim taken off the canopy during a flick (deg). Estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", ClampMax = "45.0", Units = "deg"))
	float FlickTrimDropDeg;

	/** How much further round towards the horizon the low park aims during a flick (deg of clock). Estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0", ClampMax = "45.0", Units = "deg"))
	float FlickClockDeg;

	/**
	 * The bar is lost and the kite hangs on the safety leash: nobody is flying it (no bar, no assist,
	 * no floor rule), its trim is LeashTrimDeg so the canopy flags, and the pull the rider feels is
	 * capped at LeashTensionCapN. A leashed kite that reaches the water stays there (it does not
	 * relaunch by itself) until the leash is cleared; the pawn clears it on a reset (T3.1 PR 2).
	 */
	UFUNCTION(BlueprintCallable, Category = "Kite|Assist")
	void SetLeashed(bool bInLeashed);

	UFUNCTION(BlueprintPure, Category = "Kite|Assist")
	bool IsLeashed() const { return bLeashed; }

	/** Trim of a kite flagging on its leash (deg, added to the bar's trim). Estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "-90.0", ClampMax = "0.0", Units = "deg"))
	float LeashTrimDeg;

	/** Most pull a leashed kite passes to the rider (N). Estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Assist", meta = (ClampMin = "0.0"))
	float LeashTensionCapN;

	/**
	 * Where the leash meets the rider (world, cm), for drawing: while leashed the centre (power) lines
	 * run from here instead of from the bar centre. Until it is set they keep the bar centre.
	 */
	UFUNCTION(BlueprintCallable, Category = "Kite|Assist")
	void SetLeashAnchor(const FVector& InAnchor);

	/**
	 * Trim added to the bar's (deg) in the last fixed step: LeashTrimDeg while leashed, otherwise
	 * -FlickTrimDropDeg during a flick, otherwise 0. StepFlight adds it to the canopy's trim.
	 */
	UFUNCTION(BlueprintPure, Category = "Kite|Assist")
	float GetTrimOffsetDeg() const { return TrimOffsetDeg; }

	/** The assist will not fly the kite lower than this; a loop, a stall or slack lines can take it lower. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning")
	float MinElevationDeg;

	/** The kite has hit the water when it gets this close to it (cm above world Z = 0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning")
	float CrashHeightCm;

	/** A kite on the water relaunches by itself after this long, or sooner if steered. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning")
	float RelaunchDelaySeconds;

	/** Wind needed to get a kite off the water (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning")
	float MinRelaunchWindCmS;

	/**
	 * The bar off the middle relaunches a kite once it has been down this long (s), so a bar still over
	 * from the crash does not snatch it up the instant it lands. Estimate (was 1 s).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning", meta = (ClampMin = "0.0"))
	float SteeredRelaunchAfterSeconds;

	/**
	 * Where a relaunched kite comes up (deg above the water), on the side it lay, RelaunchDepthDeg into
	 * the window: not wherever it came down (often deep in the power zone, 10 deg up, before). Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning", meta = (ClampMin = "5.0", ClampMax = "60.0"))
	float RelaunchElevationDeg;

	/** How far into the window from its edge the relaunched kite comes up (deg): enough air to fly in and hold the lines tight. Estimate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning", meta = (ClampMin = "0.0", ClampMax = "60.0"))
	float RelaunchDepthDeg;

	/**
	 * After a relaunch the kite climbs the window edge until it is this high (deg) or
	 * RelaunchClimbMaxSeconds have passed: with the bar centred it flies up the edge towards 12 (not
	 * held low by the park assist), and a bar held over flies it round the window but does not loop
	 * it, so a bar still over from the crash cannot put it straight back in. Estimate.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning", meta = (ClampMin = "0.0", ClampMax = "90.0"))
	float RelaunchClimbElevationDeg;

	/** The climb's time limit (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning", meta = (ClampMin = "0.0"))
	float RelaunchClimbMaxSeconds;

	/** True while a relaunched kite is climbing the edge (RelaunchClimbElevationDeg). */
	UFUNCTION(BlueprintPure, Category = "Kite")
	bool IsRelaunchClimbing() const { return RelaunchClimbSecondsLeft > 0.0f; }

	/** Cap on the pull passed to the rider, standing in for line stretch and the rider giving way (N). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Tuning")
	float MaxLineTensionN;

	/** Draw this kite's forces and its rider's as kite.Physics.Debug 1 does, whatever the console variable says. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Debug")
	bool bDrawDebug;

	/** The flight is stepped in sub-steps no longer than this (s), whatever UpdateKite is given. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Simulation", meta = (ClampMin = "0.0001"))
	float MaxStepSeconds;

	/** Most sub-steps one UpdateKite call will take; past that the sub-step grows. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kite|Simulation", meta = (ClampMin = "1"))
	int32 MaxStepsPerUpdate;

protected:
	UPROPERTY(Transient)
	TObjectPtr<UWindComponent> WindComponent;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> KiteMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ChickenLoopMesh;

	UPROPERTY(Transient)
	TObjectPtr<UKiteLinesComponent> Lines;

	void SetupVisuals();

	FVector GetWindAt(const FVector& Location) const;
	FVector GetRiderPosition() const;
	FVector GetRiderVelocity() const;

	/** Direction from the rider for an azimuth and elevation measured from the true wind. */
	FVector DirectionFromAngles(float InAzimuthDeg, float InElevationDeg) const;

	/** Rebuilds the flight state from AzimuthDeg / ElevationDeg: at line length there, moving with the rider, nose-out. */
	void PlaceParked();

	/** Updates KiteDir, AzimuthDeg and ElevationDeg from the kite's position. */
	void UpdateAngles();

	/** One fixed step of the flight dynamics; returns the line tension during the step (N). */
	float StepFlight(float StepSeconds, float SteerInput, const FVector& RiderPos, const FVector& RiderVelocity, const FVector& Wind);

	/** Lift and drag coefficients for an angle of attack in degrees, valid at any angle, with the steering (-1..1) reaching the canopy. */
	void GetAeroCoefficients(float AlphaDeg, float& OutLift, float& OutDrag, float SteerAmount = 0.0f) const;

	/** Steering the kite is flown with, from the rider's bar as it reaches the kite (Bar, after the dead time): the bar itself in loop mode, the assist's otherwise. */
	float ComputeSteering(float DeltaTime, float Bar, const FVector& RiderVelocity, const FVector& Wind);

	/** One bar position and when it was applied, for the steering dead time. */
	struct FSteerSample
	{
		float TimeSeconds = 0.0f;
		float Steer = 0.0f;
	};

	/** Forgets the bar's history: from now on it has been at Steer. */
	void ResetSteerHistory(float Steer);

	/** Remembers the rider's bar at this simulation time, and forgets what no dead time can reach back to. */
	void RecordSteer(float TimeSeconds, float Steer);

	/** Where the bar was at this simulation time, interpolated between the recorded steps. */
	float GetRecordedSteer(float TimeSeconds) const;

	const FSteerSample& GetSteerSample(int32 Index) const { return SteerHistory[(SteerHistoryStart + Index) % SteerHistory.Num()]; }

	/** The bar's recent positions, oldest first from SteerHistoryStart: a ring that grows when full. */
	TArray<FSteerSample> SteerHistory;
	int32 SteerHistoryStart = 0;
	int32 SteerHistoryNum = 0;

	/** The simulation time whose bar the kite last flew with (s). */
	float BarReadSeconds = -UE_BIG_NUMBER;

	void Crash();
	void Relaunch();

	/** Feeds the loop tracker this step: LastStepTurnDeg, the elevation, tension and the rider, and whether the kite is on the water. */
	void StepLoopTracker(const FVector& RiderPos, const FVector& RiderVelocity);

	/** Loop records from the kite's own per-step turn (T0.3). */
	FKiteLoopTracker LoopTracker;

	/** Heading turn in the last fixed step (deg, + right), set in StepFlight whether or not the kite is looping. */
	float LastStepTurnDeg = 0.0f;

	/** Unit vector from the rider to the kite. */
	FVector KiteDir;

	/** Unit vector in the direction of the kite's nose, at right angles to KiteDir. */
	FVector KiteHeading;

	/** World velocity of the kite (cm/s). */
	FVector KiteVelocity;

	FVector KiteWorldPosition;
	FRotator KiteWorldRotation;

	/** Where the kite was before the last step, for drawing it between steps. */
	FVector PrevKiteWorldPosition;

	/** Time the kite's simulation has advanced (s). */
	float SimTimeSeconds;

	float AirspeedCmS;
	float AngleOfAttackDeg;
	float TurnDeg;
	float CentredBarSeconds;
	float ParkClockDeg;
	float TurnRateRadS;
	float AppliedSteer = 0.0f;
	EKiteModel KiteModel = EKiteModel::Loop;
	FVector BarLeftEnd = FVector::ZeroVector;
	FVector BarRightEnd = FVector::ZeroVector;
	bool bHasBarEnds = false;
	bool bHasParkClock;
	/** The airborne overhead hold flew the kite last; the next park hold is a landing. */
	bool bHeldOverheadAirborne = false;
	/** The park hold is still bringing the kite down after a landing (LandingRedirectHeadingDeg). */
	bool bLandingRedirect = false;
	bool bPlacementPending;
	bool bLoopHeld;
	bool bRiderAirborne = false;
	/** SetRiderHeightAboveWaterCm; negative when nobody has said. */
	float RiderHeightAboveWaterCm = -1.0f;
	/** The landing approach has begun (LandingApproachSeconds). */
	bool bLandingApproach = false;
	/** The low park has given way to the airborne hold for this fall (LowParkHighFallSinkMS). */
	bool bLowParkHighFall = false;
	/** The side the rider took off travelling to across the true wind (+1 right of downwind, 0 none). */
	float AirTravelSide = 0.0f;
	/** How long the rider has been back on the water (s); large until they have flown. */
	float SecondsSinceRiderAirborne = 1000.0f;
	bool bLooping;
	float LoopSide;
	/** The turn rate (rad/s) a loop thrown in the air needs to come round before the water; 0 when it has the time (AirLoopRoundBeforeWaterSeconds). */
	float AirLoopRoundRateRadS;
	/** The kite's elevation (deg) as the loop was thrown (LoopPullOutMinElevationDeg). */
	float LoopStartElevationDeg = 90.0f;
	/** Seconds since the last loop in this flight ended (0 while looping; large when none was thrown): the catch fades with it (AirLoopCatchWindM). */
	float SecondsSinceAirLoop = 1000.0f;
	/** The heli float (HeliFloatMaxAccelMS2): this step's upward acceleration on the rider (cm/s^2). */
	float HeliFloatAccelCmS2 = 0.0f;
	/** The highest the rider has been above the water in this flight (cm); the heli never lifts them above it. */
	float HeliApexCm = 0.0f;
	/** The rider has started down in this flight: helis float only after the apex. */
	bool bHeliPastApex = false;
	/** The loop in progress began after the apex (a heli), and whether the kite was looping at the last heli step. */
	bool bHeliLoopBegunPastApex = false;
	bool bHeliWasLooping = false;
	/** Seconds since the rider started down in this flight. */
	float HeliSecondsPastApex = 0.0f;
	/** Heli turns completed in this flight, the degrees turned towards the next, and how long the current one has qualified (s). */
	int32 HeliTurns = 0;
	float HeliTurnDeg = 0.0f;
	float HeliQualifiedSeconds = 0.0f;
	/** Seconds since the last heli turn completed in this flight (large when none). */
	float SecondsSinceHeliTurn = 1000.0f;
	void StepHeliFloat(float StepSeconds, const FVector& RiderVelocity);
	/** How much of the downwind drive is on, 0 to 1, smoothed (DownwindDriveSmoothingSeconds). */
	float DownwindDriveAmount = 0.0f;
	/** The kite's clock at the last ComputeSteering, for its rate round the clock (ZenithReturnLeadSeconds). */
	float LastClockDeg = 0.0f;
	bool bHasLastClock = false;
	/** The rider was in the air at the last ComputeSteering: tells the step they left the water on. */
	bool bSteeredAirborne = false;
	/** The side (+1, -1) of a full bar held since the rider left the water, which does not loop in the air; 0 when none. */
	float AirHeldFullBarSide = 0.0f;
	/** The side (+1, -1) of the full bar being held in the air towards a loop, and for how long (s); 0 when none. */
	float AirFullBarSide = 0.0f;
	float AirFullBarSeconds = 0.0f;
	bool bCrashed;
	bool bLinesTaut;
	float CrashedSeconds;
	/** Time left of the climb after a relaunch (s); 0 when not climbing. */
	float RelaunchClimbSecondsLeft = 0.0f;

	/** The low park's side for this park (+1, -1), chosen when it starts and again after the bar has steered. */
	float LowParkActiveSide = 1.0f;
	bool bHasLowParkSide = false;
	float FlickSecondsLeft = 0.0f;
	bool bLeashed = false;
	FVector LeashAnchor = FVector::ZeroVector;
	bool bHasLeashAnchor = false;
	FVector ChickenLoopHook = FVector::ZeroVector;
	bool bChickenLoopHooked = false;
	/** See GetTrimOffsetDeg. */
	float TrimOffsetDeg = 0.0f;

	/** Recomputes TrimOffsetDeg from the leash and the flick. */
	void UpdateTrimOffset();

	float LineTensionN;
	FVector LineForce;
	FKiteStepDebug LastStepDebug;
};
