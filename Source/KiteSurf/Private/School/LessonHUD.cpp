#include "School/LessonHUD.h"

#include "GameFramework/HUD.h"
#include "UI/KiteSurfHUDStyle.h"
#include "KiteSurfHUD.h"
#include "KiteComponent.h"
#include "KiteRiderPawn.h"
#include "KiteSurfUnits.h"
#include "School/LessonProgress.h"
#include "School/LessonSubsystem.h"
#include "Tricks/JumpRecord.h"

// Named, not anonymous, so a unity build cannot merge these helpers with another file's.
namespace LessonHUDPrivate
{
	constexpr float MSPerKnot = 0.5144f;

	bool HasMin(float Min) { return Min > -UE_BIG_NUMBER * 0.5f; }
	bool HasMax(float Max) { return Max < UE_BIG_NUMBER * 0.5f; }

	/** A measure that needs a jump record (as the director's own rule). */
	bool NeedsJump(const FLessonMeasure& Measure)
	{
		if (LessonEval::GetMetricSource(Measure.Metric) == ELessonMetricSource::Jump)
		{
			return true;
		}
		return Measure.Metric == ELessonMetric::Channel
			&& (Measure.Anchor == ELessonAnchor::Takeoff || Measure.Anchor == ELessonAnchor::Apex || Measure.Anchor == ELessonAnchor::Touchdown);
	}

	FString ChannelValue(ELessonChannel Channel, float Value)
	{
		switch (Channel)
		{
		case ELessonChannel::Speed:
			return FString::Printf(TEXT("%.1f kn"), Value / MSPerKnot);
		case ELessonChannel::Heading:
		case ELessonChannel::KiteClock:
		case ELessonChannel::KiteClockAbs:
		case ELessonChannel::KiteElevation:
		case ELessonChannel::KiteBearing:
			return FString::Printf(TEXT("%.0f°"), Value);
		case ELessonChannel::KiteClimbRate:
			return FString::Printf(TEXT("%.0f°/s"), Value);
		case ELessonChannel::Edge:
		case ELessonChannel::EdgeAbs:
		case ELessonChannel::Bar:
		case ELessonChannel::Steer:
		case ELessonChannel::BarWhileClimbing:
			return FString::Printf(TEXT("%.0f%%"), Value * 100.0f);
		case ELessonChannel::Height:
		case ELessonChannel::KiteDownwind:
		case ELessonChannel::Upwind:
			return FString::Printf(TEXT("%.1f m"), Value);
		case ELessonChannel::VerticalSpeed:
			return FString::Printf(TEXT("%.1f m/s"), Value);
		case ELessonChannel::Tension:
			return FString::Printf(TEXT("%.0f N"), Value);
		default:
			return FString::Printf(TEXT("%.0f"), Value);
		}
	}

	FString GradeName(float Index)
	{
		switch (FMath::RoundToInt(Index))
		{
		case 0:  return TEXT("Stomped");
		case 1:  return TEXT("Clean");
		case 2:  return TEXT("Sketchy");
		default: return TEXT("Crash");
		}
	}

	FLinearColor TimingColor(ELessonTimingGrade Grade, float Alpha)
	{
		switch (Grade)
		{
		case ELessonTimingGrade::Perfect: return FLinearColor(1.0f, 0.85f, 0.2f, Alpha);
		case ELessonTimingGrade::Good:    return FLinearColor(0.4f, 1.0f, 0.5f, Alpha);
		default:                          return FLinearColor(1.0f, 0.6f, 0.2f, Alpha);
		}
	}

	FLinearColor ZoneColor(ELessonArcZoneKind Kind, float Alpha)
	{
		switch (Kind)
		{
		case ELessonArcZoneKind::SheetIn: return FLinearColor(1.0f, 0.85f, 0.2f, 0.9f * Alpha);
		case ELessonArcZoneKind::Landing: return FLinearColor(0.3f, 0.9f, 1.0f, 0.9f * Alpha);
		default:                          return FLinearColor(0.35f, 1.0f, 0.45f, 0.9f * Alpha);
		}
	}

	/** The UI scale of the session panel: from the screen height, inside limits. */
	float UiScale(float ScreenH) { return FMath::Clamp(ScreenH / 1080.0f, 0.85f, 1.6f); }

	/** A five-pointed star: filled by fanning lines from the centre, or an outline. */
	void DrawStar(AHUD& HUD, const FVector2D& Centre, float Radius, bool bFilled, const FLinearColor& Color)
	{
		FVector2D Points[10];
		for (int32 I = 0; I < 10; ++I)
		{
			const float R = (I % 2 == 0) ? Radius : Radius * 0.45f;
			const float A = FMath::DegreesToRadians(-90.0f + 36.0f * I);
			Points[I] = Centre + FVector2D(R * FMath::Cos(A), R * FMath::Sin(A));
		}
		for (int32 I = 0; I < 10; ++I)
		{
			const FVector2D& P0 = Points[I];
			const FVector2D& P1 = Points[(I + 1) % 10];
			if (bFilled)
			{
				for (float T = 0.0f; T <= 1.0f; T += 0.1f)
				{
					const FVector2D P = FMath::Lerp(P0, P1, T);
					HUD.DrawLine(Centre.X, Centre.Y, P.X, P.Y, Color, 2.5f);
				}
			}
			HUD.DrawLine(P0.X, P0.Y, P1.X, P1.Y, Color, 2.0f);
		}
	}

