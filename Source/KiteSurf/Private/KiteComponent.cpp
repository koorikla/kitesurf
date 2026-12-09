#include "KiteComponent.h"
#include "WindComponent.h"
#include "KiteWindMath.h"
#include "KiteSurf.h"
#include "GameFramework/Actor.h"
#include "Components/StaticMeshComponent.h"
#include "KiteLinesComponent.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "KiteSurfUnits.h"

namespace
{
	constexpr float AirDensityKgM3 = KiteUnits::AirDensityKgM3;
	constexpr float GravityMS2 = KiteUnits::GravityMS2;
	constexpr float CmPerM = KiteUnits::CmPerM;
	// Bar travel below this counts as centred.
	const float CentredBarThreshold = 0.05f;
	// The loop counter restarts once the bar has been centred this long.
	const float TurnResetSeconds = 0.75f;
	// Lines count as at full length within this (cm).
	const float TautSlackCm = 5.0f;
	// The bar's history starts with room for this many steps and doubles when it runs out.
	const int32 MinSteerHistorySamples = 64;

	/** Unit tangent at Dir that points most nearly along Preferred; falls back to a stable choice at the poles. */
	FVector TangentTowards(const FVector& Dir, const FVector& Preferred)
	{
		FVector Tangent = Preferred - FVector::DotProduct(Preferred, Dir) * Dir;
		if (!Tangent.Normalize())
		{
			Tangent = FVector::UpVector - FVector::DotProduct(FVector::UpVector, Dir) * Dir;
			if (!Tangent.Normalize())
			{
				Tangent = FVector::ForwardVector - FVector::DotProduct(FVector::ForwardVector, Dir) * Dir;
				Tangent.Normalize();
			}
		}
		return Tangent;
	}

	/** Signed angle in radians from From to To about Axis, positive when To is to the right of From as seen looking along Axis from the rider. */
	float SignedAngleRightRad(const FVector& From, const FVector& To, const FVector& Axis)
	{
		return FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(From, Axis), To), FVector::DotProduct(From, To));
	}
}

UKiteComponent::UKiteComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;

	AzimuthDeg = 0.0f;
	ElevationDeg = 45.0f;
	LineLengthCm = 2400.0f; // 24 m
	RiderWindHeightCm = 150.0f;
	AreaM2 = 12.0f;
	ProjectedAreaRatio = 0.69f;
	MassKg = 3.0f;
	Sheet = 0.0f;
	Steer = 0.0f;

	AddedMassKg = 3.0f;
	MaxLiftCoefficient = 1.1f;
	StallAngleDeg = 20.0f;
	ZeroLiftAngleDeg = -3.0f;
	StalledForwardTiltDeg = 10.0f;
	ParasiteDragCoefficient = 0.09f;
	InducedDragFactor = 0.085f;
	SteeringDragFactor = 0.6f;
	SideForceCoefficient = 1.2f;
	SlackDragCoefficient = 0.7f;
	SlackCollapseCm = 150.0f;
	// Parked at the window edge in 20 kn the flow meets the canopy at about 10.8 deg; these put
	// the bar right in 5.6 deg short of the stall (14.4 deg) and right out at -4.6 deg, a luff
	// margin, for a bar throw of 19 deg of angle of attack (docs/physics/plan-2.md item 1).
	TrimSheetedOutDeg = -15.4f;
	TrimSheetedInDeg = 3.6f;

	MinTurnRadiusCm = 420.0f;
	TurnResponse = 14.0f;
	WeathercockGain = 0.2f;
	GravityTurnRadMPerS2 = 2.4f;
	SteeringDeadTimeSeconds = 0.04f;
	DepoweredDeadTimeExtraSeconds = 0.1f;
	DepoweredTurnRateFactor = 0.7f;
	FullSteeringSheet = 0.5f;
	MinSteeringFlowMS = 8.0f;
	DepoweredDeadTimeExponent = 2.0f;
	TravelHeadingDeg = 100.0f;
	SteerAssistGain = 2.5f;
	ZenithDriftGain = 2.0f;
	ZenithDriftMaxHeadingDeg = 45.0f;
	ZenithReturnLeadSeconds = 0.2f;
	bParkHoldAssist = false;
	bNoWaterLoopAssist = false;
	ParkHoldGain = 2.5f;
	ParkHoldMaxDeg = 45.0f;
	LandingParkClockDeg = 55.0f;
	LandingRedirectHeadingDeg = 80.0f;
	AirborneZenithGain = 2.0f;
	AirborneZenithMaxHeadingDeg = 45.0f;
	LandingApproachSeconds = 1.4f;
	LandingApproachDepthDeg = 50.0f;
	LandingApproachFullWindKnots = 42.0f;  // the wind at the kite: 35 kn at the water is 38.5 kn up there
	LandingApproachStormWindKnots = 55.0f;
	LandingApproachStormClockDeg = -20.0f;
	AirHangGravityFactor = 0.5f;
	AirHoldForwardDeg = 25.0f;
	AirHoldCaptureDeg = 30.0f;
	AirGlideUpwindDeg = 30.0f;
	AirDriftBrakeDegPerMS = 6.0f;
	AirDriftBrakeMaxDeg = 40.0f;
	AirStallGuardMarginDeg = 3.0f;
	StallGuardAfterLandingSeconds = 3.0f;
	AirLoopDriftWindShare = 0.5f;
	AirLoopMaxFeltDriftShare = 0.35f;
	DownwindDriveShare = 1.0f;
	DownwindDriveFromDeg = 15.0f;
	DownwindDriveFullDeg = 60.0f;
	DownwindDriveSmoothingSeconds = 0.5f;
	DownwindDriveLowElevationDeg = 20.0f;
	DownwindDriveHighElevationDeg = 30.0f;
	AirLoopCatchWindM = 21.0f;
	HeliFloatMaxAccelMS2 = 10.0f;
	HeliFloatMinElevationDeg = 30.0f;
	HeliFloatRiseMS = 1.0f;
	HeliFloatApexMarginCm = 100.0f;
	HeliFloatGainPerS = 10.0f;
	HeliFloatRampSeconds = 0.3f;
	HeliFloatChainShare = 0.65f;
	HeliCarrySinkMS = 3.0f;
	HeliCarrySeconds = 2.0f;
	HeliCarryFadeSeconds = 1.0f;
	AirLoopMinSteeringFlowMS = 18.0f;
	AirLoopRoundBeforeWaterSeconds = 0.18f;
	AirLoopMaxHurry = 1.5f;
	LoopPullOutClearanceCm = 300.0f;
	LoopPullOutMaxHurry = 2.0f;
	LoopPullOutMinElevationDeg = 30.0f;
	AirLoopMinWindMS = 10.0f;
	bLowParkAssist = false;
	LowParkElevationDeg = 45.0f;
	LowParkHighFallSinkMS = 8.0f;
	LowParkSide = 1.0f;
	FlickSeconds = 0.3f;
	FlickTrimDropDeg = 8.0f;
	FlickClockDeg = 10.0f;
	LeashTrimDeg = -45.0f;
	LeashTensionCapN = 120.0f;
	MinElevationDeg = 10.0f;
	CrashHeightCm = 60.0f;
	RelaunchDelaySeconds = 3.0f;
	MinRelaunchWindCmS = 350.0f;
	SteeredRelaunchAfterSeconds = 0.4f;
	RelaunchElevationDeg = 20.0f;
	RelaunchDepthDeg = 45.0f;
	RelaunchClimbElevationDeg = 35.0f;
	RelaunchClimbMaxSeconds = 5.0f;
	MaxLineTensionN = 6000.0f;
	bDrawDebug = false;
	MaxStepSeconds = 1.0f / 240.0f;
	MaxStepsPerUpdate = 48;

	KiteDir = FVector(FMath::Cos(FMath::DegreesToRadians(45.0f)), 0.0f, FMath::Sin(FMath::DegreesToRadians(45.0f)));
	KiteHeading = FVector::UpVector;
	KiteVelocity = FVector::ZeroVector;
	KiteWorldPosition = FVector::ZeroVector;
	KiteWorldRotation = FRotator::ZeroRotator;

	AirspeedCmS = 0.0f;
	AngleOfAttackDeg = 0.0f;
	TurnDeg = 0.0f;
	CentredBarSeconds = 0.0f;
	ParkClockDeg = 0.0f;
	TurnRateRadS = 0.0f;
	bHasParkClock = false;
	bPlacementPending = true;
	bLoopHeld = false;
	bLooping = false;
	LoopSide = 0.0f;
	AirLoopRoundRateRadS = 0.0f;
	LoopClockDeg = 35.0f;
	WaterLoopFullBarThreshold = 0.85f;
	AirLoopFullBarThreshold = 0.85f;
	AirLoopHoldSeconds = 0.3f;
	bCrashed = false;
	bLinesTaut = true;
	PrevKiteWorldPosition = FVector::ZeroVector;
	SimTimeSeconds = 0.0f;
	CrashedSeconds = 0.0f;

	LineTensionN = 0.0f;
	LineForce = FVector::ZeroVector;

	KiteMesh = nullptr;
	ChickenLoopMesh = nullptr;
	Lines = nullptr;
}

void UKiteComponent::BeginPlay()
{
	Super::BeginPlay();

	if (AActor* Owner = GetOwner())
	{
		WindComponent = Owner->FindComponentByClass<UWindComponent>();
		if (WindComponent)
		{
			AddTickPrerequisiteComponent(WindComponent);
		}
	}

	UpdateKite(0.0f);
	SetupVisuals();
}

void UKiteComponent::SetupVisuals()
{
	AActor* Owner = GetOwner();
	if (!Owner || !GetWorld())
	{
		return;
	}

	// 1. Kite Static Mesh Component
	if (!KiteMesh)
	{
		KiteMesh = NewObject<UStaticMeshComponent>(Owner, TEXT("KiteVisualMesh"));
		if (KiteMesh)
		{
			KiteMesh->RegisterComponent();
			KiteMesh->SetMobility(EComponentMobility::Movable);
			KiteMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, KiteGear::GetMeshPath(KiteModel)))
			{
				KiteMesh->SetStaticMesh(Mesh);
			}
			KiteMesh->SetWorldScale3D(FVector(GetSizeScale()));
		}
	}

	// The chicken loop, at the bottom of the power lines on the rider's harness hook.
	if (!ChickenLoopMesh)
	{
		ChickenLoopMesh = NewObject<UStaticMeshComponent>(Owner, TEXT("KiteChickenLoop"));
		if (ChickenLoopMesh)
		{
			ChickenLoopMesh->RegisterComponent();
			ChickenLoopMesh->SetMobility(EComponentMobility::Movable);
			ChickenLoopMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			ChickenLoopMesh->SetCastShadow(false);
			if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Meshes/SM_ChickenLoop")))
			{
				ChickenLoopMesh->SetStaticMesh(Mesh);
			}
		}
	}

	// 2. The four flying lines: one component draws them from the ends UpdateVisuals gives it.
	if (!Lines)
	{
		Lines = NewObject<UKiteLinesComponent>(Owner, TEXT("KiteLines"));
		if (Lines)
		{
			Lines->RegisterComponent();
			// Drawn after the pawn's tick has placed the kite and the bar this frame, not a frame behind.
			Lines->AddTickPrerequisiteActor(Owner);
			Lines->AddTickPrerequisiteComponent(this);
		}
	}

	UpdateVisuals();
}

