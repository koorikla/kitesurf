#include "UI/KiteSurfJumpGuide.h"
#include "BoardMovementComponent.h"
#include "KiteComponent.h"
#include "KiteRiderPawn.h"
#include "KiteSurfUnits.h"
#include "WindComponent.h"
#include "UI/KiteSurfHUDStyle.h"
#include "HAL/IConsoleManager.h"

namespace KiteJumpGuidePrivate
{
	TAutoConsoleVariable<int32> CVarJumpGuide(
		TEXT("kitesurf.HUD.JumpGuide"),
		-1,
		TEXT("The riding HUD's jump guide (BUILD, SEND, POP): 1 on, 0 off, -1 (default) as Settings > JUMP GUIDE says."),
		ECVF_Default);
}

bool KiteJumpGuide::IsEnabled(bool bSetting)
{
	const int32 Mode = KiteJumpGuidePrivate::CVarJumpGuide.GetValueOnGameThread();
	return Mode < 0 ? bSetting : Mode != 0;
}

FJumpGuideView KiteJumpGuide::Evaluate(const FJumpGuideInput& Input)
{
	FJumpGuideView View;
	if (!Input.bEnabled || !Input.bRiding || Input.bLesson)
	{
		return View;
	}

	const bool bLoaded = Input.bLoadHeld && Input.EdgeLoadBW >= PopMinEdgeLoadBW;
	if (bLoaded && Input.KiteClockDeg <= PopMaxClockDeg && Input.KiteClockDeg >= PopMinClockDeg)
	{
		View.Stage = EJumpGuideStage::Pop;
		View.Meter = 1.0f;
		View.Hint = TEXT("POP!");
		return View;
	}
	if (Input.bLoadHeld && Input.KiteClockDeg < PopMinClockDeg && Input.EdgeLoadBW >= LateMinEdgeLoadBW)
	{
		View.Stage = EJumpGuideStage::Late;
		View.Meter = 1.0f;
		View.Hint = TEXT("POP NOW");
		return View;
	}

	const float FullSpeedKnots = FMath::Clamp(FullSpeedShareOfWind * Input.WindKnots, 8.0f, FullSpeedCapKnots);
	const float Speed = FMath::Clamp(Input.SpeedKnots / FullSpeedKnots, 0.0f, 1.0f);
	const float Kite = FMath::Clamp((Input.KiteClockDeg - KiteHighClockDeg) / (KiteLowClockDeg - KiteHighClockDeg), 0.0f, 1.0f);
	const float Upwind = FMath::Clamp(Input.UpwindOfBeamDeg / FullUpwindDeg, 0.0f, 1.0f);
	const float Hold = Input.bLoadHeld ? FMath::Clamp(Input.LoadHeldSeconds / FMath::Max(Input.LoadTearOffSeconds, 0.1f), 0.0f, 1.0f) : 0.0f;

	if (Input.bLoadHeld && (Hold >= 1.0f || Input.KiteClockDeg < SentClockDeg))
	{
		View.Stage = EJumpGuideStage::Send;
		View.Meter = FMath::Clamp(Input.EdgeLoadBW / PopMinEdgeLoadBW, 0.0f, 1.0f);
		View.Hint = TEXT("SEND KITE TO 12");
		return View;
	}

	View.Stage = EJumpGuideStage::Build;
	View.Meter = SpeedShare * Speed + KiteShare * Kite + UpwindShare * Upwind + HoldShare * Hold;
	if (Speed < 0.8f)
	{
		View.Hint = TEXT("BUILD SPEED");
	}
	else if (Kite < 0.5f)
	{
		View.Hint = TEXT("KITE LOWER");
	}
	else if (!Input.bLoadHeld)
	{
		View.Hint = Upwind < 0.5f ? TEXT("RIDE UPWIND  ·  HOLD JUMP") : TEXT("HOLD JUMP");
	}
	else
	{
		View.Hint = Upwind < 0.5f ? TEXT("EDGE HARDER") : TEXT("HOLD THE EDGE");
	}
	return View;
}

FJumpGuideInput KiteJumpGuide::ReadRide(const AKiteRiderPawn* RiderPawn)
{
	FJumpGuideInput Input;
	const UBoardMovementComponent* Board = RiderPawn ? RiderPawn->GetBoardMovement() : nullptr;
	const UKiteComponent* Kite = RiderPawn ? RiderPawn->GetKite() : nullptr;
	if (!Board || !Kite)
	{
		return Input;
	}
	const EBoardState State = Board->GetBoardState();
	Input.bRiding = (State == EBoardState::Planing || State == EBoardState::Displacement) && !Board->IsCrashing() && !Board->IsFloating() && !Kite->IsCrashed();
	Input.SpeedKnots = KiteUnits::CmSToKnots(Board->Velocity.Size2D());
	if (const UWindComponent* Wind = RiderPawn->GetWind())
	{
		Input.WindKnots = KiteUnits::CmSToKnots(Wind->BaseWind.Size2D());
	}
	Input.UpwindOfBeamDeg = Board->GetUpwindOfBeamDeg();
	// The side of the window the rider rides towards: the kite waits low on that side and is sent back over the top.
	const FVector Crosswind = FVector::CrossProduct(FVector::UpVector, Kite->GetDownwindDir());
	const float Side = FVector::DotProduct(Board->Velocity, Crosswind) >= 0.0f ? 1.0f : -1.0f;
	Input.KiteClockDeg = Kite->GetClockDeg() * Side;
	Input.bLoadHeld = Board->IsLoadHeld();
	Input.LoadHeldSeconds = Board->GetLoadHeldSeconds();
	Input.LoadTearOffSeconds = Board->LoadTearOffSeconds;
	// The board's forces are kg*cm/s^2: 100 to the newton.
	Input.EdgeLoadBW = (Board->GetHeldEdgeLoad() / 100.0f) / FMath::Max(Board->MassKg * 9.81f, 1.0f);
	return Input;
}

FVector2D KiteJumpGuide::ContentSize(const FKiteHUDLayout& Layout, const FVector2D& TextSize)
{
	// The line, a gap, the meter; a pill's padding round them. The meter is never narrower than 110 px of design.
	return FVector2D(FMath::Max(static_cast<float>(TextSize.X), Layout.Px(110.0f)) + Layout.Px(32.0f), static_cast<float>(TextSize.Y) + Layout.Px(4.0f + 4.0f + 14.0f));
}

FBox2D KiteJumpGuide::Place(const FKiteHUDLayout& Layout, const FVector2D& Size)
{
	const float Bottom = Layout.AlertBottomY;
	const float Top = Bottom - static_cast<float>(Size.Y);
	const FVector2D Band = Layout.CentreBand(Top, Bottom);
	const float Width = FMath::Min(static_cast<float>(Size.X), FMath::Max(static_cast<float>(Band.Y - Band.X), 1.0f));
	const float HalfW = 0.5f * Width;
	const float CX = FMath::Clamp(static_cast<float>(Layout.Screen.X) * 0.5f, static_cast<float>(Band.X) + HalfW, FMath::Max(static_cast<float>(Band.Y) - HalfW, static_cast<float>(Band.X) + HalfW));
	return FBox2D(FVector2D(CX - HalfW, Top), FVector2D(CX + HalfW, Bottom));
}