	/** A thick stretch of arc just outside the window's edge. */
	void DrawArcBand(AHUD& HUD, const FVector2D& Centre, float Radius, float FromClockDeg, float ToClockDeg, const FLinearColor& Color, float Thickness)
	{
		const int32 Segments = FMath::Max(2, FMath::CeilToInt((ToClockDeg - FromClockDeg) / 4.0f));
		for (int32 I = 0; I < Segments; ++I)
		{
			const float C0 = FMath::Lerp(FromClockDeg, ToClockDeg, float(I) / Segments);
			const float C1 = FMath::Lerp(FromClockDeg, ToClockDeg, float(I + 1) / Segments);
			const FVector2D P0 = LessonHUD::ArcPoint(Centre, Radius, C0);
			const FVector2D P1 = LessonHUD::ArcPoint(Centre, Radius, C1);
			HUD.DrawLine(P0.X, P0.Y, P1.X, P1.Y, Color, Thickness);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------------------------

FLessonHUDInput FLessonHUDInput::FromDirector(const ALessonDirector& Director)
{
	FLessonHUDInput In;
	const FLessonDef* Lesson = Director.GetLesson();
	In.Phase = Director.GetPhase();
	if (!Lesson || In.Phase == ELessonPhase::Idle)
	{
		In.Phase = ELessonPhase::Idle;
		return In;
	}
	In.Outcome = Director.GetOutcome();
	In.LessonId = Lesson->Id;
	In.Title = Lesson->Title;
	In.Summary = Lesson->Summary;
	In.StepIndex = Director.GetStepIndex();
	In.StepCount = Director.GetStepCount();
	if (Lesson->Steps.IsValidIndex(In.StepIndex))
	{
		const FLessonStep& Step = Lesson->Steps[In.StepIndex];
		In.StepPrompt = Step.Prompt;
		In.bSheetInStep = LessonTiming::IsSheetInStep(Step);
	}
	In.Glyph = Director.GetInputGlyph();
	In.Hints = KiteInputHints::Get(Director.GetWorld());
	In.Cue = Director.GetCue();
	if (const FLessonObjective* Objective = Director.GetCurrentObjective())
	{
		In.bHasObjective = true;
		In.Objective = *Objective;
	}
	In.Progress = Director.GetObjectiveProgress();
	In.Value = Director.GetObjectiveValue();
	In.bInBand = Director.IsObjectiveInBand();
	In.FaultLine = Director.GetLastFaultLine();
	In.Stars = Director.GetStars();
	In.bPassedHigherBar = Director.PassedHigherBar();
	In.HigherBarText = Lesson->Stars.HigherBarText;
	In.AssistsOn = Director.GetUsedAssists().CountOn();
	In.bDropBackOffered = Director.IsDropBackOffered();
	In.DropBackLessonId = Director.GetDropBackLessonId();
	In.NextLessonId = In.IsResultCardUp() && In.Outcome == ELessonOutcome::Passed ? Director.GetNextLessonId() : NAME_None;
	In.PhaseSeconds = Director.GetPhaseSeconds();
	In.IntroSeconds = Director.IntroSeconds;
	In.TimingGrade = Director.GetTimingGrade();
	In.TimingSerial = Director.GetTimingSerial();
	In.bSlowMotion = Director.IsSlowMotionActive();
	In.SlowMotionPrompt = Director.GetSlowMotionPrompt();

	if (const ULessonSubsystem* Lessons = Director.GetLessonSubsystem())
	{
		if (const FLessonRecord* Record = Lessons->GetProgress().Find(Lesson->Id))
		{
			In.bHasRecord = true;
			In.BestStars = Record->BestStars;
			In.bHasBestValue = Record->bHasBestValue;
			In.BestValue = Record->BestValue;
			In.BestValueMetric = Record->BestValueMetric;
			In.Passes = Record->Passes;
		}
	}

	const FLessonTelemetry& Telemetry = Director.GetTelemetry();
	if (!Telemetry.IsEmpty())
	{
		const FLessonSample& Latest = Telemetry.Latest();
		In.Tack = Latest.Tack != 0 ? Latest.Tack : 1;
		In.SpeedMS = Latest.SpeedMS;
	}
	if (const AKiteRiderPawn* Rider = Director.GetRider())
	{
		if (const UKiteComponent* Kite = Rider->GetKite())
		{
			In.KiteClockDeg = Kite->GetClockDeg();
			In.KiteDepthDeg = Kite->GetWindowDepthDeg();
			In.KiteElevationDeg = Kite->GetElevationDeg();
		}
	}
	if (In.bHasObjective && LessonEval::GetMetricSource(In.Objective.Metric) == ELessonMetricSource::Held && !In.bInBand)
	{
		In.HeldHint = LessonHUD::HeldHintLine(Lesson->Faults, In.Objective, Telemetry, In.Value);
	}
	return In;
}

// ---------------------------------------------------------------------------------------------
// View
// ---------------------------------------------------------------------------------------------

TArray<FString> FLessonHUDView::ResultCardLines() const
{
	TArray<FString> Lines;
	for (const FString* Line : { &CardTitle, &CardLesson, &CardStarsText, &CardResult, &CardBest, &CardNextStar, &CardActions })
	{
		if (!Line->IsEmpty())
		{
			Lines.Add(*Line);
		}
	}
	return Lines;
}

TArray<FString> FLessonHUDView::PanelLines() const
{
	TArray<FString> Lines;
	for (const FString* Line : { &Header, &Prompt, &Glyph, &Fault, &Progress, &Hint, &DropBack, &Timing })
	{
		if (!Line->IsEmpty())
		{
			Lines.Add(*Line);
		}
	}
	return Lines;
}

bool FLessonHintTimer::Update(bool bHeldObjective, bool bInBand, float DeltaSeconds)
{
	if (!bHeldObjective || bInBand)
	{
		OutOfBandSeconds = 0.0f;
		return false;
	}
	OutOfBandSeconds += FMath::Max(DeltaSeconds, 0.0f);
	return OutOfBandSeconds > LessonHUD::HintAfterSeconds;
}

FString LessonHUD::GlyphText(FName InputAction, const FKiteInputHintContext& Hints)
{
	return KiteInputHints::Glyph(InputAction, Hints);
}

FString LessonHUD::FormatMetricValue(ELessonMetric Metric, ELessonChannel Channel, float Value)
{
	using namespace LessonHUDPrivate;
	switch (Metric)
	{
	case ELessonMetric::JumpHeight:
	case ELessonMetric::JumpDistance:
	case ELessonMetric::UpwindGain:
	case ELessonMetric::DistanceRidden:
		return FString::Printf(TEXT("%.1f m"), Value);
	case ELessonMetric::Airtime:
	case ELessonMetric::TimeToPlaning:
	case ELessonMetric::DiveBeforeTouchdown:
	case ELessonMetric::LoopStartSinceApex:
	case ELessonMetric::LoopDuration:
	case ELessonMetric::GrabHoldSeconds:
	case ELessonMetric::TransitionNotPlaningSeconds:
	case ELessonMetric::KiteLeadAtTransition:
		return FString::Printf(TEXT("%.1f s"), Value);
	case ELessonMetric::TakeoffSpeed:
	case ELessonMetric::SpeedHeld:
		return FString::Printf(TEXT("%.1f kn"), Value / MSPerKnot);
	case ELessonMetric::SinkAtTouchdown:
		return FString::Printf(TEXT("%.1f m/s"), Value);
	case ELessonMetric::LandingG:
		return FString::Printf(TEXT("%.1f g"), Value);
	case ELessonMetric::LandingGrade:
		return GradeName(Value);
	case ELessonMetric::KiteElevationAtTouchdown:
	case ELessonMetric::MinKiteElevationInAir:
	case ELessonMetric::KiteElevationHeld:
	case ELessonMetric::RotationDeg:
	case ELessonMetric::HeadingChange:
		return FString::Printf(TEXT("%.0f°"), Value);
	case ELessonMetric::TransitionSpeedKept:
		return FString::Printf(TEXT("%.0f%%"), Value * 100.0f);
	case ELessonMetric::Channel:
	case ELessonMetric::ChannelHeld:
		return ChannelValue(Channel, Value);
	default:
		return FString::Printf(TEXT("%.0f"), Value);
	}
}

FString LessonHUD::FormatTarget(const FLessonObjective& Objective)
{
	using namespace LessonHUDPrivate;
	const bool bMin = HasMin(Objective.Min);
	const bool bMax = HasMax(Objective.Max);
	if (Objective.Metric == ELessonMetric::LandingGrade)
	{
		return bMax ? FString::Printf(TEXT("%s or better"), *GradeName(Objective.Max)) : FString();
	}
	const ELessonChannel Channel = LessonEval::GetMetricSource(Objective.Metric) == ELessonMetricSource::Held ? LessonEval::HeldChannel(Objective) : Objective.Channel;
	auto Format = [&](float V) { return FormatMetricValue(Objective.Metric, Channel, V); };
	if (bMin && bMax)
	{
		// "1.0 - 2.0 m": the unit once, on the upper bound.
		FString Low = Format(Objective.Min);
		const FString High = Format(Objective.Max);
		int32 Space = INDEX_NONE;
		if (Low.FindLastChar(TEXT(' '), Space))
		{
			Low.LeftInline(Space);
		}
		else if (Low.Len() > 1 && !FChar::IsDigit(Low[Low.Len() - 1]))
		{
			Low.LeftChopInline(1); // "45°" -> "45"
		}
		return FString::Printf(TEXT("%s - %s"), *Low, *High);
	}
	if (bMin)
	{
		return FString::Printf(TEXT("at least %s"), *Format(Objective.Min));
	}
	if (bMax)
	{
		return FString::Printf(TEXT("at most %s"), *Format(Objective.Max));
	}
	return FString();
}

FString LessonHUD::FormatProgress(const FLessonObjective& Objective, float Progress)
{
	const float P = FMath::Clamp(Progress, 0.0f, 1.0f);
	if (LessonEval::GetMetricSource(Objective.Metric) == ELessonMetricSource::Held && Objective.WindowSeconds > 0.0f)
	{
		return FString::Printf(TEXT("%.1f / %.1f s"), P * Objective.WindowSeconds, Objective.WindowSeconds);
	}
	const int32 Count = FMath::Max(Objective.Count, 1);
	if (Count > 1)
	{
		return FString::Printf(TEXT("%d / %d"), FMath::RoundToInt(P * Count), Count);
	}
	return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(P * 100.0f));
}

FString LessonHUD::FormatHeader(const FLessonHUDInput& In)
{
	const FString Name = FString::Printf(TEXT("%s  %s"), *In.LessonId.ToString(), *In.Title.ToString());
	switch (In.Phase)
	{
	case ELessonPhase::Intro:
		return FString::Printf(TEXT("LESSON %s"), *Name);
	case ELessonPhase::Step:
		return FString::Printf(TEXT("%s   STEP %d/%d"), *Name, In.StepIndex + 1, FMath::Max(In.StepCount, 1));
	case ELessonPhase::Result:
		if (In.Outcome == ELessonOutcome::AttemptFailed)
		{
			return FString::Printf(TEXT("%s   STEP %d/%d"), *Name, In.StepIndex + 1, FMath::Max(In.StepCount, 1));
		}
		return Name;
	default:
		return FString();
	}
}

FString LessonHUD::FillText(float Fraction, int32 Cells)
{
	Cells = FMath::Max(Cells, 1);
	const int32 Filled = FMath::Clamp(FMath::FloorToInt(FMath::Clamp(Fraction, 0.0f, 1.0f) * Cells + 1e-4f), 0, Cells);
	return FString::Printf(TEXT("[%s%s]"), *FString::ChrN(Filled, TCHAR('#')), *FString::ChrN(Cells - Filled, TCHAR('-')));
}

FString LessonHUD::FormatDropBack(const FLessonHUDInput& In, float HoldFraction)
{
	if (!In.bDropBackOffered)
	{
		return FString();
	}
	FString Where;
	if (In.StepIndex > 0)
	{
		Where = FString::Printf(TEXT("step %d"), In.StepIndex);
	}
	else if (!In.DropBackLessonId.IsNone())
	{
		Where = In.DropBackLessonId.ToString();
	}
	else
	{
		return FString();
	}
	const FString Reset = KiteInputHints::Control(TEXT("IA_Reset"), In.Hints);
	if (Reset.IsEmpty())
	{
		// No reset button (touch): the pause menu restarts the lesson or opens the lesson menu.
		return In.StepIndex > 0
			? FString(TEXT("Too hard? Tap II, then RETRY LESSON to start over"))
			: FString::Printf(TEXT("Too hard? Tap II, then LESSON MENU and try %s"), *Where);
	}
	// Held, not tapped: the same button resets the rider after a crash.
	return FString::Printf(TEXT("Too hard? Hold %s to drop back to %s  %s"), *Reset, *Where, *FillText(HoldFraction));
}

FString LessonHUD::FormatNextStar(int32 Stars, bool bPassedHigherBar, const FText& HigherBarText, int32 AssistsOn)
{
	if (Stars <= 0 || Stars >= FLessonProgressBook::MaxStars)
	{
		return FString();
	}
	if (Stars == 1 && !bPassedHigherBar && !HigherBarText.IsEmpty())
	{
		return AssistsOn > 0
			? FString::Printf(TEXT("Next star: %s, or fewer assists"), *HigherBarText.ToString())
			: FString::Printf(TEXT("Next star: %s"), *HigherBarText.ToString());
	}
	if (Stars == 1)
	{
		return TEXT("Next star: fewer assists");
	}
	return AssistsOn > 0 ? FString(TEXT("Next star: every assist off")) : FString::Printf(TEXT("Next star: %s"), *HigherBarText.ToString());
}

FString LessonHUD::FormatStars(int32 Stars)
{
	return FString::Printf(TEXT("STARS %d/%d"), FMath::Clamp(Stars, 0, FLessonProgressBook::MaxStars), FLessonProgressBook::MaxStars);
}

TArray<FLessonCardButton> LessonHUD::CardButtons(bool bPassed, FName NextLessonId, FName EasierLessonId, const FKiteInputHintContext& Hints)
{
	TArray<FLessonCardButton> Buttons;
	auto Add = [&](ELessonHUDAction Action, const FString& Label, const TCHAR* InputAction)
	{
		FLessonCardButton& B = Buttons.AddDefaulted_GetRef();
		B.Action = Action;
		B.Label = Label;
		// On touch the button is tapped: no key to name (the touch controls' JUMP and II do other things here).
		B.KeyHint = Hints.IsTouch() ? FString() : KiteInputHints::Control(InputAction, Hints);
	};
	if (bPassed && !NextLessonId.IsNone())
	{
		Add(ELessonHUDAction::Confirm, FString::Printf(TEXT("NEXT: %s"), *NextLessonId.ToString()), TEXT("IA_Jump"));
	}
	Add(ELessonHUDAction::Retry, TEXT("RETRY"), TEXT("IA_Reset"));
	if (!bPassed && !EasierLessonId.IsNone())
	{
		Add(ELessonHUDAction::Easier, FString::Printf(TEXT("EASIER: %s"), *EasierLessonId.ToString()), TEXT("IA_Hook"));
	}
	Add(ELessonHUDAction::Menu, TEXT("LESSON MENU"), TEXT("IA_Pause"));
	Buttons[0].bPrimary = true;
	return Buttons;
}

FString LessonHUD::FormatCardActions(bool bPassed, FName NextLessonId, const FKiteInputHintContext& Hints, FName EasierLessonId)
{
	TArray<FString> Parts;
	for (const FLessonCardButton& B : CardButtons(bPassed, NextLessonId, EasierLessonId, Hints))
	{
		Parts.Add(B.KeyHint.IsEmpty() ? B.Label : FString::Printf(TEXT("%s %s"), *B.KeyHint, *B.Label));
	}
	return FString::Join(Parts, TEXT("    "));
}

float LessonHUD::CardButtonMinHeight(float HUDScale, float PixelsPerPoint)
{
	const float Design = CardButtonDesignHeight * FMath::Max(HUDScale, 0.1f);
	return PixelsPerPoint > 0.0f ? FMath::Max(Design, CardButtonMinPoints * PixelsPerPoint) : Design;
}

int32 LessonHUD::HitCardButton(const TArray<FBox2D>& Buttons, const FVector2D& Point)
{
	for (int32 I = 0; I < Buttons.Num(); ++I)
	{
		if (Buttons[I].bIsValid && Buttons[I].IsInsideOrOn(Point))
		{
			return I;
		}
	}
	return INDEX_NONE;
}

bool LessonHUD::PauseOnCardOpensLessonMenu(const FKiteInputHintContext& Hints)
{
	return !Hints.IsTouch();
}

bool LessonHUD::HookOnCardIsEasier(const FKiteInputHintContext& Hints)
{
	return !Hints.IsTouch();
}

FString LessonHUD::HeldHintLine(const TArray<FLessonFault>& Faults, const FLessonObjective& Objective, const FLessonTelemetry& Telemetry, float Value)
{
	using namespace LessonHUDPrivate;
	TArray<FLessonFault> RideFaults;
	for (const FLessonFault& F : Faults)
	{
		if (!NeedsJump(F.Measure))
		{
			RideFaults.Add(F);
		}
	}
	if (const FLessonFault* Found = LessonEval::DiagnoseFault(RideFaults, Telemetry, FJumpRecord(), FLessonJumpExtras()))
	{
		return Found->Feedback.ToString();
	}
	const bool bLow = HasMin(Objective.Min) && Value < Objective.Min;
	const bool bHigh = HasMax(Objective.Max) && Value > Objective.Max;
	switch (Objective.Metric)
	{
	case ELessonMetric::SpeedHeld:
		if (bLow) { return TEXT("Too slow: bar in"); }
		if (bHigh) { return TEXT("Too fast: bar out"); }
		break;
	case ELessonMetric::KiteElevationHeld:
		if (bLow) { return TEXT("Kite too low: steer it up"); }
		if (bHigh) { return TEXT("Kite too high: steer it down"); }
		break;
	case ELessonMetric::ChannelHeld:
		if (Objective.Channel == ELessonChannel::EdgeAbs || Objective.Channel == ELessonChannel::Edge)
		{
			if (bLow) { return TEXT("Edge harder"); }
			if (bHigh) { return TEXT("Ease the edge"); }
		}
		break;
	default:
		break;
	}
	const FString Target = FormatTarget(Objective);
	// In its own band but a condition broke the hold (A3: the kite left 45 deg).
	return Target.IsEmpty() ? FString(TEXT("Hold it steady")) : FString::Printf(TEXT("Hold it steady: %s"), *Target);
}

FLessonHUDView LessonHUD::BuildView(const FLessonHUDInput& In, const FLessonHUDTimers& Timers)
{
	FLessonHUDView V;
	if (!In.IsRunning())
	{
		return V;
	}
	V.bVisible = true;

	if (In.IsResultCardUp())
	{
		V.bResultCard = true;
		V.bPassed = In.Outcome == ELessonOutcome::Passed;
		V.CardTitle = V.bPassed ? TEXT("LESSON PASSED") : TEXT("TIME UP");
		V.CardLesson = FString::Printf(TEXT("%s  %s"), *In.LessonId.ToString(), *In.Title.ToString());
		V.CardStars = V.bPassed ? FMath::Clamp(In.Stars, 0, FLessonProgressBook::MaxStars) : 0;
		V.CardStarsText = FormatStars(V.CardStars);
		const ELessonChannel Channel = In.bHasObjective && LessonEval::GetMetricSource(In.Objective.Metric) == ELessonMetricSource::Held
			? LessonEval::HeldChannel(In.Objective) : In.Objective.Channel;
		if (V.bPassed && In.bHasObjective)
		{
			V.CardResult = FString::Printf(TEXT("Result  %s"), *FormatMetricValue(In.Objective.Metric, Channel, In.Value));
			if (In.bPassedHigherBar && !In.HigherBarText.IsEmpty())
			{
				V.CardResult += FString::Printf(TEXT("   (%s)"), *In.HigherBarText.ToString());
			}
		}
		if (In.bHasRecord)
		{
			FString Best = FString::Printf(TEXT("Best  %d/%d stars"), In.BestStars, FLessonProgressBook::MaxStars);
			if (In.bHasBestValue)
			{
				const ELessonMetric Metric = In.BestValueMetric != ELessonMetric::None ? In.BestValueMetric : In.Objective.Metric;
				Best += FString::Printf(TEXT("   %s"), *FormatMetricValue(Metric, Channel, In.BestValue));
			}
			Best += FString::Printf(TEXT("   %d %s"), In.Passes, In.Passes == 1 ? TEXT("pass") : TEXT("passes"));
			V.CardBest = Best;
		}
		else
		{
			V.CardBest = TEXT("Best  --");
		}
		V.CardNextStar = V.bPassed ? FormatNextStar(In.Stars, In.bPassedHigherBar, In.HigherBarText, In.AssistsOn) : FString();
		V.CardButtons = CardButtons(V.bPassed, In.NextLessonId, In.DropBackLessonId, In.Hints);
		V.CardActions = FormatCardActions(V.bPassed, In.NextLessonId, In.Hints, In.DropBackLessonId);
		return V;
	}

	V.bPanel = true;
	V.Header = FormatHeader(In);
	if (In.Phase == ELessonPhase::Intro)
	{
		V.Prompt = In.Summary.IsEmpty() ? In.Title.ToString() : In.Summary.ToString();
		V.Progress = TEXT("Get ready");
		V.ProgressFraction = In.IntroSeconds > 0.0f ? FMath::Clamp(In.PhaseSeconds / In.IntroSeconds, 0.0f, 1.0f) : 1.0f;
		return V;
	}

	// A step, or the moment after a missed attempt (the step goes on underneath).
	V.Prompt = In.StepPrompt.ToString();
	V.Glyph = GlyphText(In.Glyph, In.Hints);
	if (In.bHasObjective)
	{
		const ELessonChannel Channel = LessonEval::GetMetricSource(In.Objective.Metric) == ELessonMetricSource::Held
			? LessonEval::HeldChannel(In.Objective) : In.Objective.Channel;
		TArray<FString> Parts;
		Parts.Add(FormatProgress(In.Objective, In.Progress));
		Parts.Add(FormatMetricValue(In.Objective.Metric, Channel, In.Value));
		const FString Target = FormatTarget(In.Objective);
		if (!Target.IsEmpty())
		{
			Parts.Add(FString::Printf(TEXT("target %s"), *Target));
		}
		V.Progress = FString::Join(Parts, TEXT("   "));
		V.ProgressFraction = FMath::Clamp(In.Progress, 0.0f, 1.0f);
	}
	if (Timers.bShowFault)
	{
		V.Fault = In.FaultLine.IsEmpty() ? FString(TEXT("Not quite: try again")) : In.FaultLine.ToString();
	}
	if (Timers.bShowHint && V.Fault.IsEmpty() && !In.HeldHint.IsEmpty())
	{
		V.Hint = In.HeldHint;
	}
	if (In.bSlowMotion && !In.SlowMotionPrompt.IsEmpty())
	{
		// The decision point: one prompt, in place of the step's, and nothing else to read.
		V.bSlowMotion = true;
		V.Prompt = In.SlowMotionPrompt.ToString();
		V.Hint.Reset();
	}
	V.DropBack = FormatDropBack(In, Timers.DropBackHold);
	V.DropBackFill = V.DropBack.IsEmpty() ? 0.0f : FMath::Clamp(Timers.DropBackHold, 0.0f, 1.0f);
	if (Timers.bShowTiming && In.TimingGrade != ELessonTimingGrade::None)
	{
		V.Timing = LessonTiming::GradeText(In.TimingGrade);
		V.TimingGrade = In.TimingGrade;
		V.TimingAge = Timers.TimingAge;
	}
	return V;
}

// ---------------------------------------------------------------------------------------------
// Cue geometry
// ---------------------------------------------------------------------------------------------

FVector2D LessonHUD::ArcPoint(const FVector2D& Centre, float Radius, float ClockDeg, float DepthDeg)
{
	// As AKiteSurfHUD::DrawWindWindowArc places the kite: on the arc at the window edge, nearer the
	// middle the deeper it is in the window.
	const float Ring = Radius * FMath::Cos(FMath::DegreesToRadians(DepthDeg));
	const float Clock = FMath::DegreesToRadians(ClockDeg);
	return FVector2D(Centre.X + Ring * FMath::Sin(Clock), Centre.Y - Ring * FMath::Cos(Clock));
}

float LessonHUD::ElevationToClock(float ElevationDeg, int32 Side)
{
	return (Side < 0 ? -1.0f : 1.0f) * (90.0f - FMath::Clamp(ElevationDeg, 0.0f, 90.0f));
}

bool LessonHUD::ElevationBand(const FLessonObjective& Objective, float& OutMinDeg, float& OutMaxDeg)
{
	using namespace LessonHUDPrivate;
	auto Take = [&](float Min, float Max)
	{
		OutMinDeg = HasMin(Min) ? FMath::Clamp(Min, 0.0f, 90.0f) : 0.0f;
		OutMaxDeg = HasMax(Max) ? FMath::Clamp(Max, 0.0f, 90.0f) : 90.0f;
		return true;
	};
	if (Objective.Metric == ELessonMetric::KiteElevationHeld
		|| ((Objective.Metric == ELessonMetric::Channel || Objective.Metric == ELessonMetric::ChannelHeld) && Objective.Channel == ELessonChannel::KiteElevation))
	{
		return Take(Objective.Min, Objective.Max);
	}
	for (const FLessonCondition& C : Objective.Conditions)
	{
		if (C.Measure.Metric == ELessonMetric::Channel && C.Measure.Channel == ELessonChannel::KiteElevation)
		{
			return Take(C.Min, C.Max);
		}
	}
	return false;
}

TArray<FLessonArcZone> LessonHUD::ArcZones(ELessonCue Cue, const FLessonObjective* Objective, bool bSheetInStep, int32 Tack)
{
	TArray<FLessonArcZone> Zones;
	const float Side = Tack < 0 ? -1.0f : 1.0f;
	auto Add = [&Zones](float A, float B, ELessonArcZoneKind Kind)
	{
		FLessonArcZone Z;
		Z.FromClockDeg = FMath::Min(A, B);
		Z.ToClockDeg = FMath::Max(A, B);
		Z.Kind = Kind;
		Zones.Add(Z);
	};
	if (Cue == ELessonCue::WindowArc)
	{
		float MinDeg = 0.0f;
		float MaxDeg = 90.0f;
		if (Objective && ElevationBand(*Objective, MinDeg, MaxDeg))
		{
			const float Near = 90.0f - MaxDeg; // clock nearest 12
			const float Far = 90.0f - MinDeg;
			if (Near <= 0.0f)
			{
				Add(-Far, Far, ELessonArcZoneKind::Target);
			}
			else
			{
				Add(-Far, -Near, ELessonArcZoneKind::Target);
				Add(Near, Far, ELessonArcZoneKind::Target);
			}
			return Zones;
		}
		Add(-CruiseMaxDeg, -CruiseMinDeg, ELessonArcZoneKind::Cruise);
		Add(CruiseMinDeg, CruiseMaxDeg, ELessonArcZoneKind::Cruise);
		Add(-SheetInHalfClockDeg, SheetInHalfClockDeg, ELessonArcZoneKind::SheetIn);
		Add(Side * LandingFromClockDeg, Side * LandingToClockDeg, ELessonArcZoneKind::Landing);
		return Zones;
	}
	if (Cue == ELessonCue::TimingRing)
	{
		const bool bTransition = Objective && (Objective->Metric == ELessonMetric::Transition || Objective->Metric == ELessonMetric::TransitionNotPlaningSeconds
			|| Objective->Metric == ELessonMetric::TransitionSpeedKept || Objective->Metric == ELessonMetric::KiteLeadAtTransition);
		if (bSheetInStep || bTransition)
		{
			Add(-SheetInHalfClockDeg, SheetInHalfClockDeg, ELessonArcZoneKind::SheetIn);
		}
	}
	return Zones;
}

void LessonHUD::GhostTarget(const FLessonObjective& Objective, float KiteElevationDeg, float KiteClockDeg, int32 Tack, float& OutClockDeg, float& OutElevationDeg)
{
	const int32 KiteSide = FMath::Abs(KiteClockDeg) > 1.0f ? (KiteClockDeg < 0.0f ? -1 : 1) : (Tack < 0 ? -1 : 1);
	auto At = [&](float Elevation, int32 Side)
	{
		OutElevationDeg = Elevation;
		OutClockDeg = ElevationToClock(Elevation, Side);
	};
	float MinDeg = 0.0f;
	float MaxDeg = 90.0f;
	const bool bBand = ElevationBand(Objective, MinDeg, MaxDeg);
	const bool bClockNearTop = Objective.Metric == ELessonMetric::Channel && Objective.Channel == ELessonChannel::KiteClockAbs
		&& LessonHUDPrivate::HasMax(Objective.Max) && Objective.Max <= 20.0f;
	if ((bBand && MinDeg >= 75.0f) || bClockNearTop)
	{
		At(85.0f, KiteSide);
		return;
	}
	if (Objective.Metric == ELessonMetric::KiteDives || Objective.Metric == ELessonMetric::TimeToPlaning)
	{
		// The dive: down to 45 while the kite is high, then straight back up.
		At(KiteElevationDeg > 50.0f ? 45.0f : 80.0f, KiteSide);
		return;
	}
	if (bBand)
	{
		At(0.5f * (MinDeg + MaxDeg), KiteSide);
		return;
	}
	At(85.0f, KiteSide);
}

float LessonHUD::TimingRingRadius(float KiteClockDeg, float MarkerRadius)
{
	const float Away = FMath::Clamp(FMath::Abs(KiteClockDeg) / 60.0f, 0.0f, 1.0f);
	return MarkerRadius * (1.0f + 3.0f * Away);
}

float LessonHUD::ZoneAlpha(int32 BestStars)
{
	return FMath::Lerp(1.0f, 0.4f, FMath::Clamp(BestStars, 0, FLessonProgressBook::MaxStars) / float(FLessonProgressBook::MaxStars));
}

// ---------------------------------------------------------------------------------------------
// Layer
// ---------------------------------------------------------------------------------------------

void FLessonHUDLayer::Update(const ALessonDirector* Director, float DeltaSeconds, float RealDeltaSeconds)
{
	UpdateFromInput(Director ? FLessonHUDInput::FromDirector(*Director) : FLessonHUDInput(), DeltaSeconds, RealDeltaSeconds);
}

void FLessonHUDLayer::SetResetHeld(bool bHeld)
{
	if (bHeld && !bResetHeld)
	{
		// Only a press that starts with the offer on screen can take it: a reset pressed after a crash,
		// before the offer came up, stays a reset.
		bResetHoldEligible = Input.bDropBackOffered && !Input.IsResultCardUp();
		ResetHoldSeconds = 0.0f;
		bDropBackHoldDone = false;
	}
	else if (!bHeld)
	{
		bResetHoldEligible = false;
		ResetHoldSeconds = 0.0f;
	}
	bResetHeld = bHeld;
}

bool FLessonHUDLayer::ConsumeDropBackHold()
{
	if (!bResetHoldEligible || bDropBackHoldDone || ResetHoldSeconds < LessonHUD::DropBackHoldSeconds)
	{
		return false;
	}
	bDropBackHoldDone = true;
	bResetHoldEligible = false;
	ResetHoldSeconds = 0.0f;
	return true;
}

float FLessonHUDLayer::GetDropBackHoldFraction() const
{
	return bResetHoldEligible ? FMath::Clamp(ResetHoldSeconds / FMath::Max(LessonHUD::DropBackHoldSeconds, KINDA_SMALL_NUMBER), 0.0f, 1.0f) : 0.0f;
}

void FLessonHUDLayer::UpdateFromInput(const FLessonHUDInput& In, float DeltaSeconds, float RealDeltaSeconds)
{
	const float Dt = FMath::Max(DeltaSeconds, 0.0f);
	const float RealDt = RealDeltaSeconds >= 0.0f ? RealDeltaSeconds : Dt;

	// The drop-back hold: real time, while the offer shows and the press that started on it is held.
	if (bResetHeld && bResetHoldEligible && In.bDropBackOffered && !In.IsResultCardUp())
	{
		ResetHoldSeconds += RealDt;
	}
	else if (bResetHoldEligible)
	{
		// The offer went away under the press (the step moved on): nothing to take.
		bResetHoldEligible = false;
		ResetHoldSeconds = 0.0f;
	}
	const bool bNewLesson = In.LessonId != LastLessonId || In.StepIndex != LastStepIndex || (In.Phase == ELessonPhase::Intro && LastPhase != ELessonPhase::Intro);
	if (bNewLesson)
	{
		HintTimer.Reset();
		FaultRemaining = 0.0f;
	}
	if (In.LessonId != LastLessonId || In.TimingSerial < SeenTimingSerial)
	{
		// A new director, or a new run: its grades count from where it starts.
		SeenTimingSerial = In.TimingSerial;
		TimingAge = UE_BIG_NUMBER;
	}

	// The fault line: from the moment an attempt is missed, for FaultLineSeconds.
	const bool bMissed = In.Phase == ELessonPhase::Result && In.Outcome == ELessonOutcome::AttemptFailed;
	const bool bWasMissed = LastPhase == ELessonPhase::Result && LastOutcome == ELessonOutcome::AttemptFailed;
	if (bMissed && !bWasMissed)
	{
		FaultRemaining = LessonHUD::FaultLineSeconds;
	}
	else
	{
		FaultRemaining = FMath::Max(0.0f, FaultRemaining - Dt);
	}
	if (!In.IsRunning() || In.IsResultCardUp())
	{
		FaultRemaining = 0.0f;
	}

	// The hint: a held objective out of its band for a while, in a step.
	const bool bHeld = In.Phase == ELessonPhase::Step && In.bHasObjective && LessonEval::GetMetricSource(In.Objective.Metric) == ELessonMetricSource::Held;
	const bool bShowHint = HintTimer.Update(bHeld, In.bInBand, Dt);

	// The timing flash: each new grade once.
	if (In.TimingSerial != SeenTimingSerial)
	{
		SeenTimingSerial = In.TimingSerial;
		TimingAge = 0.0f;
	}
	else if (TimingAge < UE_BIG_NUMBER)
	{
		TimingAge += Dt;
	}

	FLessonHUDTimers Timers;
	Timers.bShowFault = FaultRemaining > 0.0f;
	Timers.bShowHint = bShowHint;
	Timers.bShowTiming = TimingAge < LessonHUD::TimingFlashSeconds;
	Timers.TimingAge = TimingAge;
	Timers.DropBackHold = GetDropBackHoldFraction();

	Input = In;
	View = LessonHUD::BuildView(In, Timers);
	LastPhase = In.Phase;
	LastOutcome = In.Outcome;
	LastLessonId = In.LessonId;
	LastStepIndex = In.StepIndex;
}

namespace LessonHUDStylePrivate
{
	/** The Canvas the HUD is drawing on (AHUD keeps it protected); null for another HUD class, which then draws no shapes. */
	UCanvas* CanvasOf(AHUD& HUD)
	{
		const AKiteSurfHUD* KiteHUD = Cast<AKiteSurfHUD>(&HUD);
		return KiteHUD ? KiteHUD->GetDrawCanvas() : nullptr;
	}

	/** A rounded progress bar in the riding HUD's colours. */
	void DrawProgress(AHUD& HUD, float X, float Y, float W, float H, float Fraction)
	{
		KiteHUDDraw::RoundedRect(LessonHUDStylePrivate::CanvasOf(HUD), FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H)), H * 0.5f, KiteHUDPalette::Track);
		if (Fraction > 0.0f)
		{
			KiteHUDDraw::RoundedRect(LessonHUDStylePrivate::CanvasOf(HUD), FBox2D(FVector2D(X, Y), FVector2D(X + FMath::Max(W * FMath::Clamp(Fraction, 0.0f, 1.0f), H), Y + H)), H * 0.5f, KiteHUDPalette::Accent);
		}
	}
}