void UKiteComponent::UpdateVisuals(float Alpha)
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	// Drawn between the last two simulation states, so the canopy moves smoothly however the
	// frame rate divides the fixed step.
	const FVector SimPosition = PrevKiteWorldPosition.IsZero() ? KiteWorldPosition : FMath::Lerp(PrevKiteWorldPosition, KiteWorldPosition, FMath::Clamp(Alpha, 0.0f, 1.0f));

	// The canopy faces out along the lines with its leading edge towards the kite's heading,
	// banked into the turn.
	FRotator BaseRot = FRotationMatrix::MakeFromXZ(KiteHeading, KiteDir).Rotator();
	BaseRot.Roll += Steer * VisualBankDeg;
	KiteWorldRotation = BaseRot;

	// Update line attachments: connecting from rider control bar to kite wing tips
	const FVector LeftBarPos = GetBarEndWorldPosition(true);
	const FVector RightBarPos = GetBarEndWorldPosition(false);

	// The chicken loop: on the harness hook when hooked in, otherwise hanging below the bar on the depower line.
	const FVector BarCentre = (LeftBarPos + RightBarPos) * 0.5f;
	const FVector UpTheLines = (SimPosition - (bChickenLoopHooked ? ChickenLoopHook : BarCentre)).GetSafeNormal();
	const FVector ChickenLoopPos = bChickenLoopHooked ? ChickenLoopHook : BarCentre - UpTheLines * UnhookedChickenLoopDropCm;
	if (ChickenLoopMesh)
	{
		const FVector BarSpan = RightBarPos - LeftBarPos;
		const FMatrix LoopAxes = BarSpan.IsNearlyZero() ? FRotationMatrix::MakeFromX(UpTheLines) : FRotationMatrix::MakeFromXY(UpTheLines, BarSpan);
		ChickenLoopMesh->SetWorldLocationAndRotation(ChickenLoopPos, LoopAxes.ToQuat());
	}

	// The power lines run from the chicken loop up through the bar while hooked in, from the bar centre
	// unhooked, and with the bar lost from where the leash meets the rider.
	FVector CenterBarPos = BarCentre;
	if (bLeashed && bHasLeashAnchor)
	{
		CenterBarPos = LeashAnchor;
	}
	else if (bChickenLoopHooked)
	{
		CenterBarPos = ChickenLoopPos + UpTheLines * ChickenLoopLengthCm;
	}

	// The steering lines run to the wingtips' pigtails and the power lines to the bridle's, as the mesh has them.
	const float SizeScale = GetSizeScale();
	const FLineAttachPoints Attach = GetLineAttachPoints(KiteMesh ? KiteMesh->GetStaticMesh() : nullptr);
	constexpr int32 NumLines = FKiteLinesInput::NumLines; // in EKiteLine's order
	const FVector LineStarts[NumLines] = { LeftBarPos, RightBarPos, CenterBarPos, CenterBarPos };
	const FVector LineEndOffsets[NumLines] = {
		KiteWorldRotation.RotateVector(Attach.BackLeft * SizeScale), KiteWorldRotation.RotateVector(Attach.BackRight * SizeScale),
		KiteWorldRotation.RotateVector(Attach.FrontLeft * SizeScale), KiteWorldRotation.RotateVector(Attach.FrontRight * SizeScale) };
	const FLineRestLengths Rest = GetLineRestLengths();
	const float LineRestCm[NumLines] = { Rest.Steer, Rest.Steer, Rest.Power, Rest.Power };

	// The simulation holds the kite's centre at line length from the rider's origin, but the lines run from
	// the bar to pigtails on a banked canopy: drawn there, a line would be as long as that chord happened
	// to be. So the kite is drawn hanging on its lines: moved along them until the longest is exactly at
	// its rest length, and no line is ever drawn longer than it is. Slack in the rig brings it that much nearer.
	const FVector HangDir = (SimPosition - CenterBarPos).GetSafeNormal(UE_SMALL_NUMBER, KiteDir);
	auto LongestOverRestCm = [&](float ShiftCm)
	{
		float OverCm = -TNumericLimits<float>::Max();
		for (int32 Index = 0; Index < NumLines; ++Index)
		{
			OverCm = FMath::Max(OverCm, static_cast<float>(FVector::Dist(SimPosition + HangDir * ShiftCm + LineEndOffsets[Index], LineStarts[Index])) - LineRestCm[Index]);
		}
		return OverCm;
	};
	// The lines are within a few degrees of HangDir, so a line's length changes by nearly what the kite moves: each pass leaves a hundredth of the error.
	float HangShiftCm = 0.0f;
	for (int32 Pass = 0; Pass < 4; ++Pass)
	{
		HangShiftCm -= LongestOverRestCm(HangShiftCm);
	}
	const float SimDistanceCm = static_cast<float>(FVector::Dist(SimPosition, GetRiderPosition()));
	HangShiftCm = FMath::Min(HangShiftCm - FMath::Max(LineLengthCm - SimDistanceCm, 0.0f), MaxHangOutCm);
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		// Whatever the geometry (a lost bar, a kite beside the rider): shorter, never longer.
		const float OverCm = LongestOverRestCm(HangShiftCm);
		if (OverCm > -0.01f)
		{
			HangShiftCm -= 1.05f * OverCm + 0.02f;
		}
	}
	LineHangShiftCm = HangShiftCm;
	const FVector DrawPosition = SimPosition + HangDir * HangShiftCm;

	if (KiteMesh)
	{
		KiteMesh->SetWorldLocationAndRotation(DrawPosition, KiteWorldRotation);
	}

	if (Lines)
	{
		// The lines only read: their ends, their lengths, how far the kite is, the tension and the air across them.
		FKiteLinesInput LinesInput;
		for (int32 Index = 0; Index < NumLines; ++Index)
		{
			LinesInput.Start[Index] = LineStarts[Index];
			LinesInput.End[Index] = DrawPosition + LineEndOffsets[Index];
			LinesInput.RestLengthCm[Index] = LineRestCm[Index];
		}
		LinesInput.LineLengthCm = LineLengthCm;
		LinesInput.KiteDistanceCm = SimDistanceCm;
		LinesInput.TensionN = LineTensionN;
		LinesInput.AirVelocity = GetWindAt((CenterBarPos + DrawPosition) * 0.5f) - (KiteVelocity + GetRiderVelocity()) * 0.5f;
		Lines->SetInput(LinesInput);
	}
}

UKiteComponent::FLineRestLengths UKiteComponent::GetLineRestLengths() const
{
	const float SizeScale = GetSizeScale();
	const FLineAttachPoints Attach = GetLineAttachPoints(KiteMesh ? KiteMesh->GetStaticMesh() : nullptr);
	// In the kite's frame Z runs out along the lines and Y along the span; the bar is square to the lines below it.
	const float BarToKiteCm = LineLengthCm - NominalBarReachCm;
	auto ChordCm = [&](const FVector& Socket, float BarY)
	{
		return static_cast<float>(FVector(Socket.X * SizeScale, Socket.Y * SizeScale - BarY, BarToKiteCm + Socket.Z * SizeScale).Size());
	};
	const float BankSin = FMath::Sin(FMath::DegreesToRadians(VisualBankDeg));
	FLineRestLengths Rest;
	Rest.Power = FMath::Max(ChordCm(Attach.FrontLeft, 0.0f), ChordCm(Attach.FrontRight, 0.0f));
	Rest.Steer = FMath::Max(ChordCm(Attach.BackLeft, -BarHalfWidthCm) + FMath::Abs(Attach.BackLeft.Y) * SizeScale * BankSin,
		ChordCm(Attach.BackRight, BarHalfWidthCm) + FMath::Abs(Attach.BackRight.Y) * SizeScale * BankSin);
	return Rest;
}

void UKiteComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UpdateKite(DeltaTime);
	UpdateVisuals();
}

void UKiteComponent::SteerKite(float Axis)
{
	Steer = FMath::Clamp(Axis, -1.0f, 1.0f);
}

void UKiteComponent::SetLoopHeld(bool bHeld)
{
	bLoopHeld = bHeld;
}

void UKiteComponent::SheetKite(float Amount)
{
	Sheet = FMath::Clamp(Amount, 0.0f, 1.0f);
}

void UKiteComponent::SetLowParkAssist(bool bOn, float InElevationDeg)
{
	if (bOn != bLowParkAssist)
	{
		bHasLowParkSide = false; // choose the side afresh from where the kite is now
	}
	bLowParkAssist = bOn;
	LowParkElevationDeg = FMath::Clamp(InElevationDeg, 10.0f, 85.0f);
}

void UKiteComponent::RequestFlick(float Seconds)
{
	FlickSecondsLeft = FMath::Max(Seconds, 0.0f);
	UpdateTrimOffset();
}

void UKiteComponent::SetLeashed(bool bInLeashed)
{
	bLeashed = bInLeashed;
	if (bLeashed)
	{
		bLooping = false;
		bHasParkClock = false;
		bLandingRedirect = false;
		bHasLowParkSide = false;
	}
	UpdateTrimOffset();
}

void UKiteComponent::SetLeashAnchor(const FVector& InAnchor)
{
	LeashAnchor = InAnchor;
	bHasLeashAnchor = true;
}

void UKiteComponent::UpdateTrimOffset()
{
	TrimOffsetDeg = bLeashed ? LeashTrimDeg : (FlickSecondsLeft > 0.0f ? -FlickTrimDropDeg : 0.0f);
}

FVector UKiteComponent::GetLineForce() const
{
	return LineForce;
}

float UKiteComponent::GetLineTensionN() const
{
	return LineTensionN;
}

FVector UKiteComponent::GetKiteWorldPosition() const
{
	return KiteWorldPosition;
}

float UKiteComponent::GetAzimuthDeg() const
{
	return AzimuthDeg;
}

float UKiteComponent::GetElevationDeg() const
{
	return ElevationDeg;
}

FVector UKiteComponent::GetKiteVelocity() const
{
	return KiteVelocity;
}

FRotator UKiteComponent::GetKiteRotation() const
{
	return KiteWorldRotation;
}

void UKiteComponent::SetAzimuthDeg(float InAzimuthDeg)
{
	AzimuthDeg = FMath::Clamp(InAzimuthDeg, -180.0f, 180.0f);
	bPlacementPending = true;
}

void UKiteComponent::SetElevationDeg(float InElevationDeg)
{
	ElevationDeg = FMath::Clamp(InElevationDeg, 0.0f, 90.0f);
	bPlacementPending = true;
}

void UKiteComponent::SetWindComponent(UWindComponent* InWindComponent)
{
	WindComponent = InWindComponent;
}

void UKiteComponent::SetWindowPosition(float ClockDeg, float DepthDeg)
{
	// The window is the one the rider feels: its axis is the apparent wind, so the same clock and
	// depth put the kite in flyable air whether the rider is standing or riding.
	const float Clock = FMath::DegreesToRadians(FMath::Clamp(ClockDeg, -90.0f, 90.0f));
	const float Depth = FMath::DegreesToRadians(FMath::Clamp(DepthDeg, 0.0f, 90.0f));
	const FVector Axis = GetWindowAxis();
	const FVector AxisRight = FVector::CrossProduct(FVector::UpVector, Axis);
	const FVector Dir = Axis * FMath::Sin(Depth) + (AxisRight * FMath::Sin(Clock) + FVector::UpVector * FMath::Cos(Clock)) * FMath::Cos(Depth);

	// Stored as azimuth and elevation from the true wind, which is what PlaceParked rebuilds from.
	const FVector Downwind = GetDownwindDir();
	const FVector Crosswind = FVector::CrossProduct(FVector::UpVector, Downwind);
	AzimuthDeg = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Dir, Crosswind), FVector::DotProduct(Dir, Downwind)));
	ElevationDeg = FMath::Clamp(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Dir.Z, -1.0f, 1.0f))), 0.0f, 90.0f);
	bPlacementPending = true;
}

