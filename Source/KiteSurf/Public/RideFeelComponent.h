#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Tricks/TrickTypes.h"
#include "RideFeelComponent.generated.h"

/** What the ride feel reads from the pawn each frame. All of it is state the simulation already has. */
struct FRideFeelInputs
{
	bool bAirborne = false;
	/** The board's height above the water under it (cm). */
	float HeightAboveWaterCm = 0.0f;
	/** Jumps landed so far (UBoardMovementComponent::GetLandingCount): a change is a landing. */
	int32 LandingCount = 0;
	/** The last landing's load and grade, read when LandingCount changes. */
	float LandingG = 1.0f;
	ELandingGrade LandingGrade = ELandingGrade::Clean;
	/** The take-off in progress was a pop (read on the airborne edge). */
	bool bTakeoffPopped = false;
	/** The kite is looping, and the way it moves on screen (x right, y up; unit or zero). */
	bool bKiteLooping = false;
	FVector2D KiteScreenDirection = FVector2D::ZeroVector;
};

/**
 * Presentation layered on top of the chase camera and the drawn rider (graphics epic, stream E):
 * the view widens and pulls back as the rider climbs, punches out on a pop, shakes on a hard or
 * sketchy landing and leads a looping kite; the rider stretches on the pop, squashes by the landing
 * g and wobbles on a sketchy landing. It reads state and changes nothing the simulation reads: no
 * force, timing or input. Every easing is exponential in DeltaTime (or a sub-stepped spring), so it
 * looks the same at any frame rate. kitesurf.ReducedMotion (the settings menu's REDUCED MOTION)
 * turns the shake and the punch off and halves the rest of the camera motion.
 *
 * AKiteRiderPawn calls Advance and ApplyToCamera at the end of UpdateCamera, and reads
 * GetCrouchAdd / GetTwistAddDeg when it poses the rider.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class KITESURF_API URideFeelComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URideFeelComponent();

	/** Read the owning AKiteRiderPawn's state, advance, and apply to its camera and rider mesh. */
	void UpdateFromOwner(float DeltaTime);

	/** Advance the feel by DeltaTime from these inputs. Public so tests can drive it directly. */
	void Advance(const FRideFeelInputs& Inputs, float DeltaTime);

	/** True when kitesurf.ReducedMotion is on (or bForceReducedMotion). */
	bool IsReducedMotion() const;

	/** Added to the chase camera's field of view (deg, >= 0, before the CameraMaxFOVDeg cap). */
	float GetFovAddDeg() const;
	/** Added to the boom length (cm, >= 0). */
	float GetArmAddCm() const;
	/** The shake and look-ahead added to the view's pitch and yaw (deg). Never roll. */
	float GetViewPitchAddDeg() const;
	float GetViewYawAddDeg() const;
	/** The landing trauma left (0..1); the shake goes as its square. */
	float GetTrauma() const { return Trauma; }
	/** The rider's stretch: + taller and thinner, - squashed (fraction of height). */
	float GetBodyStretch() const { return Stretch; }
	/** Added to the rig's crouch: the knees bend in a squash and straighten in a stretch. */
	float GetCrouchAdd() const;
	/** Added to the rig's torso twist: the sketchy-landing wobble (deg). */
	float GetTwistAddDeg() const;

	/** Tests: force reduced motion on without the cvar. */
	bool bForceReducedMotion = false;

	// Tuning. Arcade by intent (a skate game's big air); estimates.
	/** The widening at and above HeightFullCm (deg). */
	UPROPERTY(EditAnywhere, Category = "RideFeel|Camera")
	float HeightFovDeg = 14.0f;
	/** The pull-back at and above HeightFullCm (cm). */
	UPROPERTY(EditAnywhere, Category = "RideFeel|Camera")
	float HeightPullBackCm = 600.0f;
	UPROPERTY(EditAnywhere, Category = "RideFeel|Camera")
	float HeightStartCm = 150.0f;
	UPROPERTY(EditAnywhere, Category = "RideFeel|Camera")
	float HeightFullCm = 2000.0f;
	/** Exponential rates (1/s) the height widening follows going out and coming back in. */
	UPROPERTY(EditAnywhere, Category = "RideFeel|Camera")
	float HeightOutRate = 2.5f;
	UPROPERTY(EditAnywhere, Category = "RideFeel|Camera")
	float HeightInRate = 1.5f;
	/** The pop's punch out (deg), the rate it rises at and the rate it fades at (1/s). */
	UPROPERTY(EditAnywhere, Category = "RideFeel|Camera")
	float PopPunchDeg = 6.0f;
	UPROPERTY(EditAnywhere, Category = "RideFeel|Camera")
	float PunchRiseRate = 12.0f;
	UPROPERTY(EditAnywhere, Category = "RideFeel|Camera")
	float PunchFadeRate = 3.0f;
	/** The largest shake at full trauma (deg), its frequency (Hz) and the trauma lost per second. */
	UPROPERTY(EditAnywhere, Category = "RideFeel|Camera")
	float ShakePitchDeg = 2.2f;
	UPROPERTY(EditAnywhere, Category = "RideFeel|Camera")
	float ShakeYawDeg = 1.6f;
	UPROPERTY(EditAnywhere, Category = "RideFeel|Camera")
	float ShakeFrequencyHz = 8.0f;
	UPROPERTY(EditAnywhere, Category = "RideFeel|Camera")
	float TraumaDecayPerSecond = 1.4f;
	/** How far the view leads a looping kite (deg) and how fast it gets there (1/s). */
	UPROPERTY(EditAnywhere, Category = "RideFeel|Camera")
	float LoopLeadYawDeg = 7.0f;
	UPROPERTY(EditAnywhere, Category = "RideFeel|Camera")
	float LoopLeadPitchDeg = 4.0f;
	UPROPERTY(EditAnywhere, Category = "RideFeel|Camera")
	float LoopLeadRate = 3.0f;

	/** The pop's stretch kick and the landing's squash per g over 1 (stretch speed, 1/s). */
	UPROPERTY(EditAnywhere, Category = "RideFeel|Body")
	float PopStretchKick = 1.6f;
	UPROPERTY(EditAnywhere, Category = "RideFeel|Body")
	float SquashKickPerG = 0.35f;
	UPROPERTY(EditAnywhere, Category = "RideFeel|Body")
	float SquashKickMax = 2.4f;
	/** The body spring: frequency (Hz) and damping ratio; under 1 so it bounces once, cartoon-like. */
	UPROPERTY(EditAnywhere, Category = "RideFeel|Body")
	float BodySpringHz = 2.4f;
	UPROPERTY(EditAnywhere, Category = "RideFeel|Body")
	float BodyDamping = 0.35f;
	/** The sketchy wobble's twist (deg), frequency (Hz) and fade rate (1/s). */
	UPROPERTY(EditAnywhere, Category = "RideFeel|Body")
	float WobbleDeg = 16.0f;
	UPROPERTY(EditAnywhere, Category = "RideFeel|Body")
	float WobbleHz = 3.2f;
	UPROPERTY(EditAnywhere, Category = "RideFeel|Body")
	float WobbleFadeRate = 3.0f;

	/** 1 - exp(-Rate * DeltaTime): the frame-rate independent share of the way to a target. */
	static float ExpAlpha(float Rate, float DeltaTime);

private:
	void Kick(float LandingG, ELandingGrade Grade);

	bool bPrimed = false;
	bool bWasAirborne = false;
	int32 LastLandingCount = 0;
	float HeightFov = 0.0f;   // 0..1 share of the height widening, eased
	float PunchTarget = 0.0f; // deg
	float Punch = 0.0f;       // deg
	float Trauma = 0.0f;
	float ShakeTime = 0.0f;
	FVector2D Lead = FVector2D::ZeroVector; // deg (yaw, pitch)
	float Stretch = 0.0f;
	float StretchSpeed = 0.0f;
	float Wobble = 0.0f;      // deg amplitude left
	float WobbleTime = 0.0f;
};