namespace LessonHUDPrivate
{
	struct FPanelLine
	{
		FString Text;
		FLinearColor Ink;
		float Scale = 1.0f;
		float W = 0.0f;
		float H = 0.0f;
	};

	/** The panel's box and lines, measured: everything DrawPanel needs, and all ComputePanelBox returns. */
	struct FPanelPlan
	{
		/** The whole card, its accent stripe included. */
		FBox2D Box = FBox2D(ForceInit);
		float Ui = 1.0f;
		float Pad = 0.0f;
		float Spacing = 0.0f;
		float BarH = 0.0f;
		/** Where the text column's card starts (right of the stripe) and its width. */
		float BoxX = 0.0f;
		float BoxW = 0.0f;
		float InnerW = 0.0f;
		FLinearColor Accent = FLinearColor::White;
		TArray<FPanelLine> Lines;
		int32 BarIndex = 0;
		int32 DropBackIndex = INDEX_NONE;
	};

	/** The panel's design width and the narrowest it may get beside the touch buttons before it moves below them. */
	constexpr float PanelDesignW = 760.0f;
	constexpr float PanelMinDesignW = 380.0f;
	/** The accent stripe sticks out left of the card by this much (design px). */
	constexpr float PanelStripe = 8.0f;

	/** Fills Plan.Lines for a text column Plan.InnerW wide; returns the card's height. */
	float MeasurePanelLines(const FLessonHUDView& View, FPanelPlan& Plan, TFunctionRef<FVector2D(const FString&, float)> Measure)
	{
		Plan.Lines.Reset();
		const float Ui = Plan.Ui;
		auto Add = [&](const FString& Text, const FLinearColor& Ink, float Scale)
		{
			if (Text.IsEmpty())
			{
				return;
			}
			FPanelLine& L = Plan.Lines.AddDefaulted_GetRef();
			L.Text = Text;
			L.Ink = Ink;
			L.Scale = Scale * Ui;
			FVector2D Size = Measure(L.Text, L.Scale);
			// Shrink a line that would overflow the box rather than spill out of it.
			if (Size.X > Plan.InnerW && Size.X > 0.0)
			{
				L.Scale *= Plan.InnerW / static_cast<float>(Size.X);
				Size = Measure(L.Text, L.Scale);
			}
			L.W = static_cast<float>(Size.X);
			L.H = static_cast<float>(Size.Y);
		};
		const bool bFault = !View.Fault.IsEmpty();
		Plan.Accent = bFault ? FLinearColor(1.0f, 0.35f, 0.35f) : (View.Glyph.IsEmpty() ? FLinearColor(1.0f, 0.85f, 0.2f) : FLinearColor(0.2f, 0.85f, 1.0f));
		Add(View.Header, Plan.Accent, 0.95f);
		if (View.bSlowMotion)
		{
			// The decision point's one prompt, large and gold while time is slowed.
			Add(View.Prompt, FLinearColor(1.0f, 0.82f, 0.2f), 2.0f);
		}
		else
		{
			Add(View.Prompt, bFault ? FLinearColor(0.75f, 0.8f, 0.85f) : FLinearColor::White, 1.4f);
		}
		Add(View.Glyph, FLinearColor(1.0f, 0.85f, 0.2f), 1.05f);
		Add(View.Fault, FLinearColor(1.0f, 0.45f, 0.35f), 1.3f);
		Plan.BarIndex = Plan.Lines.Num();
		Add(View.Progress, FLinearColor(0.8f, 0.9f, 1.0f), 0.95f);
		Add(View.Hint, FLinearColor(1.0f, 0.7f, 0.25f), 1.1f);
		Plan.DropBackIndex = View.DropBack.IsEmpty() ? INDEX_NONE : Plan.Lines.Num();
		Add(View.DropBack, FLinearColor(0.55f, 0.9f, 1.0f), 1.05f);

		float ContentH = 0.0f;
		for (const FPanelLine& L : Plan.Lines)
		{
			ContentH += L.H + Plan.Spacing;
		}
		ContentH += Plan.BarH + Plan.Spacing;
		return ContentH + 2.0f * Plan.Pad - Plan.Spacing;
	}