float UKiteComponent::GetClockDeg() const
{
	// A kite that has been placed but not yet flown is where it was placed.
	const FVector Dir = bPlacementPending ? DirectionFromAngles(AzimuthDeg, ElevationDeg) : KiteDir;
	const FVector Axis = GetWindowAxis();
	const FVector AxisRight = FVector::CrossProduct(FVector::UpVector, Axis);
	return FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Dir, AxisRight), Dir.Z));
}

float UKiteComponent::GetWindowDepthDeg() const
{
	const FVector Dir = bPlacementPending ? DirectionFromAngles(AzimuthDeg, ElevationDeg) : KiteDir;
	return FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(Dir, GetWindowAxis()), -1.0f, 1.0f)));
}

FVector UKiteComponent::GetDownwindDir() const
{
	const FVector DownwindDir = GetWindAt(GetRiderPosition() + FVector(0.0f, 0.0f, RiderWindHeightCm)).GetSafeNormal2D();
	return DownwindDir.IsNearlyZero() ? FVector::ForwardVector : DownwindDir;
}

FVector UKiteComponent::GetWindowAxis() const
{
	const FVector TrueWind = GetWindAt(GetRiderPosition() + FVector(0.0f, 0.0f, RiderWindHeightCm));
	const FVector ApparentWind = UKiteWindMath::ApparentWind(TrueWind, GetRiderVelocity());
	const FVector Axis = ApparentWind.GetSafeNormal2D();
	return Axis.IsNearlyZero() ? GetDownwindDir() : Axis;
}

TConstArrayView<float> UKiteComponent::GetKiteSizesM2()
{
	static const float Sizes[] = { 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f, 12.0f, 14.0f, 17.0f };
	return Sizes;
}

float UKiteComponent::RecommendKiteSizeM2(float WindKnots, float RiderMassKg)
{
	// The rule of thumb riders use: area = 2.2 x weight / wind, then the nearest kite in the bag.
	const float IdealAreaM2 = 2.2f * FMath::Max(RiderMassKg, 1.0f) / FMath::Max(WindKnots, 1.0f);
	float Best = GetKiteSizesM2()[0];
	for (const float Size : GetKiteSizesM2())
	{
		if (FMath::Abs(Size - IdealAreaM2) < FMath::Abs(Best - IdealAreaM2))
		{
			Best = Size;
		}
	}
	return Best;
}

void UKiteComponent::SetKiteSize(float InAreaM2)
{
	AreaM2 = FMath::Clamp(InAreaM2, 1.0f, 25.0f);
	const float AreaRatio = AreaM2 / ReferenceAreaM2;
	const float Scale = GetSizeScale();
	const FKiteModelTraits Traits = KiteGear::GetTraits(KiteModel);
	// Reference 12 m^2 loop kite: 3 kg, 3 kg of air to push, 4.2 m turning radius, lift
	// coefficient up to 1.1, induced drag factor 0.085.
	MassKg = 3.0f * AreaRatio * Traits.MassScale;
	AddedMassKg = 3.0f * AreaRatio * Scale;
	MinTurnRadiusCm = 420.0f * Scale * Traits.TurnRadiusScale;
	MaxLiftCoefficient = 1.1f * Traits.LiftScale;
	InducedDragFactor = 0.085f * Traits.InducedDragScale;
	if (KiteMesh)
	{
		KiteMesh->SetWorldScale3D(FVector(Scale));
	}
}

void UKiteComponent::SetKiteModel(EKiteModel InModel)
{
	KiteModel = KiteGear::KiteModelFromIndex(static_cast<int32>(InModel));
	SetKiteSize(AreaM2);
	if (KiteMesh)
	{
		if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, KiteGear::GetMeshPath(KiteModel)))
		{
			KiteMesh->SetStaticMesh(Mesh);
		}
	}
}

void UKiteComponent::SetChickenLoop(const FVector& InHookPosition, bool bInHookedIn)
{
	ChickenLoopHook = InHookPosition;
	bChickenLoopHooked = bInHookedIn;
}

UKiteComponent::FLineAttachPoints UKiteComponent::GetLineAttachPoints(const UStaticMesh* Mesh)
{
	// Where the first kite mesh had them: its wingtips' trailing corners and two points on the canopy.
	FLineAttachPoints Points{ FVector(-12.0f, -98.0f, -22.0f), FVector(-12.0f, 98.0f, -22.0f), FVector(-150.0f, -223.0f, -178.0f), FVector(-150.0f, 223.0f, -178.0f) };
	if (Mesh)
	{
		const TPair<const TCHAR*, FVector*> Sockets[] = {
			{ TEXT("LineFrontLeft"), &Points.FrontLeft }, { TEXT("LineFrontRight"), &Points.FrontRight },
			{ TEXT("LineBackLeft"), &Points.BackLeft }, { TEXT("LineBackRight"), &Points.BackRight } };
		for (const TPair<const TCHAR*, FVector*>& Socket : Sockets)
		{
			if (const UStaticMeshSocket* Found = Mesh->FindSocket(Socket.Key))
			{
				*Socket.Value = Found->RelativeLocation;
			}
		}
	}
	return Points;
}

void UKiteComponent::SetBarEnds(const FVector& LeftEnd, const FVector& RightEnd)
{
	BarLeftEnd = LeftEnd;
	BarRightEnd = RightEnd;
	bHasBarEnds = true;
}

FVector UKiteComponent::GetBarEndWorldPosition(bool bLeft) const
{
	if (bHasBarEnds)
	{
		return bLeft ? BarLeftEnd : BarRightEnd;
	}


	const FVector RiderPos = GetRiderPosition();
	FVector TowardsKite = (KiteWorldPosition - RiderPos).GetSafeNormal2D();
	if (TowardsKite.IsNearlyZero())
	{
		TowardsKite = GetDownwindDir();
	}
	const FVector BarRight = FVector::CrossProduct(FVector::UpVector, TowardsKite);
	return RiderPos + TowardsKite * 40.0f + FVector(0.0f, 0.0f, 100.0f) + BarRight * (bLeft ? -25.0f : 25.0f);
}

FVector UKiteComponent::GetWindAt(const FVector& Location) const
{
	if (WindComponent)
	{
		return WindComponent->GetWindAtTime(Location, SimTimeSeconds);
	}
	if (const AActor* Owner = GetOwner())
	{
		if (const UWindComponent* FoundWind = Owner->FindComponentByClass<UWindComponent>())
		{
			return FoundWind->GetWindAtTime(Location, SimTimeSeconds);
		}
	}
	return FVector::ZeroVector;
}

FVector UKiteComponent::GetRiderPosition() const
{
	return GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector;
}

FVector UKiteComponent::GetRiderVelocity() const
{
	return GetOwner() ? GetOwner()->GetVelocity() : FVector::ZeroVector;
}

FVector UKiteComponent::DirectionFromAngles(float InAzimuthDeg, float InElevationDeg) const
{
	// Not KiteWindMath::KitePositionInWindow: that clamps azimuth to the downwind half, and a kite
	// flown by a fast rider can sit further round than that.
	const FVector Downwind = GetDownwindDir();
	const FVector Horizontal = Downwind.RotateAngleAxis(InAzimuthDeg, FVector::UpVector);
	const float ElevationRad = FMath::DegreesToRadians(FMath::Clamp(InElevationDeg, 0.0f, 90.0f));
	return Horizontal * FMath::Cos(ElevationRad) + FVector::UpVector * FMath::Sin(ElevationRad);
}

void UKiteComponent::PlaceParked()
{
	const FVector RiderPos = GetRiderPosition();
	const FVector RiderVelocity = GetRiderVelocity();

	KiteDir = DirectionFromAngles(AzimuthDeg, ElevationDeg);
	KiteWorldPosition = RiderPos + KiteDir * LineLengthCm;
	KiteVelocity = RiderVelocity;
	PrevKiteWorldPosition = KiteWorldPosition;

	// A parked kite points its nose out of the window, into the wind blowing across the lines.
	const FVector WindFelt = GetWindAt(KiteWorldPosition) - RiderVelocity;
	const FVector CrossLineWind = WindFelt - FVector::DotProduct(WindFelt, KiteDir) * KiteDir;
	KiteHeading = TangentTowards(KiteDir, -CrossLineWind);

	AirspeedCmS = WindFelt.Size();
	TurnRateRadS = 0.0f;
	AppliedSteer = 0.0f;
	ResetSteerHistory(0.0f); // a kite put somewhere has been flown there with the bar centred
	TurnDeg = 0.0f;
	bLooping = false;
	LoopTracker.CancelRun(); // placed, not turned: whatever run was open is not a loop
	LastStepTurnDeg = 0.0f;
	CentredBarSeconds = 0.0f;
	bHasParkClock = false;
	bHasLowParkSide = false;
	FlickSecondsLeft = 0.0f; // a kite put somewhere is not being dipped
	UpdateTrimOffset();
	bPlacementPending = false;
	bCrashed = false;
	bLinesTaut = true;
	CrashedSeconds = 0.0f;
	RelaunchClimbSecondsLeft = 0.0f; // Relaunch starts the climb after placing the kite
}

void UKiteComponent::Crash()
{
	bCrashed = true;
	RelaunchClimbSecondsLeft = 0.0f;
	bLinesTaut = false;
	CrashedSeconds = 0.0f;
	AirspeedCmS = 0.0f;
	TurnDeg = 0.0f;
	LineTensionN = 0.0f;
	LineForce = FVector::ZeroVector;
	KiteVelocity = FVector::ZeroVector;
	KiteWorldPosition.Z = FMath::Min(KiteWorldPosition.Z, CrashHeightCm);
	UpdateAngles();
	KiteHeading = TangentTowards(KiteDir, FVector::UpVector);
	UE_LOG(LogKiteSurf, Log, TEXT("Kite down in the water at azimuth %.0f deg"), AzimuthDeg);
	OnKiteCrashed.Broadcast(KiteWorldPosition);
}

void UKiteComponent::Relaunch()
{
	// Back into the air on the side it lies, a little above the water and part way into the window
	// (enough air to hold the lines tight), nose out, then the climb (IsRelaunchClimbing) takes it up:
	// not wherever it came down, which may be deep in the power zone, nor right on the edge, where a
	// big kite in light wind has too little air to fly.
	UpdateAngles();
	const float Side = GetClockDeg() < 0.0f ? -1.0f : 1.0f;
	// The clock that puts it RelaunchElevationDeg up at RelaunchDepthDeg into the window: sin(elevation) = cos(clock) cos(depth).
	const float DepthRad = FMath::DegreesToRadians(FMath::Clamp(RelaunchDepthDeg, 0.0f, 60.0f));
	const float SinElevation = FMath::Sin(FMath::DegreesToRadians(FMath::Clamp(RelaunchElevationDeg, MinElevationDeg, 60.0f)));
	const float ClockDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(SinElevation / FMath::Cos(DepthRad), 0.0f, 1.0f)));
	SetWindowPosition(Side * ClockDeg, RelaunchDepthDeg);
	PlaceParked();
	RelaunchClimbSecondsLeft = RelaunchClimbMaxSeconds;
	UE_LOG(LogKiteSurf, Log, TEXT("Kite relaunched"));
	OnKiteRelaunched.Broadcast();
}

