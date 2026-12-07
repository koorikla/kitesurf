#include "RideFeelComponent.h"
#include "BoardMovementComponent.h"
#include "KiteComponent.h"
#include "KiteRiderPawn.h"
#include "Camera/CameraComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/IConsoleManager.h"

namespace
{
	TAutoConsoleVariable<int32> CVarReducedMotion(
		TEXT("kitesurf.ReducedMotion"), 0,
		TEXT("1: reduced motion. No camera shake or pop punch, half the height widening and loop lead (the settings menu's REDUCED MOTION)."),
		ECVF_Default);
	TAutoConsoleVariable<int32> CVarRideFeel(
		TEXT("kitesurf.RideFeel"), 1,
		TEXT("0: no ride feel at all (camera widening, punch, shake, loop lead, squash and stretch), for before/after comparisons."),
		ECVF_Default);
}

URideFeelComponent::URideFeelComponent()
{
	// Driven by AKiteRiderPawn::UpdateCamera, so it runs after the pose and the framing each frame.
	PrimaryComponentTick.bCanEverTick = false;
}

float URideFeelComponent::ExpAlpha(float Rate, float DeltaTime)
{
	return Rate > 0.0f && DeltaTime > 0.0f ? 1.0f - FMath::Exp(-Rate * DeltaTime) : 0.0f;
}

bool URideFeelComponent::IsReducedMotion() const
{
	return bForceReducedMotion || CVarReducedMotion.GetValueOnGameThread() != 0;
}

void URideFeelComponent::Kick(float LandingG, ELandingGrade Grade)
{
	// Trauma from the load: nothing for a soft touchdown, most of the way for a slam.
	float Add = FMath::Clamp((LandingG - 2.0f) / 6.0f, 0.0f, 0.7f);
	if (Grade == ELandingGrade::Sketchy)
	{
		Add += 0.35f;
		Wobble = WobbleDeg;
		WobbleTime = 0.0f;
	}
	else if (Grade == ELandingGrade::Crash)
	{
		Add += 0.6f;
	}
	Trauma = FMath::Min(1.0f, Trauma + Add);
	// The squash: sized by g, always some.
	StretchSpeed -= FMath::Clamp(SquashKickPerG * (LandingG - 1.0f), 0.3f, SquashKickMax);
}

void URideFeelComponent::Advance(const FRideFeelInputs& Inputs, float DeltaTime)
{
	if (!bPrimed)
	{
		bPrimed = true;
		bWasAirborne = Inputs.bAirborne;
		LastLandingCount = Inputs.LandingCount;
	}
	if (DeltaTime <= 0.0f)
	{
		return;
	}

	// Events, from edges in the state.
	if (Inputs.bAirborne && !bWasAirborne && Inputs.bTakeoffPopped)
	{
		PunchTarget = PopPunchDeg;
		StretchSpeed += PopStretchKick;
	}
	if (Inputs.LandingCount != LastLandingCount)
	{
		Kick(Inputs.LandingG, Inputs.LandingGrade);
	}
	bWasAirborne = Inputs.bAirborne;
	LastLandingCount = Inputs.LandingCount;

	// Height: the view opens up as the rider climbs and settles back once down.
	const float HeightTarget = Inputs.bAirborne ? FMath::SmoothStep(HeightStartCm, HeightFullCm, Inputs.HeightAboveWaterCm) : 0.0f;
	HeightFov += (HeightTarget - HeightFov) * ExpAlpha(HeightTarget > HeightFov ? HeightOutRate : HeightInRate, DeltaTime);

	// The punch eases out to its target, which fades: a smooth bump rather than a step.
	Punch += (PunchTarget - Punch) * ExpAlpha(PunchRiseRate, DeltaTime);
	PunchTarget *= 1.0f - ExpAlpha(PunchFadeRate, DeltaTime);

	// Trauma fades linearly, which is frame-rate independent by itself.
	Trauma = FMath::Max(0.0f, Trauma - TraumaDecayPerSecond * DeltaTime);
	ShakeTime += DeltaTime;

	const FVector2D LeadTarget = Inputs.bKiteLooping
		? FVector2D(Inputs.KiteScreenDirection.X * LoopLeadYawDeg, Inputs.KiteScreenDirection.Y * LoopLeadPitchDeg)
		: FVector2D::ZeroVector;
	Lead += (LeadTarget - Lead) * ExpAlpha(LoopLeadRate, DeltaTime);

	// The body spring, sub-stepped so its bounce does not depend on the frame rate.
	const float Omega = 2.0f * PI * BodySpringHz;
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(DeltaTime / (1.0f / 240.0f)), 1, 64);
	const float H = DeltaTime / Steps;
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		StretchSpeed += (-Omega * Omega * Stretch - 2.0f * BodyDamping * Omega * StretchSpeed) * H;
		Stretch += StretchSpeed * H;
	}
	Stretch = FMath::Clamp(Stretch, -0.22f, 0.18f);

	WobbleTime += DeltaTime;
	Wobble *= 1.0f - ExpAlpha(WobbleFadeRate, DeltaTime);
}

float URideFeelComponent::GetFovAddDeg() const
{
	const bool bReduced = IsReducedMotion();
	return HeightFov * HeightFovDeg * (bReduced ? 0.5f : 1.0f) + (bReduced ? 0.0f : Punch);
}