	/** Places and measures the panel; false when there is none. */
	bool PlanPanel(const FLessonHUDView& View, const FKiteHUDLayout& Layout, float Top, TFunctionRef<FVector2D(const FString&, float)> Measure, FPanelPlan& Plan)
	{
		if (!View.bPanel)
		{
			return false;
		}
		Plan.Ui = UiScale(static_cast<float>(Layout.Screen.Y));
		const float Ui = Plan.Ui;
		Plan.Pad = 14.0f * Ui;
		Plan.Spacing = 6.0f * Ui;
		Plan.BarH = 7.0f * Ui;
		const float Stripe = PanelStripe * Ui;
		const float DesiredW = PanelDesignW * Ui + Stripe;

		// Measured at the full width first; then placed in the free band between the HUD's gauge columns,
		// clear of the touch buttons, and measured again at the width it got (lines only shrink, so the
		// height can only drop and the box stays inside the span it was placed for).
		Plan.InnerW = DesiredW - Stripe - 2.0f * Plan.Pad;
		const float FullH = MeasurePanelLines(View, Plan, Measure);
		Plan.Box = Layout.PlaceCentred(Top, DesiredW, FullH, PanelMinDesignW * Ui + Stripe);
		Plan.BoxX = static_cast<float>(Plan.Box.Min.X) + Stripe;
		Plan.BoxW = static_cast<float>(Plan.Box.Max.X) - Plan.BoxX;
		Plan.InnerW = FMath::Max(Plan.BoxW - 2.0f * Plan.Pad, 1.0f);
		const float H = MeasurePanelLines(View, Plan, Measure);
		Plan.Box.Max.Y = Plan.Box.Min.Y + H;
		return true;
	}
}