void UKiteComponent::UpdateAngles()
{
	const FVector Offset = KiteWorldPosition - GetRiderPosition();
	if (!Offset.IsNearlyZero())
	{
		KiteDir = Offset.GetSafeNormal();
	}
	const FVector Downwind = GetDownwindDir();
	const FVector Crosswind = FVector::CrossProduct(FVector::UpVector, Downwind);
	ElevationDeg = FMath::Clamp(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(KiteDir.Z, -1.0f, 1.0f))), 0.0f, 90.0f);
	AzimuthDeg = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(KiteDir, Crosswind), FVector::DotProduct(KiteDir, Downwind)));
}

void UKiteComponent::GetAeroCoefficients(float AlphaDeg, float& OutLift, float& OutDrag, float SteerAmount) const
{
	const float Alpha = FMath::UnwindDegrees(AlphaDeg);
	const float AlphaRad = FMath::DegreesToRadians(Alpha);

	// Attached flow: lift rises with the angle above the zero-lift angle (a cambered canopy lifts at
	// zero), rounding off to its maximum at the stall, and drags a little more for it. The stall on
	// the other side is as far below the zero-lift angle.
	const float EffectiveAlphaDeg = Alpha - ZeroLiftAngleDeg;
	const float LiftRangeDeg = FMath::Max(StallAngleDeg - ZeroLiftAngleDeg, 1.0f);
	const float AttachedLift = MaxLiftCoefficient * FMath::Sin(FMath::Clamp(EffectiveAlphaDeg / LiftRangeDeg, -1.0f, 1.0f) * UE_HALF_PI);
	// A canopy bent into a turn is draggier while the flow is attached (Fechner's steering drag);
	// a stalled plate drags the same however it is bent.
	const float SteeringDragScale = 1.0f + SteeringDragFactor * FMath::Clamp(FMath::Abs(SteerAmount), 0.0f, 1.0f);
	const float AttachedDrag = (ParasiteDragCoefficient + InducedDragFactor * FMath::Square(AttachedLift)) * SteeringDragScale;

	// Separated flow: the canopy is just a plate held across the air, pushed square-on to its
	// surface. Resolved along and across the flow that is less lift and much more drag.
	// A cambered canopy with a fat leading edge still pulls forward a little when stalled, so the
	// push is tilted towards the nose: that is what flies a stalled kite back out to the window edge.
	const float PlateNormalForce = 1.8f * FMath::Sin(AlphaRad);
	const float TiltedRad = AlphaRad - FMath::DegreesToRadians(StalledForwardTiltDeg);
	const float PlateLift = PlateNormalForce * FMath::Cos(TiltedRad);
	const float PlateDrag = ParasiteDragCoefficient + PlateNormalForce * FMath::Sin(TiltedRad);

	// The stall takes hold over a few degrees.
	const float StallBlendDeg = 5.0f;
	const float Separated = FMath::SmoothStep(LiftRangeDeg, LiftRangeDeg + StallBlendDeg, FMath::Abs(EffectiveAlphaDeg));
	OutLift = FMath::Lerp(AttachedLift, PlateLift, Separated);
	OutDrag = FMath::Lerp(AttachedDrag, PlateDrag, Separated);
}