float URideFeelComponent::GetArmAddCm() const
{
	return HeightFov * HeightPullBackCm * (IsReducedMotion() ? 0.5f : 1.0f);
}

float URideFeelComponent::GetViewPitchAddDeg() const
{
	const bool bReduced = IsReducedMotion();
	const float Shake = bReduced ? 0.0f : Trauma * Trauma * ShakePitchDeg * FMath::PerlinNoise1D(ShakeTime * ShakeFrequencyHz + 11.3f);
	return Shake + Lead.Y * (bReduced ? 0.4f : 1.0f);
}

float URideFeelComponent::GetViewYawAddDeg() const
{
	const bool bReduced = IsReducedMotion();
	const float Shake = bReduced ? 0.0f : Trauma * Trauma * ShakeYawDeg * FMath::PerlinNoise1D(ShakeTime * ShakeFrequencyHz + 47.9f);
	return Shake + Lead.X * (bReduced ? 0.4f : 1.0f);
}

float URideFeelComponent::GetCrouchAdd() const
{
	return FMath::Clamp(-Stretch * 2.5f, -0.4f, 0.6f);
}

float URideFeelComponent::GetTwistAddDeg() const
{
	return Wobble * FMath::Sin(2.0f * PI * WobbleHz * WobbleTime);
}

void URideFeelComponent::UpdateFromOwner(float DeltaTime)
{
	const AKiteRiderPawn* Pawn = Cast<AKiteRiderPawn>(GetOwner());
	if (!Pawn)
	{
		return;
	}
	const UBoardMovementComponent* Board = Pawn->GetBoardMovement();
	const UKiteComponent* Kite = Pawn->GetKite();
	UCameraComponent* Camera = Pawn->FindComponentByClass<UCameraComponent>();
	USpringArmComponent* Boom = Pawn->FindComponentByClass<USpringArmComponent>();

	FRideFeelInputs Inputs;
	if (Board)
	{
		Inputs.bAirborne = Board->GetBoardState() == EBoardState::Airborne;
		float WaterZ = 0.0f;
		FVector Normal;
		Board->SampleWaterSurface(Pawn->GetActorLocation(), WaterZ, Normal);
		Inputs.HeightAboveWaterCm = Pawn->GetActorLocation().Z - WaterZ;
		Inputs.LandingCount = Board->GetLandingCount();
		Inputs.LandingG = Board->GetLastLandingG();
		Inputs.LandingGrade = Board->GetLastLandingVerdict().Grade;
		Inputs.bTakeoffPopped = Board->WasLastTakeoffPopped();
	}
	if (Kite && Camera && Kite->IsLooping())
	{
		const FVector Velocity = Kite->GetKiteVelocity();
		const FRotator View = Camera->GetComponentRotation();
		const FRotationMatrix Axes(View);
		const FVector2D OnScreen(FVector::DotProduct(Velocity, Axes.GetUnitAxis(EAxis::Y)), FVector::DotProduct(Velocity, Axes.GetUnitAxis(EAxis::Z)));
		Inputs.bKiteLooping = true;
		Inputs.KiteScreenDirection = OnScreen.Size() > 100.0f ? OnScreen.GetSafeNormal() : FVector2D::ZeroVector;
	}
	if (CVarRideFeel.GetValueOnGameThread() == 0)
	{
		// Off: back to rest, so the drawn rider and the camera are exactly the pawn's own.
		bPrimed = false;
		HeightFov = PunchTarget = Punch = Trauma = Stretch = StretchSpeed = Wobble = 0.0f;
		Lead = FVector2D::ZeroVector;
		if (UPoseableMeshComponent* Body = Pawn->GetRiderBody())
		{
			Body->SetWorldScale3D(FVector::OneVector);
		}
		return;
	}
	Advance(Inputs, DeltaTime);

	// The camera: the pawn has just composed the shot; this widens it, never narrows it, and stays
	// inside the pawn's own caps so the framing rules still hold.
	if (Camera)
	{
		const float BaseFov = Camera->FieldOfView;
		Camera->SetFieldOfView(FMath::Min(BaseFov + GetFovAddDeg(), FMath::Max(BaseFov, Pawn->CameraMaxFOVDeg)));
		const float Pitch = GetViewPitchAddDeg();
		const float Yaw = GetViewYawAddDeg();
		if (Pitch != 0.0f || Yaw != 0.0f)
		{
			// In world terms, so the horizon stays level: pitch and yaw only, never roll.
			const FRotator View = Camera->GetComponentRotation();
			Camera->SetWorldRotation(FRotator(FMath::Clamp(View.Pitch + Pitch, -89.0f, 89.0f), View.Yaw + Yaw, 0.0f));
		}
	}
	if (Boom)
	{
		const float BaseArm = Boom->TargetArmLength;
		Boom->TargetArmLength = FMath::Min(BaseArm + GetArmAddCm(), FMath::Max(BaseArm, Pawn->CameraMaxArmLengthCm));
	}

	// The drawn rider: squash and stretch along the body, volume kept, about the feet.
	if (UPoseableMeshComponent* Body = Pawn->GetRiderBody())
	{
		const float Tall = 1.0f + Stretch;
		const float Wide = 1.0f / FMath::Sqrt(Tall);
		Body->SetWorldScale3D(FVector(Wide, Wide, Tall));
	}
}