FBox2D FLessonHUDLayer::ComputePanelBox(const FKiteHUDLayout& Layout, float Top, TFunctionRef<FVector2D(const FString&, float)> Measure) const
{
	LessonHUDPrivate::FPanelPlan Plan;
	return LessonHUDPrivate::PlanPanel(View, Layout, Top, Measure, Plan) ? Plan.Box : FBox2D(ForceInit);
}

float FLessonHUDLayer::DrawPanel(AHUD& HUD, const FKiteHUDLayout& Layout, float Top) const
{
	using namespace LessonHUDPrivate;
	FPanelPlan Plan;
	auto Measure = [&HUD](const FString& Text, float Scale)
	{
		float W = 0.0f;
		float H = 0.0f;
		HUD.GetTextSize(Text, W, H, nullptr, Scale);
		return FVector2D(W, H);
	};
	if (!PlanPanel(View, Layout, Top, Measure, Plan))
	{
		return Top;
	}
	const float Ui = Plan.Ui;
	const float Pad = Plan.Pad;
	const float Spacing = Plan.Spacing;
	const float BarH = Plan.BarH;
	const float BoxX = Plan.BoxX;
	const float BoxW = Plan.BoxW;
	const float InnerW = Plan.InnerW;
	const FLinearColor Accent = Plan.Accent;
	const TArray<FPanelLine>& Lines = Plan.Lines;
	const int32 BarIndex = Plan.BarIndex;
	const int32 DropBackIndex = Plan.DropBackIndex;
	Top = static_cast<float>(Plan.Box.Min.Y);
	const float BoxH = static_cast<float>(Plan.Box.GetSize().Y);
	// A glass card in the riding HUD's style (UI/KiteSurfHUDStyle.h), the lesson's accent down its side.
	KiteHUDDraw::Panel(LessonHUDStylePrivate::CanvasOf(HUD), Plan.Box, Ui, KiteHUDPalette::GlassStrong, FLinearColor(Accent.R, Accent.G, Accent.B, 0.9f));

	float Y = Top + Pad;
	for (int32 I = 0; I < Lines.Num(); ++I)
	{
		if (I == BarIndex)
		{
			// The progress bar sits above its numbers.
			LessonHUDStylePrivate::DrawProgress(HUD, BoxX + Pad, Y, InnerW, BarH, View.ProgressFraction);
			Y += BarH + Spacing;
		}
		const FPanelLine& L = Lines[I];
		if (I == DropBackIndex && View.DropBackFill > 0.0f)
		{
			// The hold fills the line from the left.
			KiteHUDDraw::RoundedRect(LessonHUDStylePrivate::CanvasOf(HUD), FBox2D(FVector2D(BoxX + Pad - 4.0f * Ui, Y - 1.0f * Ui), FVector2D(BoxX + Pad - 4.0f * Ui + (L.W + 8.0f * Ui) * View.DropBackFill, Y + L.H + 1.0f * Ui)), 4.0f * Ui, FLinearColor(0.2f, 0.6f, 0.9f, 0.45f));
		}
		HUD.DrawText(L.Text, L.Ink, BoxX + Pad, Y, nullptr, L.Scale);
		Y += L.H + Spacing;
	}
	if (BarIndex >= Lines.Num())
	{
		LessonHUDStylePrivate::DrawProgress(HUD, BoxX + Pad, Y, InnerW, BarH, View.ProgressFraction);
	}
	float Bottom = Top + BoxH;

	// The timing grade, under the panel: it pops in large and settles, then fades.
	if (!View.Timing.IsEmpty())
	{
		const float Pop = 1.0f + 0.5f * FMath::Clamp(1.0f - View.TimingAge / 0.15f, 0.0f, 1.0f);
		const float Alpha = FMath::Clamp((LessonHUD::TimingFlashSeconds - View.TimingAge) / 0.3f, 0.0f, 1.0f);
		const float Scale = 2.0f * Ui * Pop;
		float W = 0.0f;
		float H = 0.0f;
		HUD.GetTextSize(View.Timing, W, H, nullptr, Scale);
		const float TX = BoxX + BoxW * 0.5f - W * 0.5f;
		const float TY = Bottom + 8.0f * Ui;
		{
			const FBox2D Pill(FVector2D(TX - 16.0f * Ui, TY - 4.0f * Ui), FVector2D(TX + W + 16.0f * Ui, TY + H + 4.0f * Ui));
			KiteHUDDraw::RoundedRect(LessonHUDStylePrivate::CanvasOf(HUD), Pill, Pill.GetSize().Y * 0.5f, FLinearColor(0.01f, 0.035f, 0.07f, 0.66f * Alpha));
		}
		HUD.DrawText(View.Timing, TimingColor(View.TimingGrade, Alpha), TX, TY, nullptr, Scale);
		Bottom = TY + H + 4.0f * Ui;
	}
	return Bottom;
}