float UKiteComponent::ComputeSteering(float DeltaTime, float Bar, const FVector& RiderVelocity, const FVector& Wind)
{
	if (bLeashed)
	{
		// The bar is gone: nobody flies the kite, and there is no assist to keep it off the water.
		bLooping = false;
		bHasParkClock = false;
		bLandingRedirect = false;
		bHasLowParkSide = false;
		bHasLastClock = false;
		return 0.0f;
	}

	// How fast the kite is going round the clock (deg/s), for the centred bar's return to 12.
	const float ClockNowDeg = GetClockDeg();
	const float MaxClockRateDegS = 400.0f; // a placed kite jumps; nothing flown goes round faster
	const float MaxLeadDeg = 45.0f;
	const float ClockRateDegS = bHasLastClock && DeltaTime > KINDA_SMALL_NUMBER
		? FMath::Clamp(FMath::FindDeltaAngleDegrees(LastClockDeg, ClockNowDeg) / DeltaTime, -MaxClockRateDegS, MaxClockRateDegS) : 0.0f;
	LastClockDeg = ClockNowDeg;
	bHasLastClock = true;

	const bool bSteering = FMath::Abs(Bar) >= CentredBarThreshold;
	if (!bRiderAirborne || bSteering)
	{
		bLandingApproach = false; // it is the centred bar's, in the air
	}

	// The bar held towards the side the kite is already on goes straight to the kite, which
	// turns it down and round: a loop. It stays that way until the bar is let go or reversed,
	// so the loop carries on through the rest of the window. Steering towards the other side
	// is a request to fly there, which the assist below carries out over the top.
	const float SteerSide = Bar >= 0.0f ? 1.0f : -1.0f;

	// In the air a full bar held for AirLoopHoldSeconds loops the kite its way wherever it is, and a
	// full bar the other way mid-loop starts a loop that way: S-loops and contra loops. A shorter tap
	// flies the kite across. A full bar already held as the rider leaves the water is the send, and
	// flies the kite across as before until it is eased or reversed.
	bool bAirFullBar = false;
	if (bRiderAirborne)
	{
		const bool bFullBar = FMath::Abs(Bar) >= AirLoopFullBarThreshold;
		if (!bSteeredAirborne)
		{
			AirHeldFullBarSide = bFullBar ? SteerSide : 0.0f;
			// The side the rider took off travelling to, across the true wind: where the hold flies the
			// kite forward to. In the air their speed across decays and the felt wind swings round, so
			// it is taken once, here.
			const float AcrossCmS = FVector::DotProduct(RiderVelocity, FVector::CrossProduct(FVector::UpVector, GetDownwindDir()));
			const float MinAcrossCmS = 100.0f; // slower than this there is no side to ride away to
			AirTravelSide = FMath::Abs(AcrossCmS) >= MinAcrossCmS ? FMath::Sign(AcrossCmS) : 0.0f;
		}
		else if (!bFullBar || SteerSide != AirHeldFullBarSide)
		{
			AirHeldFullBarSide = 0.0f;
		}
		const bool bTowardsLoop = bFullBar && SteerSide != AirHeldFullBarSide;
		if (bTowardsLoop && SteerSide == AirFullBarSide)
		{
			AirFullBarSeconds += DeltaTime;
		}
		else
		{
			AirFullBarSide = bTowardsLoop ? SteerSide : 0.0f;
			AirFullBarSeconds = bTowardsLoop ? DeltaTime : 0.0f;
		}
		bAirFullBar = bTowardsLoop && AirFullBarSeconds >= AirLoopHoldSeconds - KINDA_SMALL_NUMBER;
	}
	else
	{
		AirFullBarSide = 0.0f;
		AirFullBarSeconds = 0.0f;
	}
	bSteeredAirborne = bRiderAirborne;

	if (!bSteering || (bLooping && SteerSide != LoopSide))
	{
		bLooping = false;
	}
	// The clock rule loops the kite on the water and in the air, except with the beginner's hands on
	// the water and while a relaunched kite climbs the edge (bNoWaterLoopAssist, IsRelaunchClimbing).
	// On the water it takes a firm bar: a part bar towards the kite's side lowers the kite down its
	// edge, where the floor rule holds it, so a small tilt held near the water does not dive it in.
	const bool bClimbing = IsRelaunchClimbing();
	const bool bFirmBar = bRiderAirborne || FMath::Abs(Bar) >= WaterLoopFullBarThreshold - KINDA_SMALL_NUMBER;
	const bool bClockLoops = !bClimbing && bFirmBar && (bRiderAirborne || !bNoWaterLoopAssist);
	if (bSteering && !bLooping && (bLoopHeld || bAirFullBar || (bClockLoops && GetClockDeg() * SteerSide >= LoopClockDeg)))
	{
		bLooping = true;
		LoopSide = SteerSide;
		LoopStartElevationDeg = GetElevationDeg();
		// A loop thrown in the air with less than a turn's time left in the fall is flown fast enough to
		// come round before the water (AirLoopRoundBeforeWaterSeconds). It is decided here, once: a
		// loop that hurried more as the rider sank would spin in place, pull less and sink them faster.
		AirLoopRoundRateRadS = 0.0f;
		if (bRiderAirborne && AirLoopRoundBeforeWaterSeconds > 0.0f && RiderHeightAboveWaterCm >= 0.0f)
		{
			const float FallCmS2 = FMath::Max(AirHangGravityFactor, 0.05f) * GravityMS2 * CmPerM;
			const float UpCmS = static_cast<float>(RiderVelocity.Z);
			const float SecondsToWater = (UpCmS + FMath::Sqrt(FMath::Square(UpCmS) + 2.0f * FallCmS2 * RiderHeightAboveWaterCm)) / FallCmS2;
			AirLoopRoundRateRadS = 2.0f * UE_PI / FMath::Max(SecondsToWater - AirLoopRoundBeforeWaterSeconds, 0.05f);
		}
	}
	if (bLooping)
	{
		CentredBarSeconds = 0.0f;
		bHasParkClock = false;
		bLandingRedirect = false;
		bHasLowParkSide = false;
		bHeldOverheadAirborne = false;
		return Bar;
	}

	CentredBarSeconds += DeltaTime;
	if (CentredBarSeconds >= TurnResetSeconds)
	{
		TurnDeg = 0.0f;
	}

	// Otherwise an assist flies the kite towards a heading. "Out" is into the wind blowing across the
	// lines, as the rider feels it: the true wind less their horizontal velocity. In the air the
	// rider's climb and fall are as fast as the wind; counting them would swing the assist's idea of
	// "out" with every jump and flip its command from side to side. (The kite's own aerodynamics keep
	// the full airflow, and the floor rule below keeps the real vertical speeds.)
	const FVector WindFelt = Wind - FVector(RiderVelocity.X, RiderVelocity.Y, 0.0f);
	const FVector CrossLineWind = WindFelt - FVector::DotProduct(WindFelt, KiteDir) * KiteDir;
	const float MinCrossWindCmS = 50.0f; // too little cross wind to say which way is out
	if (CrossLineWind.SizeSquared() < FMath::Square(MinCrossWindCmS))
	{
		return 0.0f;
	}
	const FVector Outward = TangentTowards(KiteDir, -CrossLineWind);

	// Unhooked and falling from high: the low park gives way to the airborne hold (LowParkHighFallSinkMS),
	// for the rest of the flight, so the fall is held up and landed on the approach like a hooked-in jump.
	if (!bRiderAirborne || !bLowParkAssist)
	{
		bLowParkHighFall = false;
	}
	else if (!bLowParkHighFall && LowParkHighFallSinkMS > 0.0f && RiderHeightAboveWaterCm >= 0.0f && RiderVelocity.Z <= 0.0f)
	{
		const float FallCmS2 = FMath::Max(AirHangGravityFactor, 0.05f) * GravityMS2 * CmPerM;
		const float SinkCmS = FMath::Sqrt(FMath::Square(RiderVelocity.Z) + 2.0f * FallCmS2 * RiderHeightAboveWaterCm);
		bLowParkHighFall = SinkCmS >= LowParkHighFallSinkMS * CmPerM;
	}

	float OffsetDeg = 0.0f;
	bool bAirHoldHeading = false;
	FVector AirHoldHeading = FVector::ZeroVector;
	if (bSteering)
	{
		// Bar over: travel round the window that way.
		OffsetDeg = Bar * TravelHeadingDeg;
		bHasParkClock = false;
		bLandingRedirect = false;
		bHeldOverheadAirborne = false;
		bHasLowParkSide = false;
	}
	else if (bClimbing)
	{
		// Bar centred after a relaunch: up the window edge towards 12, whatever the park assist says,
		// so the kite comes up to where it can be flown rather than being held where it came up.
		bHasParkClock = false;
		bLandingRedirect = false;
		const float ZenithClockDeg = 0.0f;
		const float DriftDeg = FMath::FindDeltaAngleDegrees(GetClockDeg(), ZenithClockDeg);
		const float ClimbMaxHeadingDeg = 60.0f; // nose well up the edge, as a rider climbs a relaunched kite
		OffsetDeg = FMath::Clamp(ZenithDriftGain * DriftDeg, -ClimbMaxHeadingDeg, ClimbMaxHeadingDeg);
	}
	else if (bLowParkAssist && !bLowParkHighFall)
	{
		// Bar centred, unhooked: park the kite low at the window edge, on the water and in the air,
		// ahead of the airborne overhead hold, so an unhooked pop stays near ballistic and the kite
		// pulls the hands rather than up (docs/tricks/T3.md 1.3). The elevation is turned into a clock
		// position with sin(elevation) = cos(clock) cos(depth), the geometry of SetWindowPosition.
		bHasParkClock = false;
		bLandingRedirect = false;
		if (!bHasLowParkSide)
		{
			const float SideFromClock = FMath::Sign(ClockNowDeg);
			LowParkActiveSide = SideFromClock != 0.0f ? SideFromClock : (LowParkSide < 0.0f ? -1.0f : 1.0f);
			bHasLowParkSide = true;
		}
		const float DepthRad = FMath::DegreesToRadians(GetWindowDepthDeg());
		const float SinElevation = FMath::Sin(FMath::DegreesToRadians(LowParkElevationDeg));
		float TargetClockDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(SinElevation / FMath::Max(FMath::Cos(DepthRad), KINDA_SMALL_NUMBER), -1.0f, 1.0f)));
		if (FlickSecondsLeft > 0.0f)
		{
			// The flick dips the kite: aim further round towards the horizon for a moment.
			TargetClockDeg = FMath::Min(TargetClockDeg + FlickClockDeg, 90.0f);
		}
		const float DriftDeg = FMath::FindDeltaAngleDegrees(ClockNowDeg, LowParkActiveSide * TargetClockDeg);
		OffsetDeg = FMath::Clamp(ParkHoldGain * DriftDeg, -ParkHoldMaxDeg, ParkHoldMaxDeg);
	}
	else if (bRiderAirborne && AirborneZenithGain > 0.0f)
	{
		// Bar centred with the rider in the air: fly the kite to 12 over them and keep it there, as a
		// rider's hands do through a jump. Overhead its pull is nearly straight up, holding them up.
		bHeldOverheadAirborne = true;
		bHasParkClock = false;
		bLandingRedirect = false;
		// The landing approach: close to the water, the hold flies the kite on forward and down to the
		// riding clock. The time is a fall from here under AirHangGravityFactor of gravity, the rest
		// being what the kite carries.
		if (!bLandingApproach && LandingApproachSeconds > 0.0f && LandingParkClockDeg > 0.0f && RiderHeightAboveWaterCm >= 0.0f && AirTravelSide != 0.0f)
		{
			const float FallCmS2 = FMath::Max(AirHangGravityFactor, 0.05f) * GravityMS2 * CmPerM;
			const float UpCmS = RiderVelocity.Z;
			const float SecondsToWater = (UpCmS + FMath::Sqrt(FMath::Square(UpCmS) + 2.0f * FallCmS2 * RiderHeightAboveWaterCm)) / FallCmS2;
			bLandingApproach = SecondsToWater <= LandingApproachSeconds;
		}
		if (AirTravelSide != 0.0f && (bLandingApproach || AirHoldForwardDeg > 0.0f))
		{
			// A point of the sky in the true wind's frame: this far from straight up towards the side
			// of travel. The nose is flown at it, and into the wind once the kite is nearly there.
			// In a storm the approach is a flare: its point slides back over the rider's head (LandingApproachFullWindKnots).
			// The true wind at the kite, not this step's: a loop's wind has the rider's drift added to it.
			const float WindKnots = static_cast<float>(GetWindAt(KiteWorldPosition).Size()) / KiteUnits::CmPerKnot;
			const float Flare = FMath::Clamp((WindKnots - LandingApproachFullWindKnots) / FMath::Max(LandingApproachStormWindKnots - LandingApproachFullWindKnots, 0.1f), 0.0f, 1.0f);
			const float FromZenithRad = FMath::DegreesToRadians(bLandingApproach ? FMath::Lerp(LandingParkClockDeg, LandingApproachStormClockDeg, Flare) : AirHoldForwardDeg);
			const FVector Travel = AirTravelSide * FVector::CrossProduct(FVector::UpVector, GetDownwindDir());
			// Drifting downwind, the point leans upwind: the kite goes over the rider's head and holds
			// them back, where a kite left downwind of them tows them up to the wind's own speed.
			const float DriftMS = FMath::Max(FVector::DotProduct(RiderVelocity, GetDownwindDir()), 0.0f) / CmPerM;
			const float UpwindRad = FMath::DegreesToRadians(bLandingApproach ? 0.0f : FMath::Min(AirDriftBrakeDegPerMS * DriftMS, AirDriftBrakeMaxDeg));
			// The approach's point is inside the window, downwind of the line across it: a kite brought
			// down at the very edge is left upwind of it when the fall stops feeding it, and its lines
			// go slack as the board touches.
			const float InRad = FMath::DegreesToRadians(bLandingApproach ? (1.0f - Flare) * LandingApproachDepthDeg : 0.0f);
			const FVector Ahead = Travel * FMath::Cos(InRad) + GetDownwindDir() * FMath::Sin(InRad);
			const FVector Target = (FVector::UpVector * FMath::Cos(FromZenithRad) + Ahead * FMath::Sin(FromZenithRad) - GetDownwindDir() * FMath::Tan(UpwindRad)).GetSafeNormal();
			const float AwayDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Target, KiteDir), -1.0f, 1.0f)));
			const float Weight = FMath::Clamp(AwayDeg / FMath::Max(AirHoldCaptureDeg, 1.0f), 0.0f, 1.0f);
			// "Into the wind" here is the true wind's, turned towards the side of travel: under a
			// falling rider the kite glides the way its nose points and tows them along, so the nose is
			// kept forward and upwind. Into the felt wind, a rider drifting downwind as fast as the wind
			// has the kite glide downwind and tow them faster still.
			const float GlideRad = FMath::DegreesToRadians(AirGlideUpwindDeg);
			const FVector Glide = TangentTowards(KiteDir, Travel * FMath::Cos(GlideRad) - GetDownwindDir() * FMath::Sin(GlideRad));
			AirHoldHeading = (Glide * (1.0f - Weight) + TangentTowards(KiteDir, Target) * Weight).GetSafeNormal();
			bAirHoldHeading = !AirHoldHeading.IsNearlyZero();
		}
		if (!bAirHoldHeading)
		{
			const float ZenithClockDeg = 0.0f;
			const float DriftDeg = FMath::FindDeltaAngleDegrees(GetClockDeg(), ZenithClockDeg);
			OffsetDeg = FMath::Clamp(AirborneZenithGain * DriftDeg, -AirborneZenithMaxHeadingDeg, AirborneZenithMaxHeadingDeg);
		}
	}
	else if (bParkHoldAssist)
	{
		// Bar centred, hold assist: stay at this clock position. Gravity and gusts push the kite
		// along the window edge, so the assist leans the nose against the drift, as a rider's hands would.
		if (!bHasParkClock)
		{
			ParkClockDeg = GetClockDeg();
			bHasParkClock = true;
			// Landing with the bar still centred: the airborne hold has left the kite overhead, where it
			// lifts and does not pull. Hands bring it back down in front to ride away, so the hold is
			// taken at the riding clock on the side the board is travelling rather than at 12.
			const FVector AxisRight = FVector::CrossProduct(FVector::UpVector, GetWindowAxis());
			const float AcrossCmS = FVector::DotProduct(RiderVelocity, AxisRight);
			const float MinAcrossCmS = 100.0f; // slower than this there is no side to ride away to
			// The side the rider took off towards, if they had one and the approach flew to it: a long
			// flight under the kite leaves little speed across to tell it by.
			const float LandedTravelSide = LandingApproachSeconds > 0.0f ? AirTravelSide : 0.0f;
			if (bHeldOverheadAirborne && LandingParkClockDeg > 0.0f && (LandedTravelSide != 0.0f || FMath::Abs(AcrossCmS) >= MinAcrossCmS))
			{
				const float Side = LandedTravelSide != 0.0f ? LandedTravelSide : (AcrossCmS > 0.0f ? 1.0f : -1.0f);
				if (ParkClockDeg * Side < LandingParkClockDeg)
				{
					ParkClockDeg = Side * LandingParkClockDeg;
					bLandingRedirect = true;
				}
			}
		}
		bHeldOverheadAirborne = false;
		const float DriftDeg = FMath::FindDeltaAngleDegrees(GetClockDeg(), ParkClockDeg);
		// Coming down from overhead is a redirect, flown as firmly as a bar held over, until the kite
		// is nearly there; after that it is the ordinary gentle hold.
		const float RedirectDoneDeg = 10.0f;
		bLandingRedirect = bLandingRedirect && FMath::Abs(DriftDeg) > RedirectDoneDeg;
		const float MaxHeadingDeg = bLandingRedirect ? FMath::Max(LandingRedirectHeadingDeg, ParkHoldMaxDeg) : ParkHoldMaxDeg;
		OffsetDeg = FMath::Clamp(ParkHoldGain * DriftDeg, -MaxHeadingDeg, MaxHeadingDeg);
	}
	else
	{
		// Bar centred: the kite drifts up the window edge to the zenith and sits there. A kite in
		// the window has a lift component along the sphere towards 12 that gravity only opposes
		// near the horizon; the nose leans that way, so it climbs rather than hangs where it is.
		bHasParkClock = false;
		bLandingRedirect = false;
		bHeldOverheadAirborne = false;
		// It leads the kite by ZenithReturnLeadSeconds of its own travel round the clock, so one that
		// comes up fast out of a loop has its nose eased off before 12 and is caught there, not past it.
		const float ZenithClockDeg = 0.0f;
		const float LeadClockDeg = ClockNowDeg + FMath::Clamp(ClockRateDegS * ZenithReturnLeadSeconds, -MaxLeadDeg, MaxLeadDeg);
		const float DriftDeg = FMath::FindDeltaAngleDegrees(LeadClockDeg, ZenithClockDeg);
		OffsetDeg = FMath::Clamp(ZenithDriftGain * DriftDeg, -ZenithDriftMaxHeadingDeg, ZenithDriftMaxHeadingDeg);
	}

	const float OffsetRad = FMath::DegreesToRadians(OffsetDeg);
	FVector TargetHeading = Outward * FMath::Cos(OffsetRad) + FVector::CrossProduct(Outward, KiteDir) * FMath::Sin(OffsetRad);
	if (bAirHoldHeading)
	{
		TargetHeading = AirHoldHeading;
	}

	// The assist keeps the kite off the water. It looks a moment ahead, because a kite coming
	// down the window at speed needs room to pull out: below the minimum elevation, or about to
	// be, it turns the nose up.
	const float FloorHeightCm = GetRiderPosition().Z + LineLengthCm * FMath::Sin(FMath::DegreesToRadians(MinElevationDeg));
	const float LookAheadSeconds = 1.5f;
	const float HeightSoonCm = KiteWorldPosition.Z + FMath::Min(KiteVelocity.Z - RiderVelocity.Z, 0.0f) * LookAheadSeconds;
	if (KiteWorldPosition.Z < FloorHeightCm || HeightSoonCm < FloorHeightCm)
	{
		TargetHeading = TangentTowards(KiteDir, FVector::UpVector);
	}

	const float ErrorRad = SignedAngleRightRad(KiteHeading, TargetHeading, KiteDir);
	return FMath::Clamp(SteerAssistGain * ErrorRad, -1.0f, 1.0f);
}