namespace LessonHUDPrivate
{
	struct FCardLine
	{
		FString Text;
		FLinearColor Ink = FLinearColor::White;
		float Scale = 1.0f;
		float W = 0.0f;
		float H = 0.0f;
		bool bStars = false;
		/** Top of the line (Canvas px), once placed. */
		float Y = 0.0f;
	};

	/** A card button's label and key, measured. */
	struct FCardButtonText
	{
		float LabelSize = 0.0f;
		float HintSize = 0.0f;
		FVector2D Label = FVector2D::ZeroVector;
		FVector2D Hint = FVector2D::ZeroVector;
		float Gap = 0.0f;
	};

	/** Everything DrawResultCard needs, and what ComputeResultCard returns. */
	struct FCardPlan
	{
		FLessonCardGeometry Geometry;
		float Ui = 1.0f;
		float CentreX = 0.0f;
		FLinearColor Accent = FLinearColor::White;
		TArray<FCardLine> Lines;
		TArray<FCardButtonText> ButtonText;
	};

	FCardButtonText MeasureCardButton(const FLessonCardButton& Button, float LabelSize)
	{
		FCardButtonText T;
		T.LabelSize = LabelSize;
		T.HintSize = FMath::RoundToFloat(LabelSize * 0.78f);
		T.Label = KiteHUDDraw::TextSize(Button.Label, T.LabelSize, EKiteHUDFont::Bold);
		if (!Button.KeyHint.IsEmpty())
		{
			T.Hint = KiteHUDDraw::TextSize(Button.KeyHint, T.HintSize, EKiteHUDFont::Regular);
			T.Gap = 0.45f * LabelSize;
		}
		return T;
	}

	bool PlanResultCard(const FLessonHUDView& View, const FKiteHUDLayout& Layout, float Top, float MinButtonHeight, TFunctionRef<FVector2D(const FString&, float)> Measure, FCardPlan& Plan)
	{
		if (!View.bResultCard)
		{
			return false;
		}
		const float ScreenW = static_cast<float>(Layout.Screen.X);
		const float ScreenH = static_cast<float>(Layout.Screen.Y);
		const float Ui = UiScale(ScreenH);
		Plan.Ui = Ui;
		const FLinearColor Gold(1.0f, 0.85f, 0.2f);
		Plan.Accent = View.bPassed ? Gold : FLinearColor(1.0f, 0.4f, 0.35f);
		const float Pad = 26.0f * Ui;
		const float Spacing = 10.0f * Ui;

		// The buttons: one size of label, padded into pills at least MinButtonHeight tall.
		const float ButtonH = FMath::Max(MinButtonHeight, Layout.Px(LessonHUD::CardButtonDesignHeight));
		const float LabelSize = FMath::RoundToFloat(FMath::Clamp(ButtonH * 0.36f, Layout.Type(KiteHUDType::Caption), Layout.Type(KiteHUDType::Title)));
		const float ButtonPadX = 0.7f * ButtonH;
		const float ButtonGap = 0.25f * ButtonH;
		TArray<float> ButtonW;
		Plan.ButtonText.Reset();
		for (const FLessonCardButton& B : View.CardButtons)
		{
			const FCardButtonText T = MeasureCardButton(B, LabelSize);
			Plan.ButtonText.Add(T);
			ButtonW.Add(FMath::Max(static_cast<float>(T.Label.X + T.Gap + T.Hint.X) + 2.0f * ButtonPadX, 2.4f * ButtonH));
		}

		// The free band at the card's height (clear of the touch buttons): the card is never wider.
		const FVector2D Band = Layout.CentreBand(Top, Top + 0.5f * ScreenH);
		const float BandW = FMath::Max(static_cast<float>(Band.Y - Band.X), 200.0f * Ui);
		const float MaxInner = FMath::Max(BandW - 2.0f * Pad, 1.0f);

		// Rows of buttons: as many to a row as fit in the band.
		TArray<TArray<int32>> Rows;
		float RowsW = 0.0f;
		{
			TArray<int32> Row;
			float W = 0.0f;
			for (int32 I = 0; I < ButtonW.Num(); ++I)
			{
				const float Add = (Row.Num() > 0 ? ButtonGap : 0.0f) + ButtonW[I];
				if (Row.Num() > 0 && W + Add > MaxInner)
				{
					Rows.Add(Row);
					RowsW = FMath::Max(RowsW, W);
					Row.Reset();
					W = 0.0f;
				}
				W += (Row.Num() > 0 ? ButtonGap : 0.0f) + ButtonW[I];
				Row.Add(I);
			}
			if (Row.Num() > 0)
			{
				Rows.Add(Row);
				RowsW = FMath::Max(RowsW, W);
			}
		}

		// The text lines, shrunk where they would overflow the band.
		Plan.Lines.Reset();
		auto Add = [&](const FString& Text, const FLinearColor& Ink, float Scale, bool bStars = false)
		{
			if (Text.IsEmpty())
			{
				return;
			}
			FCardLine& L = Plan.Lines.AddDefaulted_GetRef();
			L.Text = Text;
			L.Ink = Ink;
			L.Scale = Scale * Ui;
			L.bStars = bStars;
			if (bStars)
			{
				L.W = 3.0f * 56.0f * Ui;
				L.H = 50.0f * Ui;
				return;
			}
			FVector2D Size = Measure(L.Text, L.Scale);
			if (Size.X > MaxInner && Size.X > 0.0)
			{
				L.Scale *= MaxInner / static_cast<float>(Size.X);
				Size = Measure(L.Text, L.Scale);
			}
			L.W = static_cast<float>(Size.X);
			L.H = static_cast<float>(Size.Y);
		};
		Add(View.CardTitle, Plan.Accent, 1.8f);
		Add(View.CardLesson, FLinearColor::White, 1.3f);
		Add(View.CardStarsText, Gold, 1.0f, true);
		Add(View.CardResult, FLinearColor(0.85f, 0.9f, 0.95f), 1.2f);
		Add(View.CardBest, FLinearColor(0.55f, 0.9f, 1.0f), 1.1f);
		Add(View.CardNextStar, FLinearColor(0.8f, 0.85f, 0.9f), 1.0f);
		// No CardActions line: the buttons below say it, each with its key.

		float TextW = 0.0f;
		float TextH = 0.0f;
		for (const FCardLine& L : Plan.Lines)
		{
			TextW = FMath::Max(TextW, L.W);
			TextH += L.H + Spacing;
		}
		const float ButtonsTop = TextH + 6.0f * Ui;
		const float ButtonsH = Rows.Num() * ButtonH + FMath::Max(Rows.Num() - 1, 0) * ButtonGap;
		const float InnerW = FMath::Min(FMath::Max(TextW, RowsW), MaxInner);
		const float InnerH = ButtonsTop + ButtonsH;
		const float CardW = InnerW + 2.0f * Pad;
		const float CardH = InnerH + 2.0f * Pad;

		// Down from Top, but up again if it would run off the bottom; centred in the band.
		const float Bottom = ScreenH - Layout.Px(8.0f);
		const float CardTop = FMath::Max(FMath::Min(Top, Bottom - CardH), FMath::Min(Layout.TopY, Top));
		const FVector2D CardBand = Layout.CentreBand(CardTop, CardTop + CardH);
		const float CardBandW = FMath::Max(static_cast<float>(CardBand.Y - CardBand.X), CardW);
		const float CardX = FMath::Clamp(ScreenW * 0.5f - CardW * 0.5f, static_cast<float>(CardBand.X), static_cast<float>(CardBand.X) + CardBandW - CardW);
		Plan.CentreX = CardX + CardW * 0.5f;
		Plan.Geometry.Card = FBox2D(FVector2D(CardX, CardTop), FVector2D(CardX + CardW, CardTop + CardH));

		float Y = CardTop + Pad;
		for (FCardLine& L : Plan.Lines)
		{
			L.Y = Y;
			Y += L.H + Spacing;
		}
		Plan.Geometry.Buttons.SetNum(View.CardButtons.Num());
		float RowY = CardTop + Pad + ButtonsTop;
		for (const TArray<int32>& Row : Rows)
		{
			float W = 0.0f;
			for (int32 K = 0; K < Row.Num(); ++K)
			{
				W += (K > 0 ? ButtonGap : 0.0f) + ButtonW[Row[K]];
			}
			// A row wider than the card (a single long button in a narrow band) is squeezed to fit.
			const float Squeeze = W > InnerW ? InnerW / W : 1.0f;
			float X = Plan.CentreX - 0.5f * W * Squeeze;
			for (const int32 I : Row)
			{
				const float BW = ButtonW[I] * Squeeze;
				Plan.Geometry.Buttons[I] = FBox2D(FVector2D(X, RowY), FVector2D(X + BW, RowY + ButtonH));
				X += BW + ButtonGap * Squeeze;
			}
			RowY += ButtonH + ButtonGap;
		}
		return true;
	}
}

FLessonCardGeometry FLessonHUDLayer::ComputeResultCard(const FKiteHUDLayout& Layout, float Top, float MinButtonHeight, TFunctionRef<FVector2D(const FString&, float)> Measure) const
{
	LessonHUDPrivate::FCardPlan Plan;
	return LessonHUDPrivate::PlanResultCard(View, Layout, Top, MinButtonHeight, Measure, Plan) ? Plan.Geometry : FLessonCardGeometry();
}

FLessonCardGeometry FLessonHUDLayer::DrawResultCard(AHUD& HUD, const FKiteHUDLayout& Layout, float Top, float MinButtonHeight, TConstArrayView<bool> Pressed) const
{
	using namespace LessonHUDPrivate;
	FCardPlan Plan;
	auto Measure = [&HUD](const FString& Text, float Scale)
	{
		float W = 0.0f;
		float H = 0.0f;
		HUD.GetTextSize(Text, W, H, nullptr, Scale);
		return FVector2D(W, H);
	};
	if (!PlanResultCard(View, Layout, Top, MinButtonHeight, Measure, Plan))
	{
		return FLessonCardGeometry();
	}
	UCanvas* Canvas = LessonHUDStylePrivate::CanvasOf(HUD);
	const float Ui = Plan.Ui;
	const FLinearColor Gold(1.0f, 0.85f, 0.2f);
	const FLinearColor& Accent = Plan.Accent;
	KiteHUDDraw::Panel(Canvas, Plan.Geometry.Card, Ui, FLinearColor(0.01f, 0.03f, 0.07f, 0.84f), FLinearColor(Accent.R, Accent.G, Accent.B, 0.9f));
	for (const FCardLine& L : Plan.Lines)
	{
		if (L.bStars)
		{
			const float R = 22.0f * Ui;
			const float Step = 56.0f * Ui;
			for (int32 I = 0; I < FLessonProgressBook::MaxStars; ++I)
			{
				const FVector2D C(Plan.CentreX + (I - 1) * Step, L.Y + L.H * 0.5f);
				const bool bFilled = I < View.CardStars;
				DrawStar(HUD, C, R, bFilled, bFilled ? Gold : FLinearColor(0.45f, 0.5f, 0.55f, 0.9f));
			}
		}
		else
		{
			HUD.DrawText(L.Text, L.Ink, Plan.CentreX - L.W * 0.5f, L.Y, nullptr, L.Scale);
		}
	}

	// The buttons: pills in the menus' look, the primary gold, the rest glass; pressed ones sink a little.
	for (int32 I = 0; I < View.CardButtons.Num() && I < Plan.Geometry.Buttons.Num(); ++I)
	{
		const FLessonCardButton& B = View.CardButtons[I];
		const FCardButtonText& T = Plan.ButtonText[I];
		const bool bDown = Pressed.IsValidIndex(I) && Pressed[I];
		FBox2D Box = Plan.Geometry.Buttons[I];
		if (bDown)
		{
			Box = Box.ExpandBy(-0.04 * Box.GetSize().Y);
		}
		const float Radius = static_cast<float>(Box.GetSize().Y) * 0.5f;
		const FLinearColor Fill = B.bPrimary
			? (bDown ? FLinearColor(0.85f, 0.68f, 0.18f, 1.0f) : KiteHUDPalette::Gold)
			: (bDown ? FLinearColor(1.0f, 1.0f, 1.0f, 0.34f) : FLinearColor(1.0f, 1.0f, 1.0f, 0.16f));
		if (!B.bPrimary)
		{
			// A soft rim so a glass pill reads as a button over the card.
			KiteHUDDraw::RoundedRect(Canvas, Box.ExpandBy(1.5 * Ui), Radius + 1.5f * Ui, FLinearColor(1.0f, 1.0f, 1.0f, 0.28f));
			KiteHUDDraw::RoundedRect(Canvas, Box, Radius, FLinearColor(0.02f, 0.06f, 0.11f, 0.9f));
		}
		KiteHUDDraw::RoundedRect(Canvas, Box, Radius, Fill);
		const FLinearColor Ink = B.bPrimary ? FLinearColor(0.06f, 0.05f, 0.02f, 1.0f) : KiteHUDPalette::Ink;
		const FLinearColor HintInk = B.bPrimary ? FLinearColor(0.2f, 0.16f, 0.05f, 0.85f) : KiteHUDPalette::InkDim;
		const float TotalW = static_cast<float>(T.Label.X + T.Gap + T.Hint.X);
		const FVector2D C = Box.GetCenter();
		const float X = static_cast<float>(C.X) - 0.5f * TotalW;
		KiteHUDDraw::Text(Canvas, B.Label, FVector2D(X, C.Y - 0.5 * T.Label.Y), T.LabelSize, EKiteHUDFont::Bold, Ink, EKiteHUDAlign::Left, !B.bPrimary);
		if (!B.KeyHint.IsEmpty())
		{
			KiteHUDDraw::Text(Canvas, B.KeyHint, FVector2D(X + T.Label.X + T.Gap, C.Y - 0.5 * T.Hint.Y), T.HintSize, EKiteHUDFont::Regular, HintInk, EKiteHUDAlign::Left, false);
		}
	}
	return Plan.Geometry;
}