float UKiteComponent::StepFlight(float StepSeconds, float SteerInput, const FVector& RiderPos, const FVector& RiderVelocity, const FVector& Wind)
{
	// Everything in here is SI: metres, m/s, newtons. Engine units are converted at the edges.
	const float LineLengthM = LineLengthCm / CmPerM;
	const float InertiaKg = FMath::Max(MassKg + AddedMassKg, 0.1f);

	FVector Offset = KiteWorldPosition - RiderPos;
	const float DistanceCm = Offset.Size();
	const FVector Dir = DistanceCm > KINDA_SMALL_NUMBER ? Offset / DistanceCm : FVector::UpVector;
	LastStepTurnDeg = 0.0f;

	const FVector Airflow = (Wind - KiteVelocity) / CmPerM; // air moving past the kite
	const float FlowSpeed = Airflow.Size();
	// The flying canopy is arched: the air acts on its projected area. Collapsed, it is a sheet of
	// its full area (SlackDragCoefficient is on that).
	const float HalfRhoArea = 0.5f * AirDensityKgM3 * GetProjectedAreaM2();
	const float HalfRhoFlatArea = 0.5f * AirDensityKgM3 * AreaM2;
	const FVector Weight(0.0f, 0.0f, -GravityMS2 * MassKg);

	// Held by tight lines, the canopy faces the rider: its normal is along the lines, its nose
	// along KiteHeading, its span across both.
	const FVector Nose = TangentTowards(Dir, KiteHeading);
	const FVector Span = FVector::CrossProduct(Dir, Nose);
	const float ChordFlow = -FVector::DotProduct(Airflow, Nose);   // from nose to tail
	const float NormalFlow = FVector::DotProduct(Airflow, Dir);    // into the underside
	const float SpanFlow = FVector::DotProduct(Airflow, Span);     // sideways
	const float PlaneFlowSpeed = FMath::Sqrt(FMath::Square(ChordFlow) + FMath::Square(NormalFlow));

	// The bar sets the trim; the leash or a flick offsets it (GetTrimOffsetDeg).
	const float BarTrimDeg = FMath::Lerp(TrimSheetedOutDeg, TrimSheetedInDeg, FMath::Clamp(Sheet, 0.0f, 1.0f)) + TrimOffsetDeg;
	const float FlowAngleDeg = PlaneFlowSpeed > 0.05f ? FMath::RadiansToDegrees(FMath::Atan2(NormalFlow, ChordFlow)) : 0.0f;
	// The stall guard in the air, and for StallGuardAfterLandingSeconds after it
	// (AirStallGuardMarginDeg): hooked in, the hands ease the bar as the canopy nears the stall
	// (unhooked, with the low park on, the trim is the stopper's). They cannot ease it further than
	// right out.
	float TrimDeg = BarTrimDeg;
	if ((bRiderAirborne || SecondsSinceRiderAirborne < StallGuardAfterLandingSeconds) && !bLowParkAssist && !bLeashed && AirStallGuardMarginDeg >= 0.0f)
	{
		const float MostAlphaDeg = StallAngleDeg - AirStallGuardMarginDeg;
		const float MostTrimDeg = MostAlphaDeg - FlowAngleDeg;
		TrimDeg = FMath::Min(BarTrimDeg, FMath::Max(MostTrimDeg, FMath::Min(TrimSheetedOutDeg + TrimOffsetDeg, BarTrimDeg)));
	}
	const float AlphaDeg = PlaneFlowSpeed > 0.05f ? FlowAngleDeg + TrimDeg : 0.0f;

	float LiftCoefficient = 0.0f;
	float DragCoefficient = 0.0f;
	GetAeroCoefficients(AlphaDeg, LiftCoefficient, DragCoefficient, SteerInput);

	// Lift acts at right angles to the flow in the plane of the nose and the lines; drag along the
	// flow; the side force along the span, against the kite sliding sideways.
	const FVector LiftDir = PlaneFlowSpeed > 0.05f ? (NormalFlow * Nose + ChordFlow * Dir) / PlaneFlowSpeed : Dir;
	const FVector LiftForce = HalfRhoArea * LiftCoefficient * FMath::Square(PlaneFlowSpeed) * LiftDir;
	const FVector DragForce = HalfRhoArea * DragCoefficient * FlowSpeed * Airflow;
	const FVector SideForce = HalfRhoArea * SideForceCoefficient * SpanFlow * FlowSpeed * Span;
	const FVector FlyingForce = LiftForce + DragForce + SideForce;

	LastStepDebug.TrueWindCmS = Wind;
	LastStepDebug.ApparentWindCmS = Airflow * CmPerM;
	LastStepDebug.LiftN = LiftForce;
	LastStepDebug.DragN = DragForce;
	LastStepDebug.SideN = SideForce;
	LastStepDebug.AlphaDeg = AlphaDeg;
	LastStepDebug.LiftCoefficient = LiftCoefficient;
	LastStepDebug.DragCoefficient = DragCoefficient;

	// The lines hold the kite on its arc only if that takes a pull: enough to balance what pushes
	// it away from the rider and to bend its path round the rider.
	const FVector RelativeVelocity = (KiteVelocity - RiderVelocity) / CmPerM;
	const float RadialSpeed = FVector::DotProduct(RelativeVelocity, Dir);
	const float TangentialSpeedSquared = FMath::Max(RelativeVelocity.SizeSquared() - FMath::Square(RadialSpeed), 0.0f);
	const float TensionNeeded = FVector::DotProduct(FlyingForce + Weight, Dir) + InertiaKg * TangentialSpeedSquared / LineLengthM;
	const bool bAtLineLength = DistanceCm >= LineLengthCm - TautSlackCm;
	const bool bTaut = bAtLineLength && TensionNeeded > 0.0f;

	// The catch (AirLoopMaxFeltDriftShare): a loop in the air is flown on through slack lines.
	const bool bLoopTurnsSlack = bRiderAirborne && bLooping && AirLoopMaxFeltDriftShare > 0.0f;

	FVector Force;
	float Tension = 0.0f;
	if (bTaut)
	{
		Tension = TensionNeeded;
		Force = FlyingForce + Weight - Tension * Dir;
		AirspeedCmS = PlaneFlowSpeed * CmPerM;
		AngleOfAttackDeg = AlphaDeg;
	}
	else
	{
		// Slack lines. With a little slack the canopy keeps its shape and keeps flying, which is
		// what takes the slack back up: a rider who pops towards the kite does not drop it. With
		// a lot of slack nothing holds it to the wind and it is a sheet in the air: drag and weight.
		// A loop thrown in the air keeps its shape through the slack and keeps turning (the catch).
		const float Collapse = bLoopTurnsSlack ? 0.0f : FMath::Clamp((LineLengthCm - TautSlackCm - DistanceCm) / FMath::Max(SlackCollapseCm, 1.0f), 0.0f, 1.0f);
		const FVector SheetForce = HalfRhoFlatArea * SlackDragCoefficient * FlowSpeed * Airflow;
		Force = FMath::Lerp(FlyingForce, SheetForce, Collapse) + Weight;
		LastStepDebug.LiftN = LiftForce * (1.0f - Collapse);
		LastStepDebug.SideN = SideForce * (1.0f - Collapse);
		LastStepDebug.DragN = FMath::Lerp(DragForce, SheetForce, Collapse);
		AirspeedCmS = PlaneFlowSpeed * CmPerM;
		AngleOfAttackDeg = AlphaDeg;

		// A loose canopy is still hanging from its bridle: the rider keeps its nose towards the
		// edge of the window, so when the lines come tight it flies out of the window rather than
		// diving into the water. A loop in the air carries on round instead (below).
		if (!bLoopTurnsSlack)
		{
			TurnRateRadS = 0.0f;
			if (StepSeconds > 0.0f)
			{
				const FVector WindFelt = (Wind - RiderVelocity) / CmPerM;
				const FVector CrossLineWind = WindFelt - FVector::DotProduct(WindFelt, Dir) * Dir;
				const FVector OutOfWindow = CrossLineWind.SizeSquared() > 0.25f ? TangentTowards(Dir, -CrossLineWind) : TangentTowards(Dir, FVector::UpVector);
				KiteHeading = TangentTowards(Dir, FMath::Lerp(Nose, OutOfWindow, FMath::Clamp(4.0f * StepSeconds, 0.0f, 1.0f)));
			}
		}
	}
	bLinesTaut = bTaut;
	LastStepDebug.TensionN = Tension;
	LastStepDebug.bTaut = bTaut;

	if (StepSeconds <= 0.0f)
	{
		return Tension;
	}

	// Heading: the bar turns the nose in proportion to the air flowing over the kite, so the turn
	// has the same radius at any speed above MinSteeringFlowMS, and a kite depowered past the bar's
	// middle turns more slowly (GetSteeringTurnRateScale). The nose also swings to face the flow, and gravity drops it towards the water when the kite is slow and flying
	// across the window (Fechner's turn-rate law, docs/physics/research.md 1.4).
	if (bTaut || bLoopTurnsSlack)
	{
		const FVector Right = FVector::CrossProduct(Nose, Dir);
		const float PowerTurnScale = GetSteeringTurnRateScale();
		// A slow kite still answers a bar that turns its nose down, where it can dive for airspeed:
		// below MinSteeringFlowMS that turn is as quick as at it. Turning the nose up takes the
		// airspeed the kite has, as before: a stalled kite turned up the window sinks into the water.
		const FVector DownTangent = -FVector::UpVector + FVector::DotProduct(FVector::UpVector, Dir) * Dir;
		const bool bTurnsNoseDown = SteerInput * FVector::DotProduct(DownTangent, Right) > 0.0f;
		// A loop with the rider in the air turns at least as fast as in AirLoopMinSteeringFlowMS of
		// air, nose up or down: the rider is drifting with the wind and there is little left over the
		// canopy, and a loop that takes longer than the jump has left ends in the water.
		const float SteeringFlow = FMath::Max(FMath::Max(ChordFlow, bTurnsNoseDown ? FMath::Max(MinSteeringFlowMS, 0.0f) : 0.0f), bRiderAirborne && bLooping ? AirLoopMinSteeringFlowMS : 0.0f);
		float SteerRate = SteerInput * PowerTurnScale * SteeringFlow * CmPerM / FMath::Max(MinTurnRadiusCm, 1.0f);
		if (bLooping && !FMath::IsNearlyZero(SteerInput))
		{
			const float BarRate = FMath::Abs(SteerRate);
			float LoopRate = BarRate;
			// The pull-out (LoopPullOutClearanceCm): with the nose down the kite drops its speed over
			// the turn rate, times 1 + the cosine of how far the nose is from straight down's far side
			// (a whole diameter from level, a radius from straight down), before it is level again.
			if (LoopPullOutClearanceCm > 0.0f && Nose.Z < 0.0f && LoopStartElevationDeg >= LoopPullOutMinElevationDeg)
			{
				const float SpeedCmS = static_cast<float>((KiteVelocity - RiderVelocity).Size());
				const float Level = FMath::Sqrt(FMath::Max(1.0f - FMath::Square(static_cast<float>(Nose.Z)), 0.0f)) * (bTurnsNoseDown ? 1.0f : -1.0f);
				const float RoomCm = FMath::Max(static_cast<float>(KiteWorldPosition.Z) - CrashHeightCm - LoopPullOutClearanceCm, 1.0f);
				LoopRate = FMath::Max(LoopRate, FMath::Min(SpeedCmS * (1.0f + Level) / RoomCm, FMath::Max(LoopPullOutMaxHurry, 1.0f) * BarRate));
			}
			// Round before the water (AirLoopRoundBeforeWaterSeconds): the rate the loop was thrown at.
			if (bRiderAirborne && AirLoopRoundRateRadS > 0.0f)
			{
				const float FloorRate = PowerTurnScale * FMath::Max(AirLoopMinSteeringFlowMS, 0.0f) * CmPerM / FMath::Max(MinTurnRadiusCm, 1.0f);
				LoopRate = FMath::Max(LoopRate, FMath::Min(AirLoopRoundRateRadS, FMath::Max(AirLoopMaxHurry, 1.0f) * FloorRate));
			}
			SteerRate = FMath::Sign(SteerInput) * LoopRate;
		}
		const float WeathercockRate = WeathercockGain * SpanFlow;
		const float MinSpeedForGravityTurn = 3.0f;
		const float GravityTurn = GravityTurnRadMPerS2 * FMath::Sqrt(ReferenceAreaM2 / FMath::Max(AreaM2, 1.0f));
		const float GravityRate = GravityTurn * FVector::DotProduct(DownTangent, Right) / FMath::Max(PlaneFlowSpeed, MinSpeedForGravityTurn);

		// The kite has some inertia in yaw: it winds into a turn rather than snapping round.
		TurnRateRadS = FMath::FInterpTo(TurnRateRadS, SteerRate + WeathercockRate + GravityRate, StepSeconds, TurnResponse);
		const float TurnRad = TurnRateRadS * StepSeconds;
		KiteHeading = Nose * FMath::Cos(TurnRad) + Right * FMath::Sin(TurnRad);
		LastStepTurnDeg = FMath::RadiansToDegrees(TurnRad);
		if (bLooping)
		{
			TurnDeg += FMath::RadiansToDegrees(TurnRad);
		}
	}

	// Integrate, then let the lines catch the kite at their full length.
	KiteVelocity += Force / InertiaKg * StepSeconds * CmPerM;
	KiteWorldPosition += KiteVelocity * StepSeconds;

	Offset = KiteWorldPosition - RiderPos;
	const float NewDistanceCm = Offset.Size();
	if (bTaut && NewDistanceCm > KINDA_SMALL_NUMBER)
	{
		// Tight lines are a rod: the kite stays at line length and moves round the rider, not
		// towards or away from them.
		const FVector NewDir = Offset / NewDistanceCm;
		KiteWorldPosition = RiderPos + NewDir * LineLengthCm;
		KiteVelocity -= FVector::DotProduct(KiteVelocity - RiderVelocity, NewDir) * NewDir;
		KiteDir = NewDir;
	}
	else if (NewDistanceCm > LineLengthCm)
	{
		// Slack lines snatch tight when the kite reaches their full length.
		const FVector NewDir = Offset / NewDistanceCm;
		KiteWorldPosition = RiderPos + NewDir * LineLengthCm;
		const float OutwardSpeed = FVector::DotProduct(KiteVelocity - RiderVelocity, NewDir);
		if (OutwardSpeed > 0.0f)
		{
			KiteVelocity -= OutwardSpeed * NewDir;
		}
		KiteDir = NewDir;
	}
	else if (NewDistanceCm > KINDA_SMALL_NUMBER)
	{
		KiteDir = Offset / NewDistanceCm;
	}
	KiteHeading = TangentTowards(KiteDir, KiteHeading);

	return Tension;
}