void FLessonHUDLayer::DrawArcCue(AHUD& HUD, const FVector2D& Centre, float Radius) const
{
	using namespace LessonHUDPrivate;
	if (!View.bPanel || Input.Phase == ELessonPhase::Intro)
	{
		return;
	}
	const float Alpha = LessonHUD::ZoneAlpha(Input.BestStars);
	const TArray<FLessonArcZone> Zones = LessonHUD::ArcZones(Input.Cue, Input.bHasObjective ? &Input.Objective : nullptr, Input.bSheetInStep, Input.Tack);
	for (const FLessonArcZone& Z : Zones)
	{
		DrawArcBand(HUD, Centre, Radius + 5.0f, Z.FromClockDeg, Z.ToClockDeg, ZoneColor(Z.Kind, Alpha), 6.0f);
	}
	const FVector2D Kite = LessonHUD::ArcPoint(Centre, Radius, Input.KiteClockDeg, Input.KiteDepthDeg);

	if (Input.Cue == ELessonCue::GhostKite && Input.bHasObjective)
	{
		// A translucent kite at the target: a C-shaped canopy of lines over a short bridle.
		float Clock = 0.0f;
		float Elevation = 85.0f;
		LessonHUD::GhostTarget(Input.Objective, Input.KiteElevationDeg, Input.KiteClockDeg, Input.Tack, Clock, Elevation);
		const FVector2D G = LessonHUD::ArcPoint(Centre, Radius, Clock);
		const FVector2D Out = (G - Centre).GetSafeNormal();
		const FVector2D Across(-Out.Y, Out.X);
		const FLinearColor Ghost(0.85f, 0.95f, 1.0f, 0.55f);
		const float Span = 13.0f;
		FVector2D Prev = G - Across * Span;
		for (int32 I = 1; I <= 8; ++I)
		{
			const float T = -1.0f + 2.0f * I / 8.0f;
			const FVector2D P = G + Across * (Span * T) + Out * (5.0f * (1.0f - T * T));
			HUD.DrawLine(Prev.X, Prev.Y, P.X, P.Y, Ghost, 4.0f);
			Prev = P;
		}
		const FVector2D Bridle = G - Out * 12.0f;
		HUD.DrawLine(G.X - Across.X * Span, G.Y - Across.Y * Span, Bridle.X, Bridle.Y, FLinearColor(0.85f, 0.95f, 1.0f, 0.35f), 1.0f);
		HUD.DrawLine(G.X + Across.X * Span, G.Y + Across.Y * Span, Bridle.X, Bridle.Y, FLinearColor(0.85f, 0.95f, 1.0f, 0.35f), 1.0f);
		// A dotted guide from the kite to the ghost.
		for (float T = 0.1f; T < 0.95f; T += 0.15f)
		{
			const FVector2D P = FMath::Lerp(Kite, G, T);
			HUD.DrawRect(FLinearColor(0.85f, 0.95f, 1.0f, 0.4f), P.X - 1.5f, P.Y - 1.5f, 3.0f, 3.0f);
		}
	}

	if (Input.Cue == ELessonCue::TimingRing)
	{
		// A ring around the kite marker that closes as the kite nears 12, green inside the 12 band.
		const float Ring = LessonHUD::TimingRingRadius(Input.KiteClockDeg, 9.0f);
		const bool bOn = FMath::Abs(Input.KiteClockDeg) <= LessonHUD::SheetInHalfClockDeg;
		const FLinearColor Ink = bOn ? FLinearColor(0.35f, 1.0f, 0.45f, 0.95f) : FLinearColor(1.0f, 0.85f, 0.2f, 0.85f);
		const int32 Segments = 24;
		for (int32 I = 0; I < Segments; ++I)
		{
			const float A0 = 2.0f * UE_PI * I / Segments;
			const float A1 = 2.0f * UE_PI * (I + 1) / Segments;
			HUD.DrawLine(Kite.X + Ring * FMath::Cos(A0), Kite.Y + Ring * FMath::Sin(A0), Kite.X + Ring * FMath::Cos(A1), Kite.Y + Ring * FMath::Sin(A1), Ink, 2.0f);
		}
	}
}

void FLessonHUDLayer::DrawSpeedBand(AHUD& HUD, float X, float Y, float Width) const
{
	using namespace LessonHUDPrivate;
	if (!View.bPanel || Input.Cue != ELessonCue::SpeedBand || !Input.bHasObjective)
	{
		return;
	}
	const float Min = HasMin(Input.Objective.Min) ? Input.Objective.Min : 0.0f;
	const float Max = HasMax(Input.Objective.Max) ? Input.Objective.Max : Min * 1.5f;
	const float Range = FMath::Max3(Max * 1.5f, Min + 2.0f, 6.0f);
	const float H = 58.0f;
	KiteHUDDraw::Panel(LessonHUDStylePrivate::CanvasOf(HUD), FBox2D(FVector2D(X, Y), FVector2D(X + Width, Y + H)), 0.8f, KiteHUDPalette::GlassStrong);
	const bool bIn = Input.SpeedMS >= Min && Input.SpeedMS <= Max;
	HUD.DrawText(FString::Printf(TEXT("TARGET SPEED  %.1f - %.1f kn"), Min / MSPerKnot, Max / MSPerKnot), FLinearColor(1.0f, 0.85f, 0.2f), X + 10.0f, Y + 5.0f, nullptr, 1.0f);
	HUD.DrawText(FString::Printf(TEXT("%.1f kn"), Input.SpeedMS / MSPerKnot), bIn ? FLinearColor(0.4f, 1.0f, 0.5f) : FLinearColor(1.0f, 0.6f, 0.2f), X + Width - 70.0f, Y + 5.0f, nullptr, 1.0f);
	const float TrackX = X + 10.0f;
	const float TrackW = Width - 20.0f;
	const float TrackY = Y + 32.0f;
	KiteHUDDraw::RoundedRect(LessonHUDStylePrivate::CanvasOf(HUD), FBox2D(FVector2D(TrackX, TrackY), FVector2D(TrackX + TrackW, TrackY + 12.0f)), 6.0f, KiteHUDPalette::Track);
	KiteHUDDraw::RoundedRect(LessonHUDStylePrivate::CanvasOf(HUD), FBox2D(FVector2D(TrackX + TrackW * Min / Range, TrackY), FVector2D(TrackX + TrackW * Max / Range, TrackY + 12.0f)), 6.0f, KiteHUDPalette::Fade(KiteHUDPalette::Good, 0.7f));
	const float NeedleX = TrackX + TrackW * FMath::Clamp(Input.SpeedMS / Range, 0.0f, 1.0f);
	KiteHUDDraw::Line(LessonHUDStylePrivate::CanvasOf(HUD), FVector2D(NeedleX, TrackY - 4.0f), FVector2D(NeedleX, TrackY + 16.0f), 4.0f, KiteHUDPalette::Ink, true);
}