float UKiteComponent::GetSteeringDeadTimeSeconds() const
{
	return FMath::Max(SteeringDeadTimeSeconds + DepoweredDeadTimeExtraSeconds * FMath::Pow(GetSteeringDepower(), FMath::Max(DepoweredDeadTimeExponent, KINDA_SMALL_NUMBER)), 0.0f);
}

float UKiteComponent::GetSteeringDepower() const
{
	// 0 from the bar's middle in, 1 with the bar right out: resting the bar costs no steering.
	const float FullSheet = FMath::Clamp(FullSteeringSheet, KINDA_SMALL_NUMBER, 1.0f);
	return FMath::Clamp((FullSheet - FMath::Clamp(Sheet, 0.0f, 1.0f)) / FullSheet, 0.0f, 1.0f);
}

float UKiteComponent::GetSteeringTurnRateScale() const
{
	return FMath::Lerp(1.0f, FMath::Clamp(DepoweredTurnRateFactor, 0.0f, 1.0f), GetSteeringDepower());
}

void UKiteComponent::ResetSteerHistory(float InSteer)
{
	SteerHistoryStart = 0;
	SteerHistoryNum = 0;
	BarReadSeconds = -UE_BIG_NUMBER;
	RecordSteer(SimTimeSeconds, InSteer);
}

void UKiteComponent::RecordSteer(float TimeSeconds, float InSteer)
{
	if (SteerHistoryNum > 0)
	{
		FSteerSample& Newest = SteerHistory[(SteerHistoryStart + SteerHistoryNum - 1) % SteerHistory.Num()];
		if (TimeSeconds <= Newest.TimeSeconds)
		{
			Newest.Steer = InSteer; // the same instant (a zero-length step): the latest bar wins
			return;
		}
	}

	// No read reaches further back than the longest dead time, the one with the bar right out:
	// keep the newest sample at or before that and forget the rest.
	const float LongestDeadTimeSeconds = FMath::Max(SteeringDeadTimeSeconds, 0.0f) + FMath::Max(DepoweredDeadTimeExtraSeconds, 0.0f);
	const float OldestNeededSeconds = TimeSeconds - LongestDeadTimeSeconds;
	while (SteerHistoryNum >= 2 && GetSteerSample(1).TimeSeconds <= OldestNeededSeconds)
	{
		SteerHistoryStart = (SteerHistoryStart + 1) % SteerHistory.Num();
		--SteerHistoryNum;
	}

	if (SteerHistoryNum == SteerHistory.Num())
	{
		TArray<FSteerSample> Grown;
		Grown.SetNum(FMath::Max(2 * SteerHistory.Num(), MinSteerHistorySamples));
		for (int32 Index = 0; Index < SteerHistoryNum; ++Index)
		{
			Grown[Index] = GetSteerSample(Index);
		}
		SteerHistory = MoveTemp(Grown);
		SteerHistoryStart = 0;
	}
	FSteerSample& Added = SteerHistory[(SteerHistoryStart + SteerHistoryNum) % SteerHistory.Num()];
	Added.TimeSeconds = TimeSeconds;
	Added.Steer = InSteer;
	++SteerHistoryNum;
}

float UKiteComponent::GetRecordedSteer(float TimeSeconds) const
{
	if (SteerHistoryNum == 0)
	{
		return 0.0f;
	}
	const FSteerSample& Oldest = GetSteerSample(0);
	if (TimeSeconds <= Oldest.TimeSeconds)
	{
		return Oldest.Steer;
	}
	const FSteerSample& Newest = GetSteerSample(SteerHistoryNum - 1);
	if (TimeSeconds >= Newest.TimeSeconds)
	{
		return Newest.Steer;
	}

	// The last sample at or before the time, and the one after it.
	int32 Before = 0;
	int32 After = SteerHistoryNum - 1;
	while (After - Before > 1)
	{
		const int32 Mid = (Before + After) / 2;
		if (GetSteerSample(Mid).TimeSeconds <= TimeSeconds)
		{
			Before = Mid;
		}
		else
		{
			After = Mid;
		}
	}
	const FSteerSample& From = GetSteerSample(Before);
	const FSteerSample& To = GetSteerSample(After);
	const float SpanSeconds = To.TimeSeconds - From.TimeSeconds;
	return SpanSeconds > 0.0f ? FMath::Lerp(From.Steer, To.Steer, (TimeSeconds - From.TimeSeconds) / SpanSeconds) : To.Steer;
}

void UKiteComponent::UpdateKite(float DeltaTime)
{
	if (DeltaTime <= 0.0f)
	{
		StepKite(0.0f);
		return;
	}

	// Fixed small steps: the kite's response is fast compared with a frame.
	const int32 NumSteps = FMath::Clamp(FMath::CeilToInt(DeltaTime / FMath::Max(MaxStepSeconds, KINDA_SMALL_NUMBER)), 1, FMath::Max(MaxStepsPerUpdate, 1));
	const float StepSeconds = DeltaTime / NumSteps;
	for (int32 Step = 0; Step < NumSteps; ++Step)
	{
		StepKite(StepSeconds);
	}
}

void UKiteComponent::StepKite(float StepSeconds)
{
	if (bPlacementPending)
	{
		PlaceParked();
	}
	SimTimeSeconds += FMath::Max(StepSeconds, 0.0f);
	PrevKiteWorldPosition = KiteWorldPosition;
	UpdateTrimOffset(); // the flick counts down after the step that flew it

	const FVector RiderPos = GetRiderPosition();
	const FVector RiderVelocity = GetRiderVelocity();

	if (bCrashed)
	{
		// On the water: slack lines, towed along if the rider rides away from it, until it relaunches.
		CrashedSeconds += StepSeconds;
		FVector Offset = KiteWorldPosition - RiderPos;
		if (Offset.Size() > LineLengthCm)
		{
			KiteWorldPosition = RiderPos + Offset.GetSafeNormal() * LineLengthCm;
		}
		KiteWorldPosition.Z = FMath::Min(KiteWorldPosition.Z, CrashHeightCm);
		KiteVelocity = FVector::ZeroVector;
		LineTensionN = 0.0f;
		LineForce = FVector::ZeroVector;
		AppliedSteer = 0.0f;
		LastStepDebug = FKiteStepDebug();
		UpdateAngles();
		StepLoopTracker(RiderPos, RiderVelocity);

		const bool bSteeredUp = CrashedSeconds >= SteeredRelaunchAfterSeconds && FMath::Abs(Steer) >= CentredBarThreshold;
		// It will not come off the water without enough wind to fly in.
		const bool bEnoughWind = (GetWindAt(KiteWorldPosition) - RiderVelocity).SizeSquared() >= FMath::Square(MinRelaunchWindCmS);
		// A kite on its leash stays in the water until the rider has the bar back.
		if (!bLeashed && bEnoughWind && (CrashedSeconds >= RelaunchDelaySeconds || bSteeredUp))
		{
			Relaunch();
		}
		return;
	}

	// The kite answers the rider's bar after the dead time: it is flown with where the bar was
	// then. The assist is the rider's practised hands and leads the kite by the dead time, so its
	// own corrections to hold a heading are not delayed.
	// Letting the bar out lengthens the dead time; the kite then holds the bar it has rather than
	// going back to an older one, so the time it reads never runs backwards.
	if (RelaunchClimbSecondsLeft > 0.0f)
	{
		RelaunchClimbSecondsLeft = GetElevationDeg() >= RelaunchClimbElevationDeg ? 0.0f : FMath::Max(RelaunchClimbSecondsLeft - StepSeconds, 0.0f);
	}
	RecordSteer(SimTimeSeconds, Steer);
	BarReadSeconds = FMath::Max(SimTimeSeconds - GetSteeringDeadTimeSeconds(), BarReadSeconds);
	const float BarAtKite = GetRecordedSteer(BarReadSeconds);
	FVector Wind = GetWindAt(KiteWorldPosition);
	SecondsSinceAirLoop = !bRiderAirborne ? 1000.0f : (bLooping ? 0.0f : SecondsSinceAirLoop + FMath::Max(StepSeconds, 0.0f));
	StepHeliFloat(StepSeconds, RiderVelocity);
	// The loop's wind is whole through the loop and fades out over the catch after it.
	float LoopWind = 0.0f;
	if (bRiderAirborne && bLooping)
	{
		LoopWind = 1.0f;
	}
	else if (bRiderAirborne && AirLoopMaxFeltDriftShare > 0.0f && AirLoopCatchWindM > 0.0f)
	{
		const float CatchSeconds = AirLoopCatchWindM * CmPerM / FMath::Max(static_cast<float>(Wind.Size()), 100.0f);
		LoopWind = FMath::Clamp(1.0f - SecondsSinceAirLoop / CatchSeconds, 0.0f, 1.0f);
	}
	if (LoopWind > 0.0f && AirLoopDriftWindShare > 0.0f)
	{
		// A loop in the air flies in (this share of) the wind the rider left the water in: their drift
		// downwind since does not take the wind out of it (AirLoopDriftWindShare). With the catch
		// (AirLoopMaxFeltDriftShare) it never feels more drift than that share of the wind's speed, and
		// keeps this wind, fading, for a while after the loop (AirLoopCatchWindM).
		const FVector Downwind = GetDownwindDir();
		const float DriftCmS = FMath::Max(FVector::DotProduct(RiderVelocity, Downwind), 0.0f);
		float FeltCmS = (1.0f - AirLoopDriftWindShare) * DriftCmS;
		if (AirLoopMaxFeltDriftShare > 0.0f)
		{
			FeltCmS = FMath::Min(FeltCmS, AirLoopMaxFeltDriftShare * FMath::Max(FVector::DotProduct(Wind, Downwind), 0.0f));
		}
		Wind += LoopWind * (DriftCmS - FeltCmS) * Downwind;
	}
	{
		// Riding downwind on the water, the kite is flown in some of the rider's drift as well
		// (DownwindDriveShare): the player's hands sine-ing it, which a held steer does not do.
		const FVector Downwind = GetDownwindDir();
		const FVector Flat(RiderVelocity.X, RiderVelocity.Y, 0.0f);
		const float SpeedCmS = static_cast<float>(Flat.Size());
		const float DriftCmS = FMath::Max(static_cast<float>(FVector::DotProduct(Flat, Downwind)), 0.0f);
		float Target = 0.0f;
		if (!bRiderAirborne && DownwindDriveShare > 0.0f && SpeedCmS > 100.0f)
		{
			const float BelowBeamDeg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(DriftCmS / SpeedCmS, 0.0f, 1.0f)));
			Target = FMath::Clamp((BelowBeamDeg - DownwindDriveFromDeg) / FMath::Max(DownwindDriveFullDeg - DownwindDriveFromDeg, 1.0f), 0.0f, 1.0f);
			Target *= FMath::Clamp((DownwindDriveHighElevationDeg - GetElevationDeg()) / FMath::Max(DownwindDriveHighElevationDeg - DownwindDriveLowElevationDeg, 1.0f), 0.0f, 1.0f);
		}
		if (bRiderAirborne)
		{
			DownwindDriveAmount = 0.0f;
		}
		else
		{
			const float Blend = DownwindDriveSmoothingSeconds > 0.0f ? 1.0f - FMath::Exp(-FMath::Max(StepSeconds, 0.0f) / DownwindDriveSmoothingSeconds) : 1.0f;
			DownwindDriveAmount += (Target - DownwindDriveAmount) * Blend;
		}
		if (DownwindDriveAmount > 0.0f)
		{
			Wind += DownwindDriveAmount * DownwindDriveShare * DriftCmS * Downwind;
		}
	}
	if (LoopWind > 0.0f && AirLoopMinWindMS > 0.0f)
	{
		// A loop in the air yanks in a light wind too (AirLoopMinWindMS): the wind it flies in is
		// never lighter than this, faded out with the catch. Above it nothing changes.
		const float WindCmS = static_cast<float>(Wind.Size());
		const float FloorCmS = AirLoopMinWindMS * CmPerM;
		if (WindCmS > 1.0f && WindCmS < FloorCmS)
		{
			Wind *= FMath::Lerp(1.0f, FloorCmS / WindCmS, LoopWind);
		}
	}
	SecondsSinceRiderAirborne = bRiderAirborne ? 0.0f : SecondsSinceRiderAirborne + FMath::Max(StepSeconds, 0.0f);
	AppliedSteer = ComputeSteering(StepSeconds, BarAtKite, RiderVelocity, Wind);

	const float Tension = StepFlight(StepSeconds, AppliedSteer, RiderPos, RiderVelocity, Wind);
	if (StepSeconds > 0.0f && KiteWorldPosition.Z <= CrashHeightCm)
	{
		Crash();
		StepLoopTracker(RiderPos, RiderVelocity);
		return;
	}

	UpdateAngles();

	// The rider feels the pull along the lines. (Debug drawing of all this is the pawn's, behind
	// kite.Physics.Debug or bDrawDebug.)
	// On the leash the rider feels only what the leash passes on.
	LineTensionN = FMath::Min(Tension, bLeashed ? FMath::Min(MaxLineTensionN, LeashTensionCapN) : MaxLineTensionN);
	LineForce = KiteDir * KiteUnits::NToUnrealForce(LineTensionN);
	StepLoopTracker(RiderPos, RiderVelocity);
	FlickSecondsLeft -= FMath::Max(StepSeconds, 0.0f);
	if (FlickSecondsLeft < KINDA_SMALL_NUMBER)
	{
		FlickSecondsLeft = 0.0f; // a whole number of steps, not one more for rounding
	}
}

void UKiteComponent::StepLoopTracker(const FVector& RiderPos, const FVector& RiderVelocity)
{
	if (bCrashed)
	{
		LastStepTurnDeg = 0.0f; // on the water the nose is not turning: the crash ends any run
	}
	FKiteLoopSample Sample;
	Sample.TimeSeconds = SimTimeSeconds;
	Sample.TurnDeg = LastStepTurnDeg;
	Sample.ElevationDeg = ElevationDeg;
	Sample.TensionN = LineTensionN;
	Sample.RiderZCm = static_cast<float>(RiderPos.Z);
	Sample.RiderVelocity = RiderVelocity;
	Sample.DownwindDir = GetDownwindDir();
	Sample.bFlying = bLinesTaut;
	Sample.bCrashed = bCrashed;
	LoopTracker.Step(Sample);
}

void UKiteComponent::StepHeliFloat(float StepSeconds, const FVector& RiderVelocity)
{
	HeliFloatAccelCmS2 = 0.0f;
	if (!bRiderAirborne || bCrashed)
	{
		HeliApexCm = 0.0f;
		bHeliPastApex = false;
		bHeliWasLooping = false;
		bHeliLoopBegunPastApex = false;
		HeliSecondsPastApex = 0.0f;
		HeliTurns = 0;
		HeliTurnDeg = 0.0f;
		HeliQualifiedSeconds = 0.0f;
		SecondsSinceHeliTurn = 1000.0f;
		return;
	}
	const float Dt = FMath::Max(StepSeconds, 0.0f);
	const float HeightCm = FMath::Max(RiderHeightAboveWaterCm, 0.0f);
	HeliApexCm = FMath::Max(HeliApexCm, HeightCm);
	const float VzCmS = static_cast<float>(RiderVelocity.Z);
	bHeliPastApex = bHeliPastApex || VzCmS < 0.0f;
	HeliSecondsPastApex = bHeliPastApex ? HeliSecondsPastApex + Dt : 0.0f;
	SecondsSinceHeliTurn += Dt;

	// A heli: a loop begun after the apex (as TrickRecognition names one); it floats the rider while
	// the kite is high over them. A loop begun on the way up and still turning after the apex is a
	// kite loop and keeps its pull (KiteSurf.Feel.AirLoopCompletes).
	if (bLooping && !bHeliWasLooping)
	{
		// Asked for on the way down: the full bar reached the kite after the apex. A loop the bar
		// went over for while the rider was still climbing is a power-zone loop, however late it turns.
		bHeliLoopBegunPastApex = bHeliPastApex && HeliSecondsPastApex >= AirFullBarSeconds - KINDA_SMALL_NUMBER;
	}
	bHeliWasLooping = bLooping;
	const bool bHeliLoop = bLooping && bHeliLoopBegunPastApex;
	const bool bHeli = bHeliLoop && GetElevationDeg() >= HeliFloatMinElevationDeg;
	if (bHeliLoop)
	{
		HeliQualifiedSeconds += bHeli ? Dt : 0.0f;
		HeliTurnDeg += FMath::Abs(LastStepTurnDeg);
		const float FullTurnDeg = 345.0f; // as near round as the loop records count a whole loop
		if (HeliTurnDeg >= FullTurnDeg)
		{
			HeliTurnDeg -= 360.0f;
			++HeliTurns;
			SecondsSinceHeliTurn = 0.0f;
		}
	}
	else if (!bLooping)
	{
		HeliTurnDeg = 0.0f;
		HeliQualifiedSeconds = 0.0f;
	}
	if (HeliFloatMaxAccelMS2 <= 0.0f)
	{
		return;
	}
	const float MaxAccelCmS2 = HeliFloatMaxAccelMS2 * CmPerM;
	const float Gain = FMath::Max(HeliFloatGainPerS, 0.0f);
	float AccelCmS2 = 0.0f;
	if (bHeli)
	{
		// Each heli in this jump floats less than the one before, so there is no endless hover.
		const float Share = FMath::Pow(FMath::Clamp(HeliFloatChainShare, 0.0f, 1.0f), static_cast<float>(HeliTurns));
		const float Ramp = HeliFloatRampSeconds > 0.0f ? FMath::Clamp(HeliQualifiedSeconds / HeliFloatRampSeconds, 0.0f, 1.0f) : 1.0f;
		const bool bBelowApex = HeightCm < HeliApexCm - HeliFloatApexMarginCm;
		const float TargetCmS = bBelowApex ? HeliFloatRiseMS * CmPerM * Share : 0.0f;
		AccelCmS2 = FMath::Clamp(Gain * (TargetCmS - VzCmS), 0.0f, MaxAccelCmS2 * Share * Ramp);
	}
	if (HeliTurns > 0)
	{
		// The carry after a completed heli: the sink held to HeliCarrySinkMS, fading out.
		const float Fade = SecondsSinceHeliTurn <= HeliCarrySeconds ? 1.0f
			: (HeliCarryFadeSeconds > 0.0f ? FMath::Clamp(1.0f - (SecondsSinceHeliTurn - HeliCarrySeconds) / HeliCarryFadeSeconds, 0.0f, 1.0f) : 0.0f);
		const float CarryCmS2 = FMath::Clamp(Gain * (-HeliCarrySinkMS * CmPerM - VzCmS), 0.0f, MaxAccelCmS2 * Fade);
		AccelCmS2 = FMath::Max(AccelCmS2, CarryCmS2);
	}
	// Never above the apex: no lift at all once the rider is back up there.
	if (HeightCm >= HeliApexCm && VzCmS >= 0.0f)
	{
		AccelCmS2 = 0.0f;
	}
	HeliFloatAccelCmS2 = AccelCmS2;
}
