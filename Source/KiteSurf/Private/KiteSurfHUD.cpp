#include "KiteSurfHUD.h"
#include "KiteSurfUnits.h"
#include "KiteRiderPawn.h"
#include "BoardMovementComponent.h"
#include "KiteComponent.h"
#include "Tricks/TrickTrackerComponent.h"
#include "Tricks/TrickRecognition.h"
#include "Tricks/TrickNaming.h"
#include "Tricks/SessionScoring.h"
#include "Tricks/TrickSessionSubsystem.h"
#include "Tricks/FreestyleHeatSubsystem.h"
#include "WindComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "GameFramework/PlayerController.h"
#include "UI/KiteSurfPauseMenuWidget.h"
#include "UI/KiteSurfGameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Blueprint/UserWidget.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/PlayerState.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "InputAction.h"
#include "Career/CareerCards.h"
#include "Engine/Texture2D.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerRules.h"
#include "Career/CareerSessionDirector.h"
#include "Career/CareerSubsystem.h"
#include "School/LessonDirector.h"
#include "School/LessonSubsystem.h"
#include "School/SchoolOnboarding.h"
#include "UI/KiteSurfTouchControls.h"
#include "UI/KiteSurfInputHints.h"
#include "UI/KiteSurfMenuLayout.h"
#include "School/LessonCardInput.h"
#include "Engine/GameViewportClient.h"
#include "HAL/IConsoleManager.h"

namespace KiteSurfHUDPrivate
{
	/** Where the chip row under the power ring starts, below the ring (design px). */
	constexpr float PowerChipRowOffset = 18.0f;

	TAutoConsoleVariable<int32> CVarHUDDebug(
		TEXT("kitesurf.HUD.Debug"),
		0,
		TEXT("The riding HUD's debug overlay: the frame rate and raw telemetry (state, heading, line tension, bar and steer, window angles). 0 off (default), 1 on."),
		ECVF_Default);
	TAutoConsoleVariable<int32> CVarHUDTouchLayout(
		TEXT("kitesurf.HUD.TouchLayout"),
		-1,
		TEXT("The riding HUD's touch layout, drawn larger with the bottom corners left free for touch controls: 1 on, 0 off, -1 by platform (on for iOS and Android)."),
		ECVF_Default);
	TAutoConsoleVariable<float> CVarHUDScale(
		TEXT("kitesurf.HUD.Scale"),
		1.0f,
		TEXT("Scales the riding HUD, 0.5 to 2 (1 by default)."),
		ECVF_Default);
	TAutoConsoleVariable<int32> CVarHUDCareerCardPreview(
		TEXT("kitesurf.HUD.CareerCardPreview"),
		0,
		TEXT("Draws a sample career results card over the ride, for checking its layout on a screen size: 1 the fullest card (three jumps, a tier change, Brock's bar), 2 that with a crew line, 0 off (default)."),
		ECVF_Default);

	/** The sample results card kitesurf.HUD.CareerCardPreview draws (the one KiteSurf.HUD.CareerRowAndCardClearTouchControls checks). */
	FCareerHUDView SampleCareerCard(bool bCrewLine)
	{
		FCareerHUDInput In;
		In.Phase = ECareerSessionPhase::Finished;
		In.StopTitle = TEXT("Mirror Lagoon");
		In.SessionTitle = TEXT("Something with a grab");
		In.BatterySeconds = 150.0f;
		In.Score = 112.3f;
		const TCHAR* Titles[] = { TEXT("Jump 3 m"), TEXT("Any grab"), TEXT("Hold a grab 1.5 s"), TEXT("Three different grabs in one battery"), TEXT("Beat Brock's clip") };
		const ECareerTier Tiers[] = { ECareerTier::WarmUp, ECareerTier::WarmUp, ECareerTier::Solid, ECareerTier::Solid, ECareerTier::Sick };
		for (int32 I = 0; I < 5; ++I)
		{
			FCareerHUDGoal& G = In.Goals.AddDefaulted_GetRef();
			G.Id = FName(*FString::Printf(TEXT("G%d"), I));
			G.Title = Titles[I];
			G.Tier = Tiers[I];
			G.bBanked = G.bBankedThisRun = I < 4;
		}
		In.CountingJumps = { TEXT("Backside 1 to blind  12.4 m  48.1"), TEXT("Back roll Indy  9.8 m  36.0"), TEXT("Front roll  8.1 m  28.2") };
		In.bNewBest = true;
		In.FollowersBefore = 11980;
		In.FollowersNow = 13500;
		In.TierBefore = TEXT("Gustline flow rider");
		In.TierNow = TEXT("Gustline team");
		In.bHasRival = true;
		In.RivalValue = 75.0f;
		In.RivalUnit = TEXT("pts");
		In.bHasNext = true;
		if (bCrewLine)
		{
			In.CharacterName = TEXT("Coco");
			In.CharacterLine = TEXT("Golden. Somebody frame that, and get Brock to watch it twice.");
		}
		return CareerHUD::BuildView(In, 10.0f);
	}
}

AKiteSurfHUD::AKiteSurfHUD()
{
}

void AKiteSurfHUD::TogglePauseMenu()
{
	// On a lesson's result card the pause key is "Lesson menu": the School menu takes it when it is
	// there (S5); otherwise the pause menu opens as usual. Not the touch controls' II: it pauses, and the
	// card has its own LESSON MENU button (the pause menu has RETRY LESSON and LESSON MENU too).
	if (!ActivePauseMenuWidget && LessonHUD::PauseOnCardOpensLessonMenu(KiteInputHints::Get(GetWorld())) && HandleLessonAction(ELessonHUDAction::Menu))
	{
		return;
	}
	UWorld* World = GetWorld();
	const bool bHasViewport = World && World->GetGameViewport() != nullptr;
	if (ActivePauseMenuWidget && (!bHasViewport || ActivePauseMenuWidget->IsInViewport()))
	{
		HidePauseMenu();
	}
	else
	{
		ShowPauseMenu();
	}
}

void AKiteSurfHUD::ShowPauseMenu()
{
	UWorld* World = GetWorld();
	APlayerController* PC = GetOwningPlayerController();
	if (!World || !PC)
	{
		return;
	}
	TSubclassOf<UKiteSurfPauseMenuWidget> ClassToSpawn = PauseMenuWidgetClass ? PauseMenuWidgetClass : TSubclassOf<UKiteSurfPauseMenuWidget>(UKiteSurfPauseMenuWidget::StaticClass());
	ActivePauseMenuWidget = PC->IsLocalPlayerController()
		? CreateWidget<UKiteSurfPauseMenuWidget>(PC, ClassToSpawn)
		: CreateWidget<UKiteSurfPauseMenuWidget>(World, ClassToSpawn);
	if (!ActivePauseMenuWidget)
	{
		return;
	}
	if (World->GetGameViewport() != nullptr)
	{
		ActivePauseMenuWidget->AddToViewport(100);
	}
	if (!UGameplayStatics::SetGamePaused(World, true))
	{
		if (AWorldSettings* WS = World->GetWorldSettings())
		{
			if (!PC->PlayerState)
			{
				APlayerState* PS = World->SpawnActor<APlayerState>();
				PC->SetPlayerState(PS);
			}
			if (PC->PlayerState)
			{
				WS->SetPauserPlayerState(PC->PlayerState);
			}
		}
	}
	PC->bShowMouseCursor = true;
	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(ActivePauseMenuWidget->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(InputMode);
	ActivePauseMenuWidget->FocusFirst();
}

void AKiteSurfHUD::HidePauseMenu()
{
	if (ActivePauseMenuWidget)
	{
		UKiteSurfPauseMenuWidget* WidgetToClose = ActivePauseMenuWidget;
		ActivePauseMenuWidget = nullptr;
		WidgetToClose->OnResumeClicked();
	}
}

float AKiteSurfHUD::CmPerSecToKnots(float SpeedCmPerSec)
{
	return KiteUnits::CmSToKnots(SpeedCmPerSec);
}

float AKiteSurfHUD::KnotsToCmPerSec(float Knots)
{
	return KiteUnits::KnotsToCmS(Knots);
}

FString AKiteSurfHUD::FormatJumpLive(float HeightCm, float DistanceCm, float AirSeconds)
{
	return FString::Printf(TEXT("%.1f m high   %.0f m far   %.1f s"), KiteUnits::CmToM(HeightCm), KiteUnits::CmToM(DistanceCm), AirSeconds);
}

FString AKiteSurfHUD::FormatJumpResult(float ApexCm, float DistanceCm, float AirSeconds)
{
	return FString::Printf(TEXT("JUMP  %.1f m high   %.0f m far   %.1f s"), KiteUnits::CmToM(ApexCm), KiteUnits::CmToM(DistanceCm), AirSeconds);
}

void AKiteSurfHUD::UpdateJumpReadout(const UBoardMovementComponent* Board, float DeltaTime)
{
	// A hop off a wave is not a jump worth announcing.
	const float MinHeightCm = 100.0f;
	if (!Board)
	{
		JumpReadoutText.Reset();
		JumpCalloutAge = -1.0f;
		return;
	}

	if (Board->GetJumpCount() != SeenJumpCount)
	{
		// A jump has just finished: show what it came to.
		SeenJumpCount = Board->GetJumpCount();
		const bool bLandedClean = Board->WasLastLandingClean();
		if (Board->GetLastJumpApexHeight() >= MinHeightCm)
		{
			JumpReadoutText = FormatJumpResult(Board->GetLastJumpApexHeight(), Board->GetLastJumpDistance(), Board->GetLastJumpAirtime());
			JumpResultRemainingTime = 4.0f;
			JumpCalloutAge = 0.0f;
			JumpCalloutApexCm = Board->GetLastJumpApexHeight();
			JumpCalloutDistanceCm = Board->GetLastJumpDistance();
			JumpCalloutAirSeconds = Board->GetLastJumpAirtime();
			bJumpCalloutClean = bLandedClean;
			bJumpReadoutNewBest = IsNewBestJump(Board->GetLastJumpApexHeight(), BestHeightBeforeJumpCm, bLandedClean);
			bJumpReadoutLive = false;
		}
		// The best counts landed jumps only: a crash is not a height the rider can claim.
		if (bLandedClean)
		{
			BestHeightBeforeJumpCm = FMath::Max(BestHeightBeforeJumpCm, Board->GetLastJumpApexHeight());
		}
		return;
	}

	if (Board->GetBoardState() == EBoardState::Airborne && Board->GetCurrentJumpHeight() >= MinHeightCm)
	{
		JumpReadoutText = FormatJumpLive(Board->GetCurrentJumpHeight(), Board->GetCurrentJumpDistance(), Board->GetCurrentJumpAirtime());
		JumpResultRemainingTime = 0.0f;
		JumpCalloutAge = -1.0f;
		LiveJumpHeightCm = Board->GetCurrentJumpHeight();
		LiveJumpDistanceCm = Board->GetCurrentJumpDistance();
		LiveJumpAirSeconds = Board->GetCurrentJumpAirtime();
		bJumpReadoutNewBest = BestHeightBeforeJumpCm > 0.0f && Board->GetCurrentJumpHeight() > BestHeightBeforeJumpCm;
		bJumpReadoutLive = true;
		return;
	}

	if (bJumpReadoutLive)
	{
		// Came down below a metre without the jump being counted yet: clear the live figures.
		bJumpReadoutLive = false;
		JumpReadoutText.Reset();
	}
	if (JumpResultRemainingTime > 0.0f)
	{
		JumpResultRemainingTime = FMath::Max(0.0f, JumpResultRemainingTime - DeltaTime);
		JumpCalloutAge = JumpCalloutAge >= 0.0f ? JumpCalloutAge + FMath::Max(DeltaTime, 0.0f) : JumpCalloutAge;
		if (JumpResultRemainingTime <= 0.0f)
		{
			JumpReadoutText.Reset();
			bJumpReadoutNewBest = false;
			JumpCalloutAge = -1.0f;
		}
	}
}

FString AKiteSurfHUD::GradeText(ELandingGrade Grade)
{
	switch (Grade)
	{
	case ELandingGrade::Stomped:
		return TEXT("STOMPED");
	case ELandingGrade::Clean:
		return TEXT("CLEAN");
	case ELandingGrade::Sketchy:
		return TEXT("SKETCHY");
	case ELandingGrade::Crash:
	default:
		return TEXT("CRASH");
	}
}

FLinearColor AKiteSurfHUD::GradeColor(ELandingGrade Grade)
{
	switch (Grade)
	{
	case ELandingGrade::Stomped:
		return FLinearColor(0.35f, 1.0f, 0.45f);
	case ELandingGrade::Clean:
		return FLinearColor::White;
	case ELandingGrade::Sketchy:
		return FLinearColor(1.0f, 0.7f, 0.2f);
	case ELandingGrade::Crash:
	default:
		return FLinearColor(1.0f, 0.35f, 0.35f);
	}
}

FString AKiteSurfHUD::FormatJumpCard(const FJumpRecord& Record)
{
	const float Paid = Record.Score.Total * Record.RepeatFactor;
	FString Card = FString::Printf(TEXT("%s  %s  %d pts"), *Record.TrickName, *GradeText(Record.Grade), FMath::RoundToInt(Paid));
	if (Record.RepeatFactor < 0.999f && Record.Grade != ELandingGrade::Crash)
	{
		Card += FString::Printf(TEXT("  (repeat %d%%)"), FMath::RoundToInt(100.0f * Record.RepeatFactor));
	}
	Card += FString::Printf(TEXT("\n%.1f g landing"), Record.LandingG);
	// T2.6: one line, the cause the board's verdict picked. The grade is the same verdict's, which names
	// a cause only for a sketchy landing or a crash, so the two agree.
	const FString Cause = LandingCauseLine(Record.LandingCause);
	if (!Cause.IsEmpty())
	{
		Card += TEXT("\n") + Cause;
	}
	return Card;
}

FString AKiteSurfHUD::LandingCauseLine(ELandingCause Cause)
{
	switch (Cause)
	{
	case ELandingCause::UnderRotated:    return TEXT("Under-rotated: commit the roll earlier");
	case ELandingCause::OverRotated:     return TEXT("Over-rotated: stop the turn sooner");
	case ELandingCause::Sideways:        return TEXT("Board sideways at touchdown");
	case ELandingCause::Inverted:        return TEXT("Upside down at touchdown");
	case ELandingCause::KiteTooLow:      return TEXT("Kite too low at touchdown");
	case ELandingCause::TooHard:         return TEXT("Landed too hard: redirect the kite");
	case ELandingCause::BoardOff:        return TEXT("Board not caught");
	case ELandingCause::BarLost:         return TEXT("Bar lost");
	case ELandingCause::PassUnfinished:  return TEXT("Pass not finished");
	case ELandingCause::BoardNotAligned: return TEXT("Board not lined up with the feet");
	case ELandingCause::FootOutOfStrap:  return TEXT("Back foot still out of the strap");
	case ELandingCause::FootLate:        return TEXT("Back foot back in too late");
	case ELandingCause::BoardCaughtLate: return TEXT("Board caught late: let go sooner");
	case ELandingCause::None:
	default:                             return FString();
	}
}

FString AKiteSurfHUD::GetJumpCardCauseText() const
{
	TArray<FString> Lines;
	JumpCardText.ParseIntoArray(Lines, TEXT("\n"), false);
	return Lines.Num() >= 3 ? Lines[2] : FString();
}

namespace
{
	/** The signature has something to name: a loop, an inversion, a spin, a grab, a pass... */
	bool HasTrickElement(const FTrickSignature& Signature)
	{
		return Signature.Loops.Num() > 0 || Signature.Inversions.Num() > 0 || Signature.SpinHalfTurns != 0 || Signature.bRaley
			|| Signature.bSBend || Signature.Grabs.Num() > 0 || Signature.bOneFooter || Signature.BoardOff != ETrickBoardOff::None
			|| Signature.Passes.Num() > 0;
	}
}

FString AKiteSurfHUD::FormatTrickTicker(const FJumpRecord& LiveJump)
{
	const FTrickSignature Signature = TrickRecognition::SignatureFromJump(LiveJump);
	return HasTrickElement(Signature) ? TrickNaming::Name(Signature) : FString();
}

float AKiteSurfHUD::GetLiveRotationDegrees(const UTrickTrackerComponent* Tracker)
{
	if (!Tracker || !Tracker->IsJumpInProgress())
	{
		return 0.0f;
	}
	const FRotationRecognizer& Rotation = Tracker->GetJumpSession().GetRecorder().GetRotation();
	if (!Rotation.HasBegun())
	{
		return 0.0f;
	}
	return FMath::RadiansToDegrees(Rotation.GetBodyAxisRad().Size());
}

FString AKiteSurfHUD::FormatTickerDegrees(float DegreesTurned)
{
	// Below this the rider has barely left upright: not worth a number yet.
	const float MinDegreesShown = 10.0f;
	if (DegreesTurned < MinDegreesShown)
	{
		return FString();
	}
	return FString::Printf(TEXT("%.0f°"), DegreesTurned);
}

void AKiteSurfHUD::ShowJumpCard(const FJumpRecord& Record, bool bIsNewTrick)
{
	JumpCardText = FormatJumpCard(Record);
	JumpCardGrade = Record.Grade;
	JumpCardRemainingTime = 4.0f;
	TickerText.Reset();
	TickerDegreesText.Reset();
	bJumpCardIsNewTrick = bIsNewTrick;
	NewTrickRecordName = Record.TrickName;
}

void AKiteSurfHUD::UpdateJumpCard(const UTrickTrackerComponent* Tracker, float DeltaTime)
{
	// The same threshold as the jump readout: a hop is not a trick.
	const float MinHeightCm = 100.0f;
	if (!Tracker)
	{
		JumpCardText.Reset();
		TickerText.Reset();
		TickerDegreesText.Reset();
		JumpCardRemainingTime = 0.0f;
		bJumpCardIsNewTrick = false;
		return;
	}

	if (Tracker->GetJumpRecordCount() != SeenRecordCount)
	{
		SeenRecordCount = Tracker->GetJumpRecordCount();
		FJumpRecord Record;
		if (Tracker->GetLastJumpRecord(Record) && Record.ApexHeightCm >= MinHeightCm)
		{
			ShowJumpCard(Record, Tracker->WasLastLandingNewTrick());
			return;
		}
	}

	if (Tracker->IsJumpInProgress())
	{
		TickerText = FormatTrickTicker(Tracker->GetLiveJump());
		// The degrees line rides beside the name, e.g. "Back roll" + "240°" (review batch E); never
		// shown with no name, so a grab or loop never picks up a stray number from drift in the
		// body-axis integral.
		TickerDegreesText = TickerText.IsEmpty() ? FString() : FormatTickerDegrees(GetLiveRotationDegrees(Tracker));
	}
	else
	{
		TickerText.Reset();
		TickerDegreesText.Reset();
	}

	if (JumpCardRemainingTime > 0.0f)
	{
		JumpCardRemainingTime = FMath::Max(0.0f, JumpCardRemainingTime - DeltaTime);
		if (JumpCardRemainingTime <= 0.0f)
		{
			JumpCardText.Reset();
			bJumpCardIsNewTrick = false;
		}
	}
}

FString AKiteSurfHUD::FormatKnots(float SpeedCmPerSec, bool bIncludeUnit)
{
	float Knots = CmPerSecToKnots(FMath::Abs(SpeedCmPerSec));
	if (bIncludeUnit)
	{
		return FString::Printf(TEXT("%.1f kn"), Knots);
	}
	return FString::Printf(TEXT("%.1f"), Knots);
}

void AKiteSurfHUD::ShowJumpRejection(EJumpRejectReason Reason)
{
	JumpRejectionText = UBoardMovementComponent::JumpRejectReasonToString(Reason);
	if (!JumpRejectionText.IsEmpty())
	{
		JumpRejectionRemainingTime = 1.5f;
	}
	else
	{
		JumpRejectionRemainingTime = 0.0f;
	}
}

FString AKiteSurfHUD::FormatLandingCard(float LandingG, bool bHot, bool bClean)
{
	return FString::Printf(TEXT("%s %.1f g%s"), bClean ? TEXT("LANDED") : TEXT("CRASH"), LandingG, bHot ? TEXT("  HOT") : TEXT(""));
}

void AKiteSurfHUD::UpdateLandingCard(const UBoardMovementComponent* Board, float DeltaTime)
{
	LandingCardRemainingTime = FMath::Max(0.0f, LandingCardRemainingTime - FMath::Max(DeltaTime, 0.0f));
	if (!Board)
	{
		return;
	}
	const int32 Count = Board->GetLandingCount();
	// The first look only learns the count: a landing from before the HUD saw the board is not news.
	if (SeenLandingCount >= 0 && Count != SeenLandingCount)
	{
		bLandingCardHot = Board->WasLastLandingHot();
		bLandingCardClean = Board->WasLastLandingClean();
		LandingCardText = FormatLandingCard(Board->GetLastLandingG(), bLandingCardHot, bLandingCardClean);
		LandingCardRemainingTime = LandingCardSeconds;
	}
	SeenLandingCount = Count;
}


FString AKiteSurfHUD::FormatRotateCue(bool bRotateHeld)
{
	return bRotateHeld ? FString(TEXT("ROTATE")) : FString();
}

float AKiteSurfHUD::ComputePreWindMeterFraction(float PreWindAmount, bool bLoading, bool bRotateHeld)
{
	if (!bLoading || !bRotateHeld)
	{
		return 0.0f;
	}
	return FMath::Clamp(PreWindAmount, 0.0f, 1.0f);
}

void AKiteSurfHUD::UpdateRotateHUD(const AKiteRiderPawn* RiderPawn)
{
	if (!RiderPawn)
	{
		RotateCueText.Reset();
		PreWindMeterFraction = 0.0f;
		return;
	}
	const UBoardMovementComponent* Board = RiderPawn->GetBoardMovement();
	const bool bRotateHeld = RiderPawn->IsRotateHeld();
	RotateCueText = FormatRotateCue(bRotateHeld);
	PreWindMeterFraction = ComputePreWindMeterFraction(RiderPawn->GetPreWindAmount(), Board && Board->IsLoadHeld(), bRotateHeld);
}




void AKiteSurfHUD::UpdateJumpGuide(const AKiteRiderPawn* RiderPawn, bool bLesson)
{
	FJumpGuideInput Input = KiteJumpGuide::ReadRide(RiderPawn);
	const UKiteSurfGameInstance* GI = GetWorld() ? Cast<UKiteSurfGameInstance>(GetWorld()->GetGameInstance()) : nullptr;
	Input.bEnabled = KiteJumpGuide::IsEnabled(GI ? GI->bJumpGuide : true);
	Input.bLesson = bLesson;
	JumpGuideView = KiteJumpGuide::Evaluate(Input);
}

float AKiteSurfHUD::DrawJumpGuide(float Bottom)
{
	using namespace KiteHUDPalette;
	if (!JumpGuideView.IsVisible() || !Canvas)
	{
		return Bottom;
	}
	const FKiteHUDLayout& L = Layout;
	const EJumpGuideStage Stage = JumpGuideView.Stage;
	const bool bPop = Stage == EJumpGuideStage::Pop;
	// Quiet until it matters: a dim caption while building, the kite's colour for the send, gold and a
	// pulse for the pop.
	const float Seconds = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0f;
	const float Pulse = bPop ? 0.5f + 0.5f * FMath::Sin(Seconds * 2.0f * PI * 4.0f) : 0.0f;
	const float Alpha = Stage == EJumpGuideStage::Build ? 0.6f : (Stage == EJumpGuideStage::Late ? 0.75f : 1.0f);
	const FLinearColor Ink2 = Stage == EJumpGuideStage::Build ? InkDim : (Stage == EJumpGuideStage::Send ? Ink : (bPop ? Gold : Warn));
	const FLinearColor Fill = Stage == EJumpGuideStage::Build ? Accent : (Stage == EJumpGuideStage::Send ? Kite : (bPop ? Gold : Warn));
	float TextPx = L.Type(bPop ? KiteHUDType::Body : KiteHUDType::Caption);
	FVector2D TextSize = KiteHUDDraw::TextSize(JumpGuideView.Hint, TextPx, EKiteHUDFont::Bold);
	FBox2D Box = KiteJumpGuide::Place(L, KiteJumpGuide::ContentSize(L, TextSize));
	// Narrower than the line (a phone with a thumb on the stick): the line shrinks to the pill.
	const float Room = static_cast<float>(Box.GetSize().X) - L.Px(32.0f);
	if (TextSize.X > Room && Room > 0.0f)
	{
		TextPx = FMath::Max(FMath::FloorToFloat(TextPx * Room / static_cast<float>(TextSize.X)), 8.0f);
		TextSize = KiteHUDDraw::TextSize(JumpGuideView.Hint, TextPx, EKiteHUDFont::Bold);
	}
	const float H = static_cast<float>(Box.GetSize().Y);
	KiteHUDDraw::RoundedRect(Canvas, Box, FMath::Min(H * 0.5f, L.Px(14.0f)), Fade(bPop ? GlassStrong : Glass, Alpha), 1.5f);
	const float CX = static_cast<float>(Box.GetCenter().X);
	KiteHUDDraw::Text(Canvas, JumpGuideView.Hint, FVector2D(CX, Box.Min.Y + L.Px(6.0f)), TextPx, EKiteHUDFont::Bold, Fade(Ink2, Alpha * (1.0f - 0.25f * Pulse)), EKiteHUDAlign::Centre);
	// The meter under the line.
	const float T = L.Px(4.0f);
	const float HalfW = 0.5f * static_cast<float>(Box.GetSize().X) - L.Px(16.0f);
	const float Y = static_cast<float>(Box.Max.Y) - L.Px(8.0f) - T * 0.5f;
	KiteHUDDraw::Line(Canvas, FVector2D(CX - HalfW, Y), FVector2D(CX + HalfW, Y), T, Fade(Track, Alpha), true);
	if (JumpGuideView.Meter > 0.01f)
	{
		KiteHUDDraw::Line(Canvas, FVector2D(CX - HalfW, Y), FVector2D(CX - HalfW + 2.0f * HalfW * FMath::Clamp(JumpGuideView.Meter, 0.0f, 1.0f), Y), T, Fade(Fill, Alpha), true);
	}
	return static_cast<float>(Box.Min.Y) - L.Px(8.0f);
}

void AKiteSurfHUD::DrawRotateCue()
{
	using namespace KiteHUDPalette;
	if (RotateCueText.IsEmpty() && PreWindMeterFraction <= 0.0f)
	{
		return;
	}
	// Under the power ring, where the eye already is for the bar: the ROTATE chip leads the ring's chip row
	// (DrawPowerGauge), the pre-wind meter goes under that row.
	const FKiteHUDLayout& L = Layout;
	const float CentreX = L.PowerCentre.X;
	const float MeterTop = L.PowerCentre.Y + L.PowerRadius + L.Px(KiteSurfHUDPrivate::PowerChipRowOffset) + KiteHUDDraw::TextSize(TEXT("ROTATE"), L.Type(KiteHUDType::Caption), EKiteHUDFont::Bold).Y + L.Px(10.0f);
	if (PreWindMeterFraction > 0.0f)
	{
		const float HalfW = L.Px(60.0f);
		const float T = L.Px(6.0f);
		const float Y = MeterTop + T * 0.5f;
		KiteHUDDraw::Line(Canvas, FVector2D(CentreX - HalfW, Y), FVector2D(CentreX + HalfW, Y), T, Track, true);
		KiteHUDDraw::Line(Canvas, FVector2D(CentreX - HalfW, Y), FVector2D(CentreX - HalfW + 2.0f * HalfW * PreWindMeterFraction, Y), T, Accent, true);
	}
}

void AKiteSurfHUD::ShowNotice(const FString& Text)
{
	JumpRejectionText = Text;
	JumpRejectionRemainingTime = Text.IsEmpty() ? 0.0f : 2.5f;
}

void AKiteSurfHUD::DrawHUD()
{
	Super::DrawHUD();

	if (!Canvas)
	{
		return;
	}

	const float ScreenW = Canvas->ClipX;
	const float ScreenH = Canvas->ClipY;
	const float DeltaTime = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.0f;
	Layout = ComputeLayout(ScreenW, ScreenH);
	// The touch controls' buttons and idle sticks, drawn over the HUD: the centred cards keep out of them.
	if (const UKiteSurfTouchControls* TouchControls = UKiteSurfTouchControls::Find(GetWorld()))
	{
		Layout.Reserved = TouchControls->GetHUDReservedBoxes(Layout.Screen);
	}

	// The kite school's lesson layer, while a lesson runs.
	UpdateLessonLayer(DeltaTime);
	// The first-run tutorial's line (lessons A1 to A3, S7).
	UpdateTutorialHint();
	const bool bLesson = LessonLayer.IsVisible();

	AKiteRiderPawn* RiderPawn = Cast<AKiteRiderPawn>(GetOwningPawn());
	if (RiderPawn)
	{
		BindLessonInput(RiderPawn);
		UpdateGauges(RiderPawn, DeltaTime);
		// Top left: the speed, and under it the lesson's speed band on a speed-band step.
		DrawSpeed(RiderPawn);
		LessonLayer.DrawSpeedBand(*this, Layout.SpeedBandOrigin.X, Layout.SpeedBandOrigin.Y, Layout.SpeedBandWidth);
		// Which way the wind blows across the view.
		DrawWindFlag(RiderPawn);
		// The kite in the wind window: the rider is at the middle of its base.
		DrawWindWindowArc(RiderPawn);
		// The power ring with the bar inside it, and under it the rotate modifier and its pre-wind meter
		// (review batch E, "show and teach the rotation").
		UpdateRotateHUD(RiderPawn);
		DrawPowerGauge(RiderPawn);
		DrawRotateCue();
		UpdateLandingCard(RiderPawn->GetBoardMovement(), DeltaTime);
	}
	// The results card has the screen's middle down to the guide's place: no cue under it.
	UpdateJumpGuide(RiderPawn, bLesson || CareerView.bCard);

	// The top centre: the session or heat row first, then the lesson panel, then the jump readout and the trick card under them.
	const UWorld* World = GetWorld();
	const UTrickSessionSubsystem* Sessions = World ? World->GetSubsystem<UTrickSessionSubsystem>() : nullptr;
	const UFreestyleHeatSubsystem* Heats = World ? World->GetSubsystem<UFreestyleHeatSubsystem>() : nullptr;
	const bool bRow = (Sessions && Sessions->IsSessionActive()) || (Heats && Heats->IsHeatActive());
	float ReadoutTop = Layout.TopY + (bRow ? Layout.Px(58.0f) : Layout.Px(4.0f));
	// The career session (one mode at a time with those): Buzz's battery and the goal pips, in their place.
	UpdateCareerLayer(DeltaTime);
	const float CareerRowBottom = DrawCareerRow(Layout.TopY);
	if (CareerRowBottom > Layout.TopY)
	{
		ReadoutTop = CareerRowBottom + Layout.Px(10.0f);
	}
	float LessonCardTop = ScreenH * 0.26f;
	if (bLesson)
	{
		const float Margin = Layout.TopY;
		const float PanelBottom = LessonLayer.DrawPanel(*this, Layout, Margin);
		if (PanelBottom > Margin)
		{
			ReadoutTop = PanelBottom + Layout.Px(12.0f);
		}
		// Under the panel (or at the top over a result card): the tutorial's welcome, skip and "complete" lines.
		const float HintBottom = DrawTutorialHint(ScreenW, ScreenH, PanelBottom > Margin ? PanelBottom + Layout.Px(8.0f) : Margin);
		ReadoutTop = FMath::Max(ReadoutTop, HintBottom + Layout.Px(12.0f));
		// The result card goes under the tutorial's lines.
		if (HintBottom > Margin)
		{
			LessonCardTop = FMath::Max(LessonCardTop, HintBottom + Layout.Px(12.0f));
		}
	}

	UpdateJumpReadout(RiderPawn ? RiderPawn->GetBoardMovement() : nullptr, DeltaTime);
	UpdateJumpCard(RiderPawn ? RiderPawn->GetTrickTracker() : nullptr, DeltaTime);
	DrawCentreStack(ReadoutTop);

	// The best-three session: its clock and counting jumps at the top, then its results card.
	DrawSession(ScreenW, ScreenH);

	// The freestyle heat (T3.6): its row at the top, the counting list at the right, then its results card.
	UpdateHeatNotice();
	DrawHeat(ScreenW, ScreenH);

	// Under the rider: the notice, the landing card and the kite's alert.
	DrawAlertStack(RiderPawn, DeltaTime);

	// A lesson's result card: stars, the result, the best, and its buttons (NEXT / RETRY / EASIER / LESSON MENU).
	DrawLessonResultCard(LessonCardTop);
	// The career session's results card: the clip, the goals, the followers, Brock's bar and its pills.
	DrawCareerCard();

	// kitesurf.HUD.Debug 1: the frame rate and raw telemetry, over everything.
	DrawDebugOverlay();
}

void AKiteSurfHUD::DrawCentreStack(float ReadoutTop)
{
	using namespace KiteHUDPalette;
	const FKiteHUDLayout& L = Layout;
	// The free band from the readout down (clear of the touch buttons), centred on it.
	const FVector2D Band = L.CentreBand(ReadoutTop, ReadoutTop + L.Px(220.0f));
	const float CX = FMath::Clamp(L.Screen.X * 0.5f, Band.X + 1.0f, FMath::Max(Band.Y - 1.0f, Band.X + 1.0f));
	const float BandHalf = FMath::Max(FMath::Min(CX - Band.X, Band.Y - CX), 1.0f);
	const float MaxW = FMath::Max(2.0f * BandHalf - L.Px(48.0f), L.Px(200.0f));
	float Y = ReadoutTop;
	// Between the readout's last line and the trick card or ticker under it: a grid gap and a little more, so
	// the detail line never touches the card's edge (graphics epic stream E).
	const float ReadoutGap = L.Px(KiteHUDGrid::Gap + 6.0f);
	CentreStack = FKiteHUDCentreStack();
	auto Note = [this, CX](float Top, const FVector2D& Size)
	{
		CentreStack.Readout += FBox2D(FVector2D(CX - 0.5f * Size.X, Top), FVector2D(CX + 0.5f * Size.X, Top + Size.Y));
	};

	// How high and how far the jump is going, then what it came to: the height is the number that matters.
	if (!JumpReadoutText.IsEmpty())
	{
		if (bJumpReadoutLive)
		{
			const FLinearColor HeightInk = bJumpReadoutNewBest ? Gold : Ink;
			const FVector2D H = KiteHUDDraw::Text(Canvas, FString::Printf(TEXT("%.1f m"), KiteUnits::CmToM(LiveJumpHeightCm)), FVector2D(CX, Y), L.Type(KiteHUDType::Big), EKiteHUDFont::Bold, HeightInk, EKiteHUDAlign::Centre);
			Note(Y, H);
			Y += H.Y - L.Px(6.0f);
			const FVector2D D = KiteHUDDraw::Text(Canvas, FString::Printf(TEXT("%.0f m far  ·  %.1f s"), KiteUnits::CmToM(LiveJumpDistanceCm), LiveJumpAirSeconds), FVector2D(CX, Y), L.Type(KiteHUDType::Body), EKiteHUDFont::Bold, InkDim, EKiteHUDAlign::Centre);
			Note(Y, D);
			Y += D.Y + ReadoutGap;
		}
		else
		{
			// The landed jump's callout pops in (eased with an overshoot) and fades out with the readout.
			const float Age = FMath::Max(JumpCalloutAge, 0.0f);
			const float Life = Age + FMath::Max(JumpResultRemainingTime, 0.0f);
			const float Alpha = KiteHUDEase::CalloutAlpha(Age, FMath::Max(Life, 0.01f));
			const float Pop = KiteHUDEase::PopScale(Age);
			const FLinearColor HeightInk = !bJumpCalloutClean ? Danger : (bJumpReadoutNewBest ? Gold : Ink);
			// Whole pixel sizes: the font is rasterised at each size it is drawn at.
			const float HeroSize = FMath::RoundToFloat(L.Type(KiteHUDType::Hero) * Pop);
			// The room it takes at rest: its measured line, never less than 1.2 of its size.
			const float HeroRest = FMath::Max(L.Type(KiteHUDType::Hero) * 1.2f, static_cast<float>(KiteHUDDraw::TextSize(TEXT("0"), FMath::RoundToFloat(L.Type(KiteHUDType::Hero)), EKiteHUDFont::Bold).Y));
			const FVector2D H = KiteHUDDraw::TextSize(TEXT("0"), HeroSize, EKiteHUDFont::Bold);
			// Grows about its middle, so the lines under it hold still.
			const float HeroTop = Y + (HeroRest - H.Y) * 0.5f;
			Note(HeroTop, KiteHUDDraw::Text(Canvas, FString::Printf(TEXT("%.1f m"), KiteUnits::CmToM(JumpCalloutApexCm)), FVector2D(CX, HeroTop), HeroSize, EKiteHUDFont::Bold, Fade(HeightInk, Alpha), EKiteHUDAlign::Centre));
			Y += HeroRest - L.Px(4.0f);
			const FString Detail = FString::Printf(TEXT("%.0f m far  ·  %.1f s in the air%s"), KiteUnits::CmToM(JumpCalloutDistanceCm), JumpCalloutAirSeconds, bJumpCalloutClean ? TEXT("") : TEXT("  ·  crashed"));
			const FVector2D D = KiteHUDDraw::Text(Canvas, Detail, FVector2D(CX, Y), L.Type(KiteHUDType::Body), EKiteHUDFont::Bold, Fade(InkDim, Alpha), EKiteHUDAlign::Centre);
			Note(Y, D);
			Y += D.Y + ReadoutGap;
		}
	}

	// Under the readout: the trick being flown while in the air, then the finished jump's card. The
	// degrees turned so far ride beside the name (review batch E), e.g. "Back roll 240°".
	if (!TickerText.IsEmpty())
	{
		const float Size = L.Type(KiteHUDType::Title);
		const FVector2D NameSize = KiteHUDDraw::TextSize(TickerText, Size, EKiteHUDFont::Bold);
		const FVector2D DegSize = KiteHUDDraw::TextSize(TickerDegreesText, Size, EKiteHUDFont::Bold);
		const float Gap = TickerDegreesText.IsEmpty() ? 0.0f : L.Px(14.0f);
		const float W = NameSize.X + Gap + DegSize.X;
		const float Pad = L.Px(18.0f);
		const FBox2D Box(FVector2D(CX - W * 0.5f - Pad, Y), FVector2D(CX + W * 0.5f + Pad, Y + NameSize.Y + L.Px(12.0f)));
		KiteHUDDraw::RoundedRect(Canvas, Box, Box.GetSize().Y * 0.5f, Glass, 1.5f);
		CentreStack.Card = Box;
		KiteHUDDraw::Text(Canvas, TickerText, FVector2D(CX - W * 0.5f, Y + L.Px(6.0f)), Size, EKiteHUDFont::Bold, Accent);
		if (!TickerDegreesText.IsEmpty())
		{
			KiteHUDDraw::Text(Canvas, TickerDegreesText, FVector2D(CX + W * 0.5f, Y + L.Px(6.0f)), Size, EKiteHUDFont::Bold, Ink, EKiteHUDAlign::Right);
		}
		Y = Box.Max.Y + L.Px(10.0f);
	}
	else if (!JumpCardText.IsEmpty())
	{
		TArray<FString> Lines;
		JumpCardText.ParseIntoArray(Lines, TEXT("\n"), false);
		const float Alpha = FMath::Clamp(JumpCardRemainingTime / 0.5f, 0.0f, 1.0f);
		const FLinearColor GradeInk = Fade(GradeColor(JumpCardGrade), Alpha);
		const float TitleSize = L.Type(KiteHUDType::Title);
		const float BodySize = L.Type(KiteHUDType::Body);
		float W = 0.0f;
		float H = 0.0f;
		TArray<FVector2D> Sizes;
		for (int32 Index = 0; Index < Lines.Num(); ++Index)
		{
			Sizes.Add(KiteHUDDraw::TextSize(Lines[Index], Index == 0 ? TitleSize : BodySize, Index == 0 ? EKiteHUDFont::Bold : EKiteHUDFont::Regular));
			W = FMath::Max(W, Sizes.Last().X);
			H += Sizes.Last().Y + L.Px(2.0f);
		}
		W = FMath::Min(W, MaxW);
		const float PadX = L.Px(24.0f);
		const float PadY = L.Px(10.0f);
		const FBox2D Box(FVector2D(CX - W * 0.5f - PadX, Y), FVector2D(CX + W * 0.5f + PadX, Y + H + 2.0f * PadY));
		KiteHUDDraw::Panel(Canvas, Box, L.Scale, Fade(GlassStrong, Alpha), GradeInk);
		CentreStack.Card = Box;
		float LineY = Y + PadY;
		for (int32 Index = 0; Index < Lines.Num(); ++Index)
		{
			// The title in the grade's colour, the g line quieter, the failure cause (T2.6) in the grade's colour again.
			const FLinearColor Ink2 = Index == 1 ? Fade(InkDim, Alpha) : GradeInk;
			KiteHUDDraw::Text(Canvas, Lines[Index], FVector2D(CX, LineY), Index == 0 ? TitleSize : BodySize, Index == 0 ? EKiteHUDFont::Bold : EKiteHUDFont::Regular, Ink2, EKiteHUDAlign::Centre);
			LineY += Sizes[Index].Y + L.Px(2.0f);
		}
		Y = Box.Max.Y + L.Px(10.0f);
	}

	// Gold chips for the first landing of a trick (review batch D, problem 7) and a new best height.
	const float ChipPop = JumpCalloutAge >= 0.0f ? KiteHUDEase::PopScale(JumpCalloutAge) : 1.0f;
	const float ChipSize = FMath::RoundToFloat(L.Type(KiteHUDType::Body) * ChipPop);
	const FLinearColor ChipInk(0.12f, 0.07f, 0.0f);
	const FString NewTrickText = GetNewTrickNoticeText();
	if (!NewTrickText.IsEmpty())
	{
		Y = KiteHUDDraw::Chip(Canvas, NewTrickText, CX, Y, ChipSize, ChipInk, Fade(Gold, 0.95f), L.Scale).Max.Y + L.Px(8.0f);
	}
	if (ShouldShowNewBest())
	{
		KiteHUDDraw::Chip(Canvas, TEXT("NEW BEST"), CX, Y, ChipSize, ChipInk, Fade(Gold, 0.95f), L.Scale);
	}
}

void AKiteSurfHUD::DrawAlertStack(AKiteRiderPawn* RiderPawn, float DeltaTime)
{
	using namespace KiteHUDPalette;
	const FKiteHUDLayout& L = Layout;
	const float CX = L.Screen.X * 0.5f;
	const float Size = L.Type(KiteHUDType::Body);
	// The jump guide is the lowest thing in the stack; the pills go above it.
	float Bottom = DrawJumpGuide(L.AlertBottomY);
	// A character card (CR5) stands left of the rider's column; while it is up the pills keep out of it
	// like a touch control (CentreBand), so a long notice moves right instead of crossing it.
	DrawCharacterCard();
	const int32 ReservedBefore = Layout.Reserved.Num();
	if (CharacterCardView.bVisible && CharacterCardGeometry.IsValid())
	{
		Layout.Reserved.Add(CharacterCardGeometry.Box);
	}
	ON_SCOPE_EXIT
	{
		Layout.Reserved.SetNum(ReservedBefore);
	};
	// One pill per message, stacked upwards; each fades out over its last moments instead of blinking off.
	auto Push = [&](const FString& Label, const FLinearColor& Color, float Alpha)
	{
		// Centred under the rider, but clear of the touch controls' BOARD stick and JUMP: moved along, and
		// shrunk if the free band at its height is narrower than the pill.
		float LabelSize = Size;
		FVector2D Text = KiteHUDDraw::TextSize(Label, LabelSize, EKiteHUDFont::Bold);
		const float Height = Text.Y + 0.36f * LabelSize;
		const FVector2D Band = L.CentreBand(Bottom - Height, Bottom);
		const float PadX = 0.9f * LabelSize;
		const float Room = static_cast<float>(Band.Y - Band.X) - 2.0f * PadX;
		if (Text.X > Room && Room > 0.0f)
		{
			LabelSize = FMath::Max(FMath::FloorToFloat(LabelSize * Room / static_cast<float>(Text.X)), 8.0f);
			Text = KiteHUDDraw::TextSize(Label, LabelSize, EKiteHUDFont::Bold);
		}
		const float HalfW = 0.5f * static_cast<float>(Text.X) + PadX;
		const float PillX = FMath::Clamp(CX, static_cast<float>(Band.X) + HalfW, FMath::Max(static_cast<float>(Band.Y) - HalfW, static_cast<float>(Band.X) + HalfW));
		const FBox2D Box = KiteHUDDraw::Chip(Canvas, Label, PillX, Bottom - Height, LabelSize, Fade(Color, Alpha), Fade(GlassStrong, Alpha), L.Scale);
		Bottom = Box.Min.Y - L.Px(8.0f);
	};

	// The notice: why there was no pop, "Ran aground", a heat's message.
	if (JumpRejectionRemainingTime > 0.0f)
	{
		JumpRejectionRemainingTime = FMath::Max(0.0f, JumpRejectionRemainingTime - DeltaTime);
		if (!JumpRejectionText.IsEmpty())
		{
			Push(JumpRejectionText, Danger, FMath::Clamp(JumpRejectionRemainingTime / 0.3f, 0.0f, 1.0f));
		}
	}
	// The landing card: green for a clean landing, red for a crash, orange when it was hot.
	if (LandingCardRemainingTime > 0.0f && !LandingCardText.IsEmpty())
	{
		Push(LandingCardText, !bLandingCardClean ? Danger : (bLandingCardHot ? Warn : Good), FMath::Clamp(LandingCardRemainingTime / 0.5f, 0.0f, 1.0f));
	}
	// The kite: down, falling, stalled, or looping.
	if (const UKiteComponent* KiteComp = RiderPawn ? RiderPawn->GetKite() : nullptr)
	{
		const bool bCrashed = KiteComp->IsCrashed();
		const bool bTaut = KiteComp->AreLinesTaut();
		const bool bStalled = KiteComp->GetAngleOfAttackDeg() > KiteComp->StallAngleDeg;
		const int32 Loops = FMath::FloorToInt(FMath::Abs(KiteComp->GetTurnDeg()) / 360.0f);
		FLinearColor Color;
		const FString Alert = FormatKiteAlert(bCrashed, bTaut, bStalled, KiteComp->GetRelaunchSecondsRemaining(), Loops, &Color);
		if (!Alert.IsEmpty())
		{
			Push(Alert, Color, 1.0f);
		}
	}
}


FVector2D AKiteSurfHUD::GetWindOnScreen(const FVector& Wind, float CameraYawDeg)
{
	const FVector Wind2D = Wind.GetSafeNormal2D();
	if (Wind2D.IsNearlyZero())
	{
		return FVector2D::ZeroVector;
	}
	const FVector Forward = FRotator(0.0f, CameraYawDeg, 0.0f).Vector();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	// Screen y grows downwards, and "up" is the way the camera looks.
	return FVector2D(FVector::DotProduct(Wind2D, Right), -FVector::DotProduct(Wind2D, Forward));
}

FString AKiteSurfHUD::DescribeWindSource(const FVector2D& WindOnScreen)
{
	if (WindOnScreen.IsNearlyZero())
	{
		return TEXT("calm");
	}
	// The wind comes from the opposite side to the one it blows towards.
	const FVector2D From = -WindOnScreen;
	const float AngleDeg = FMath::RadiansToDegrees(FMath::Atan2(From.X, -From.Y)); // 0 ahead, 90 right
	if (FMath::Abs(AngleDeg) <= 30.0f)
	{
		return TEXT("from ahead");
	}
	if (FMath::Abs(AngleDeg) >= 150.0f)
	{
		return TEXT("from behind");
	}
	const TCHAR* Side = AngleDeg > 0.0f ? TEXT("right") : TEXT("left");
	if (FMath::Abs(AngleDeg) < 60.0f)
	{
		return FString::Printf(TEXT("from ahead %s"), Side);
	}
	if (FMath::Abs(AngleDeg) > 120.0f)
	{
		return FString::Printf(TEXT("from behind %s"), Side);
	}
	return FString::Printf(TEXT("from the %s"), Side);
}











// --- Look, layout and the debug overlay ---

bool AKiteSurfHUD::IsDebugOverlayEnabled()
{
	return KiteSurfHUDPrivate::CVarHUDDebug.GetValueOnGameThread() != 0;
}

void AKiteSurfHUD::SetDebugOverlayEnabled(bool bEnabled)
{
	KiteSurfHUDPrivate::CVarHUDDebug->Set(bEnabled ? 1 : 0, ECVF_SetByCode);
}

bool AKiteSurfHUD::UseTouchLayout(bool bTouchControlsShown)
{
	const int32 Mode = KiteSurfHUDPrivate::CVarHUDTouchLayout.GetValueOnGameThread();
	if (Mode >= 0)
	{
		return Mode != 0;
	}
#if PLATFORM_IOS || PLATFORM_ANDROID
	return true;
#else
	// A desktop showing the touch controls (mouse as touch) needs the thumbs' corners free too.
	return bTouchControlsShown;
#endif
}

FKiteHUDLayout AKiteSurfHUD::ComputeLayout(float ScreenW, float ScreenH) const
{
	// The engine draws the HUD inside the platform's safe zone already (UCanvas::ApplySafeZoneTransform);
	// the layout needs to know how much of the screen's edge that took off.
	FMargin Applied(0.0f);
	if (Canvas && Canvas->CachedDisplayWidth > 0 && Canvas->CachedDisplayHeight > 0)
	{
		const float FullW = ScreenW + Canvas->SafeZonePadX + Canvas->SafeZonePadEX;
		const float FullH = ScreenH + Canvas->SafeZonePadY + Canvas->SafeZonePadEY;
		const float SX = FullW / Canvas->CachedDisplayWidth;
		const float SY = FullH / Canvas->CachedDisplayHeight;
		Applied = FMargin(Canvas->SafeZonePadX * SX, Canvas->SafeZonePadY * SY, Canvas->SafeZonePadEX * SX, Canvas->SafeZonePadEY * SY);
	}
	// What the touch controls draw over the HUD: the gauges keep clear of it.
	const UKiteSurfTouchControls* TouchControls = UKiteSurfTouchControls::Find(GetWorld());
	const bool bControlsShown = TouchControls && TouchControls->AreControlsShown();
	const TArray<FBox2D> KeepOut = bControlsShown ? TouchControls->GetHUDKeepOutBoxes(FVector2D(ScreenW, ScreenH)) : TArray<FBox2D>();
	return FKiteHUDLayout::Compute(FVector2D(ScreenW, ScreenH), Applied, UseTouchLayout(bControlsShown), KiteSurfHUDPrivate::CVarHUDScale.GetValueOnGameThread(), KeepOut);
}

FString AKiteSurfHUD::FormatKiteAlert(bool bCrashed, bool bLinesTaut, bool bStalled, float RelaunchSeconds, int32 Loops, FLinearColor* OutColor)
{
	FString Text;
	FLinearColor Color = KiteHUDPalette::Ink;
	if (bCrashed)
	{
		Text = FString::Printf(TEXT("KITE DOWN  ·  relaunch in %.0f s or steer"), FMath::Max(FMath::CeilToFloat(RelaunchSeconds), 0.0f));
		Color = KiteHUDPalette::Danger;
	}
	else if (!bLinesTaut)
	{
		Text = TEXT("LINES SLACK  ·  kite falling");
		Color = KiteHUDPalette::Danger;
	}
	else if (bStalled)
	{
		Text = TEXT("KITE STALLED  ·  sheet out");
		Color = KiteHUDPalette::Warn;
	}
	else if (Loops > 0)
	{
		Text = FString::Printf(TEXT("KITE LOOP x%d"), Loops);
		Color = KiteHUDPalette::Kite;
	}
	if (OutColor)
	{
		*OutColor = Color;
	}
	return Text;
}

void AKiteSurfHUD::UpdateGauges(const AKiteRiderPawn* RiderPawn, float DeltaTime)
{
	if (!RiderPawn)
	{
		Gauges.bValid = false;
		return;
	}
	const UKiteComponent* Kite = RiderPawn->GetKite();
	const UBoardMovementComponent* Board = RiderPawn->GetBoardMovement();
	const UWindComponent* WindComp = RiderPawn->GetWind();
	const bool bEase = Gauges.bValid;
	const float Dt = bEase ? FMath::Max(DeltaTime, 0.0f) : 0.0f;
	auto Ease = [bEase, Dt](float Current, float Target, float HalfLife)
	{
		return bEase ? KiteHUDEase::Towards(Current, Target, Dt, HalfLife) : Target;
	};
	auto EaseAngle = [bEase, Dt](float Current, float Target, float HalfLife)
	{
		return bEase ? KiteHUDEase::TowardsAngleDeg(Current, Target, Dt, HalfLife) : FRotator::NormalizeAxis(Target);
	};

	// Half-lives: the player's own input barely eased (it must feel immediate), the kite a little, the
	// readouts that would otherwise flicker (speed, wind) more.
	Gauges.SpeedKnots = Ease(Gauges.SpeedKnots, CmPerSecToKnots(RiderPawn->GetBoardVelocity().Size2D()), 0.12f);
	const float TensionN = Kite ? Kite->GetLineTensionN() : 0.0f;
	const float TensionFraction = FMath::Clamp(TensionN / PowerGaugeFullScaleN, 0.0f, 1.0f);
	Gauges.TensionFraction = Ease(Gauges.TensionFraction, TensionFraction, 0.08f);
	const float MassKg = Board ? Board->MassKg : 85.0f;
	const float BodyWeightN = MassKg * KiteUnits::GravityMS2;
	Gauges.RiderWeightFraction = FMath::Clamp(BodyWeightN / PowerGaugeFullScaleN, 0.0f, 1.0f);
	Gauges.Steer = Ease(Gauges.Steer, FMath::Clamp(RiderPawn->GetCurrentSteerInput(), -1.0f, 1.0f), 0.03f);
	Gauges.Sheet = Ease(Gauges.Sheet, FMath::Clamp(RiderPawn->GetCurrentSheetInput(), 0.0f, 1.0f), 0.04f);
	if (Kite)
	{
		Gauges.AppliedSteer = Ease(Gauges.AppliedSteer, FMath::Clamp(Kite->GetAppliedSteer(), -1.0f, 1.0f), 0.05f);
		Gauges.KiteClockDeg = EaseAngle(Gauges.KiteClockDeg, Kite->GetClockDeg(), 0.05f);
		Gauges.KiteDepthDeg = Ease(Gauges.KiteDepthDeg, Kite->GetWindowDepthDeg(), 0.05f);
	}
	if (WindComp)
	{
		// The wind the forecasts quote, at the reference height, as the telemetry always read it.
		const FVector Wind = WindComp->GetWindAt(RiderPawn->GetActorLocation() + FVector(0.0f, 0.0f, WindComp->ReferenceHeightCm));
		Gauges.WindKnots = Ease(Gauges.WindKnots, KiteUnits::CmSToKnots(Wind.Size2D()), 0.4f);
		const APlayerController* PC = GetOwningPlayerController();
		const float CameraYaw = (PC && PC->PlayerCameraManager) ? PC->PlayerCameraManager->GetCameraRotation().Yaw : RiderPawn->GetActorRotation().Yaw;
		const FVector2D OnScreen = GetWindOnScreen(Wind, CameraYaw);
		if (!OnScreen.IsNearlyZero())
		{
			Gauges.WindScreenDeg = EaseAngle(Gauges.WindScreenDeg, FMath::RadiansToDegrees(FMath::Atan2(OnScreen.X, -OnScreen.Y)), 0.2f);
		}
	}
	const bool bUnhooked = !RiderPawn->GetBarState().bHooked;
	const float GripTarget = (Kite && bUnhooked && !RiderPawn->IsBarLost())
		? ComputeGripMeterFraction(TensionN, BodyWeightN, RiderPawn->BarTunables.GripLimitBW) : 0.0f;
	Gauges.Grip = Ease(Gauges.Grip, GripTarget, 0.06f);
	// The surge reads the raw tension, so a real jump in it is not smoothed away.
	Gauges.PowerSurge = PowerSurge.Update(TensionFraction, Dt);
	Gauges.bValid = true;
}

TArray<FString> AKiteSurfHUD::BuildDebugLines(const AKiteRiderPawn* RiderPawn, const UWorld* World)
{
	TArray<FString> Lines;
	Lines.Add(FormatFPS(GetRealFrameSeconds(World)));
	if (!RiderPawn)
	{
		return Lines;
	}

	float HeadingDeg = FRotator::NormalizeAxis(RiderPawn->GetActorRotation().Yaw);
	if (HeadingDeg < 0.0f)
	{
		HeadingDeg += 360.0f;
	}
	Lines.Add(FString::Printf(TEXT("SPEED: %s   HEADING: %.0f deg"), *FormatKnots(RiderPawn->GetBoardVelocity().Size2D()), HeadingDeg));

	const UWindComponent* WindComp = RiderPawn->GetWind();
	// Sampled at the wind field's reference height (10 m), the wind forecasts quote.
	const FVector WindVec = WindComp ? WindComp->GetWindAt(RiderPawn->GetActorLocation() + FVector(0.0f, 0.0f, WindComp->ReferenceHeightCm)) : FVector::ZeroVector;
	const float GustFactor = WindComp ? WindComp->GetGustFactorAt(RiderPawn->GetActorLocation()) : 1.0f;
	const TCHAR* GustLabel = GustFactor > 1.12f ? TEXT("  GUST") : (GustFactor < 0.88f ? TEXT("  LULL") : TEXT(""));
	const UKiteComponent* Kite = RiderPawn->GetKite();
	Lines.Add(FString::Printf(TEXT("WIND: %s (x%.2f)%s%s"), *FormatKnots(WindVec.Size()), GustFactor,
		Kite ? *FString::Printf(TEXT("  |  KITE %.0f m"), Kite->AreaM2) : TEXT(""), GustLabel));

	if (const UBoardMovementComponent* BoardMove = RiderPawn->GetBoardMovement())
	{
		const EBoardState BoardState = BoardMove->GetBoardState();
		FString StateStr = BoardMove->IsFloating() ? TEXT("STATE: Floating - get the kite pulling") : TEXT("STATE: Getting up");
		if (BoardState == EBoardState::Planing)
		{
			StateStr = BoardMove->GetLoadAmount() > 0.05f
				? FString::Printf(TEXT("STATE: Planing  -  LOADING %.0f%%"), BoardMove->GetLoadAmount() * 100.0f)
				: FString(TEXT("STATE: Planing"));
		}
		else if (BoardState == EBoardState::Airborne)
		{
			StateStr = FString::Printf(TEXT("STATE: Airborne (%.1fm)"), BoardMove->GetCurrentJumpHeight() / 100.0f);
		}
		else if (BoardState == EBoardState::Landing)
		{
			StateStr = BoardMove->IsCrashing() ? TEXT("STATE: Crash!") : TEXT("STATE: Clean Landing");
		}
		Lines.Add(StateStr);
		Lines.Add(FString::Printf(TEXT("JUMP: Best %.1f m high, %.0f m far | Last %.1f m, %.0f m"),
			KiteUnits::CmToM(BoardMove->GetBestJumpHeight()), KiteUnits::CmToM(BoardMove->GetBestJumpDistance()),
			KiteUnits::CmToM(BoardMove->GetLastJumpApexHeight()), KiteUnits::CmToM(BoardMove->GetLastJumpDistance())));
	}

	const float Steer = RiderPawn->GetCurrentSteerInput();
	const TCHAR* SteerSide = Steer < -0.05f ? TEXT("L") : (Steer > 0.05f ? TEXT("R") : TEXT("-"));
	Lines.Add(FString::Printf(TEXT("BAR: %.0f%% sheeted in   STEER %s %.0f%%   KITE STEER %+.0f%%%s"), RiderPawn->GetCurrentSheetInput() * 100.0f,
		SteerSide, FMath::Abs(Steer) * 100.0f, Kite ? Kite->GetAppliedSteer() * 100.0f : 0.0f, RiderPawn->IsMotionBarActive() ? TEXT("   (motion bar)") : TEXT("")));
	if (Kite)
	{
		Lines.Add(FString::Printf(TEXT("LINES: %.0f N   AZ %+.0f  EL %.0f  CLOCK %+.0f  DEPTH %.0f"), Kite->GetLineTensionN(), Kite->GetAzimuthDeg(),
			Kite->GetElevationDeg(), Kite->GetClockDeg(), Kite->GetWindowDepthDeg()));
	}
	const FBarState& BarState = RiderPawn->GetBarState();
	if (RiderPawn->IsBarLost())
	{
		Lines.Add(TEXT("BAR LOST"));
	}
	else if (!BarState.bHooked)
	{
		Lines.Add(FString::Printf(TEXT("UNHOOKED   ARMS OUT %.0f%%   OVER GRIP %.2f s"), RiderPawn->GetArmExtension() * 100.0f, BarState.OverGripSeconds));
	}
	else
	{
		Lines.Add(FString::Printf(TEXT("HOOKED   PULLED IN %.0f%%"), RiderPawn->GetCurrentSheetInput() * 100.0f));
	}
	return Lines;
}

TArray<FString> AKiteSurfHUD::GetDebugOverlayLines() const
{
	if (!IsDebugOverlayEnabled())
	{
		return TArray<FString>();
	}
	return BuildDebugLines(Cast<AKiteRiderPawn>(GetOwningPawn()), GetWorld());
}

void AKiteSurfHUD::DrawDebugOverlay()
{
	const TArray<FString> Lines = GetDebugOverlayLines();
	if (Lines.Num() == 0)
	{
		return;
	}
	const FKiteHUDLayout& L = Layout;
	const float Size = FMath::Max(11.0f, L.Px(14.0f));
	const float LineH = Size * 1.3f;
	float W = 0.0f;
	for (const FString& Line : Lines)
	{
		W = FMath::Max(W, KiteHUDDraw::TextSize(Line, Size).X);
	}
	const float Pad = L.Px(10.0f);
	const FVector2D Origin(L.SpeedBox.Min.X, FMath::Max(L.SpeedBox.Max.Y, L.CompassBox.Max.Y) + L.Px(KiteHUDGrid::Gap));
	KiteHUDDraw::Panel(Canvas, FBox2D(Origin, Origin + FVector2D(W + 2.0f * Pad, LineH * Lines.Num() + 2.0f * Pad)), L.Scale, KiteHUDPalette::GlassStrong, KiteHUDPalette::Gold);
	float Y = Origin.Y + Pad;
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		KiteHUDDraw::Text(Canvas, Lines[Index], FVector2D(Origin.X + Pad + L.Px(6.0f), Y), Size, EKiteHUDFont::Regular, Index == 0 ? KiteHUDPalette::Good : KiteHUDPalette::InkDim, EKiteHUDAlign::Left, false);
		Y += LineH;
	}
}

void AKiteSurfHUD::DrawSpeed(AKiteRiderPawn* RiderPawn)
{
	using namespace KiteHUDPalette;
	const FKiteHUDLayout& L = Layout;
	const FBox2D Box = L.SpeedBox;
	KiteHUDDraw::Panel(Canvas, Box, L.Scale);
	const float PadX = L.Px(18.0f);
	const FVector2D Caption(Box.Min.X + PadX, Box.Min.Y + L.Px(20.0f));
	KiteHUDDraw::Text(Canvas, TEXT("SPEED"), Caption, L.Type(KiteHUDType::Caption), EKiteHUDFont::Bold, InkDim);
	// Whole knots: tenths would flicker, and a glance needs only the number.
	const FString Number = FString::Printf(TEXT("%.0f"), Gauges.SpeedKnots);
	const FVector2D NumberPos(Caption.X, Caption.Y + L.Px(16.0f));
	const FVector2D NumberSize = KiteHUDDraw::Text(Canvas, Number, NumberPos, L.Type(KiteHUDType::Big), EKiteHUDFont::Bold, Ink);
	const float UnitSize = L.Type(KiteHUDType::Body);
	KiteHUDDraw::Text(Canvas, TEXT("kn"), FVector2D(NumberPos.X + NumberSize.X + L.Px(6.0f), NumberPos.Y + NumberSize.Y * 0.78f - UnitSize), UnitSize, EKiteHUDFont::Bold, InkDim);

	// The best landed height, at the right: the number to beat.
	const UBoardMovementComponent* Board = RiderPawn ? RiderPawn->GetBoardMovement() : nullptr;
	if (Board && Board->GetBestJumpHeight() >= 100.0f)
	{
		const float Right = Box.Max.X - PadX;
		KiteHUDDraw::Text(Canvas, TEXT("BEST"), FVector2D(Right, Caption.Y), L.Type(KiteHUDType::Caption), EKiteHUDFont::Bold, Fade(Gold, 0.85f), EKiteHUDAlign::Right);
		KiteHUDDraw::Text(Canvas, FString::Printf(TEXT("%.1f m"), KiteUnits::CmToM(Board->GetBestJumpHeight())), FVector2D(Right, Caption.Y + L.Px(20.0f)), L.Type(KiteHUDType::Title), EKiteHUDFont::Bold, Gold, EKiteHUDAlign::Right);
	}
}

void AKiteSurfHUD::DrawWindFlag(AKiteRiderPawn* RiderPawn)
{
	using namespace KiteHUDPalette;
	const UWindComponent* WindComp = RiderPawn ? RiderPawn->GetWind() : nullptr;
	if (!WindComp)
	{
		return;
	}
	const FKiteHUDLayout& L = Layout;
	const FVector2D C = L.CompassCentre;
	const float R = L.CompassRadius;
	const float GustFactor = WindComp->GetGustFactorAt(RiderPawn->GetActorLocation());
	const bool bGust = GustFactor > 1.12f;
	const bool bLull = GustFactor < 0.88f;
	const FLinearColor Arrow = bGust ? Warn : Ink;

	// A dial seen from above with the top the way the camera looks: glass, a ring, a tick every 45 degrees.
	KiteHUDDraw::Circle(Canvas, C, R + L.Px(8.0f), Glass, 1.5f);
	KiteHUDDraw::Arc(Canvas, C, R, L.Px(2.0f), 0.0f, 360.0f, Fade(Ink, 0.35f), Fade(Ink, 0.35f), false);
	for (int32 Tick = 1; Tick < 8; ++Tick)
	{
		const float A = 45.0f * Tick;
		KiteHUDDraw::Line(Canvas, KiteHUDDraw::OnDial(C, R - L.Px(Tick % 2 ? 4.0f : 7.0f), A), KiteHUDDraw::OnDial(C, R, A), L.Px(1.5f), Fade(Ink, 0.35f), false);
	}
	// "You look this way": a notch at the top.
	const FVector2D Top = KiteHUDDraw::OnDial(C, R + L.Px(1.0f), 0.0f);
	const FVector2D Notch[3] = { Top + FVector2D(-L.Px(6.0f), -L.Px(7.0f)), Top + FVector2D(L.Px(6.0f), -L.Px(7.0f)), Top + FVector2D(0.0f, L.Px(3.0f)) };
	KiteHUDDraw::ConvexPolygon(Canvas, Notch, Ink);

	// The wind: an arrow across the dial the way it blows, eased round as the view turns.
	if (Gauges.WindKnots > 0.5f)
	{
		const float A = Gauges.WindScreenDeg;
		const FVector2D Tip = KiteHUDDraw::OnDial(C, R * 0.84f, A);
		const FVector2D Tail = KiteHUDDraw::OnDial(C, R * 0.84f, A + 180.0f);
		const FVector2D Dir = (Tip - Tail).GetSafeNormal();
		const FVector2D Across(-Dir.Y, Dir.X);
		const float HeadLength = L.Px(17.0f);
		// A dark underlay keeps the white arrow visible against a white cloud.
		KiteHUDDraw::Line(Canvas, Tail, Tip - Dir * HeadLength * 0.5f, L.Px(7.0f), FLinearColor(0.0f, 0.03f, 0.06f, 0.3f), true, L.Px(1.5f));
		KiteHUDDraw::Line(Canvas, Tail, Tip - Dir * HeadLength * 0.8f, L.Px(4.0f), Fade(Arrow, 0.9f), true);
		const FVector2D Head[3] = { Tip, Tip - Dir * HeadLength + Across * L.Px(9.0f), Tip - Dir * HeadLength - Across * L.Px(9.0f) };
		KiteHUDDraw::ConvexPolygon(Canvas, Head, Arrow);
	}
	// Its strength in the middle, on a dark disc so the arrow never runs through the number.
	KiteHUDDraw::Circle(Canvas, C, L.Px(23.0f), FLinearColor(0.01f, 0.04f, 0.08f, 0.82f), 1.0f);
	KiteHUDDraw::Text(Canvas, FString::Printf(TEXT("%.0f"), Gauges.WindKnots), C - FVector2D(0.0f, L.Px(17.0f)), L.Px(24.0f), EKiteHUDFont::Bold, bGust ? Warn : Ink, EKiteHUDAlign::Centre, false);
	KiteHUDDraw::Text(Canvas, TEXT("kn"), C + FVector2D(0.0f, L.Px(5.0f)), L.Px(12.0f), EKiteHUDFont::Bold, InkDim, EKiteHUDAlign::Centre, false);

	// Gusts and lulls are what the rider sheets and steers for: called out under the dial.
	if (bGust || bLull)
	{
		// On the dial's bottom rim, half over the glass.
		KiteHUDDraw::Chip(Canvas, bGust ? TEXT("GUST") : TEXT("LULL"), C.X, C.Y + R - L.Px(4.0f), L.Type(KiteHUDType::Caption),
			bGust ? FLinearColor(0.08f, 0.04f, 0.0f) : InkDim, bGust ? Fade(Warn, 0.92f) : GlassStrong, L.Scale);
	}
}

void AKiteSurfHUD::DrawWindWindowArc(AKiteRiderPawn* RiderPawn)
{
	using namespace KiteHUDPalette;
	const UKiteComponent* KiteComp = RiderPawn ? RiderPawn->GetKite() : nullptr;
	if (!KiteComp)
	{
		return;
	}
	const FKiteHUDLayout& L = Layout;
	const FVector2D C = L.WindowCentre;
	const float R = L.WindowRadius;
	const bool bLooping = KiteComp->IsLooping();

	// The window seen from the rider looking downwind: the arc is its edge from the left horizon over the
	// zenith to the right, the water is the base. Warm in the middle, where the power is, cool at the edge.
	KiteHUDDraw::Pie(Canvas, C, R + L.Px(12.0f), -90.0f, 90.0f, Glass, Glass, 1.5f);
	KiteHUDDraw::Pie(Canvas, C, R, -90.0f, 90.0f, Fade(Kite, 0.5f), FLinearColor(Accent.R, Accent.G, Accent.B, 0.08f), 1.0f);
	KiteHUDDraw::Arc(Canvas, C, R, L.Px(2.5f), -90.0f, 90.0f, Fade(Ink, 0.75f), Fade(Ink, 0.75f), true);
	KiteHUDDraw::Line(Canvas, C - FVector2D(R, 0.0f), C + FVector2D(R, 0.0f), L.Px(1.5f), Fade(Ink, 0.35f), false);
	// Clock ticks at 9, 10:30, 12, 1:30 and 3.
	for (const float A : { -90.0f, -45.0f, 0.0f, 45.0f, 90.0f })
	{
		KiteHUDDraw::Line(Canvas, KiteHUDDraw::OnDial(C, R - L.Px(8.0f), A), KiteHUDDraw::OnDial(C, R + L.Px(4.0f), A), L.Px(2.0f), Fade(Ink, 0.7f), true);
	}

	// The kite: on the arc at the window's edge, towards the middle as it goes deeper into the window.
	const float Ring = R * FMath::Cos(FMath::DegreesToRadians(Gauges.KiteDepthDeg));
	const FVector2D Marker = KiteHUDDraw::OnDial(C, Ring, Gauges.KiteClockDeg);
	KiteHUDDraw::Line(Canvas, C, Marker, L.Px(1.5f), Fade(Kite, 0.55f), false);
	const float Seconds = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0f;
	const float LoopPulse = bLooping ? 0.5f + 0.5f * FMath::Sin(Seconds * 9.0f) : 0.0f;
	KiteHUDDraw::Circle(Canvas, Marker, L.Px(14.0f + 6.0f * LoopPulse), Fade(Kite, 0.28f + 0.2f * LoopPulse), L.Px(3.0f));
	// A kite glyph pointing away from the rider, as the real kite's leading edge does.
	FVector2D Out = (Marker - C).GetSafeNormal();
	if (Out.IsNearlyZero())
	{
		Out = FVector2D(0.0f, -1.0f);
	}
	const FVector2D Side(-Out.Y, Out.X);
	const FVector2D Glyph[4] = {
		Marker + Out * L.Px(9.0f),
		Marker + Side * L.Px(8.0f) + Out * L.Px(1.0f),
		Marker - Out * L.Px(7.0f),
		Marker - Side * L.Px(8.0f) + Out * L.Px(1.0f),
	};
	KiteHUDDraw::ConvexPolygon(Canvas, Glyph, KiteComp->IsCrashed() ? Danger : Kite);
	KiteHUDDraw::Circle(Canvas, Marker + Out * L.Px(1.0f), L.Px(2.2f), Ink, 1.0f);

	// A lesson's cue on the arc: target zones, the ghost kite, the timing ring around the marker.
	LessonLayer.DrawArcCue(*this, C, R);

	KiteHUDDraw::Text(Canvas, TEXT("WIND WINDOW"), C + FVector2D(0.0f, L.Px(6.0f)), L.Type(KiteHUDGrid::WindowCaptionType), EKiteHUDFont::Bold, Fade(InkDim, 0.85f), EKiteHUDAlign::Centre);
}

FString AKiteSurfHUD::FormatFPS(float RealFrameSeconds)
{
	return FString::Printf(TEXT("FPS: %.0f"), RealFrameSeconds > 0.0f ? 1.0f / RealFrameSeconds : 0.0f);
}

float AKiteSurfHUD::GetRealFrameSeconds(const UWorld* World)
{
	return World ? World->DeltaRealTimeSeconds : 0.0f;
}

bool AKiteSurfHUD::IsNewBestJump(float ApexCm, float BestLandedBeforeCm, bool bLandedClean)
{
	return bLandedClean && BestLandedBeforeCm > 0.0f && ApexCm > BestLandedBeforeCm;
}

bool AKiteSurfHUD::ShouldShowNewBest() const
{
	const bool bCrashCard = !JumpCardText.IsEmpty() && JumpCardGrade == ELandingGrade::Crash;
	return !JumpReadoutText.IsEmpty() && bJumpReadoutNewBest && !bJumpReadoutLive && !bCrashCard;
}

namespace KiteSurfHUDPrivate
{
	/** A dial angle on the power ring: its track runs 270 degrees, from bottom left round over the top to bottom right. */
	constexpr float PowerRingStartDeg = -135.0f;
	constexpr float PowerRingSweepDeg = 270.0f;
}

void AKiteSurfHUD::DrawPowerGauge(AKiteRiderPawn* RiderPawn)
{
	using namespace KiteHUDPalette;
	const UKiteComponent* KiteComp = RiderPawn ? RiderPawn->GetKite() : nullptr;
	if (!KiteComp)
	{
		return;
	}
	const FKiteHUDLayout& L = Layout;
	const FVector2D C = L.PowerCentre;
	const float R = L.PowerRadius;
	const float Thickness = L.Px(10.0f);
	const bool bLooping = KiteComp->IsLooping();
	const float Surge = Gauges.PowerSurge;
	const float End = KiteSurfHUDPrivate::PowerRingStartDeg + KiteSurfHUDPrivate::PowerRingSweepDeg;

	KiteHUDDraw::Circle(Canvas, C, R + L.Px(14.0f), Glass, 1.5f);
	// A surge (a gust, a sent kite, the pop): a halo round the ring that flares and fades.
	if (Surge > 0.0f)
	{
		KiteHUDDraw::Arc(Canvas, C, R + L.Px(5.0f) + L.Px(4.0f) * Surge, L.Px(3.0f + 9.0f * Surge), KiteSurfHUDPrivate::PowerRingStartDeg, End, Fade(Warn, 0.5f * Surge), Fade(Warn, 0.5f * Surge), true, L.Px(4.0f));
	}
	KiteHUDDraw::Arc(Canvas, C, R, Thickness, KiteSurfHUDPrivate::PowerRingStartDeg, End, bLooping ? Fade(Kite, 0.35f) : Track, bLooping ? Fade(Kite, 0.35f) : Track, true);
	const float Fill = Gauges.TensionFraction;
	if (Fill > 0.003f)
	{
		KiteHUDDraw::Arc(Canvas, C, R, Thickness, KiteSurfHUDPrivate::PowerRingStartDeg, KiteSurfHUDPrivate::PowerRingStartDeg + KiteSurfHUDPrivate::PowerRingSweepDeg * Fill, PowerColor(0.0f), PowerColor(Fill), true);
	}
	// The rider's weight: past it the kite lifts the rider.
	const float WeightDeg = KiteSurfHUDPrivate::PowerRingStartDeg + KiteSurfHUDPrivate::PowerRingSweepDeg * Gauges.RiderWeightFraction;
	KiteHUDDraw::Line(Canvas, KiteHUDDraw::OnDial(C, R - Thickness * 0.5f - L.Px(3.0f), WeightDeg), KiteHUDDraw::OnDial(C, R + Thickness * 0.5f + L.Px(3.0f), WeightDeg), L.Px(2.5f), Ink, false);
	KiteHUDDraw::Text(Canvas, TEXT("1g"), KiteHUDDraw::OnDial(C, R + Thickness + L.Px(9.0f), WeightDeg) - FVector2D(0.0f, L.Px(8.0f)), L.Type(13.0f), EKiteHUDFont::Bold, InkDim, EKiteHUDAlign::Centre);

	// Unhooked, the grip meter runs inside the ring: the pull against the grip limit (the tick), green,
	// orange near it, red past it, with the ring flashing red while the hands slip.
	const FBarState& BarState = RiderPawn->GetBarState();
	const bool bUnhooked = !BarState.bHooked;
	if (bUnhooked && !RiderPawn->IsBarLost())
	{
		const float GripR = R - Thickness * 0.5f - L.Px(7.0f);
		const float FullScale = 1.5f;
		const float Grip = Gauges.Grip;
		const FLinearColor GripColor = Grip > 1.0f ? Danger : (Grip > 0.8f ? Warn : Good);
		KiteHUDDraw::Arc(Canvas, C, GripR, L.Px(4.0f), KiteSurfHUDPrivate::PowerRingStartDeg, End, Track, Track, true);
		KiteHUDDraw::Arc(Canvas, C, GripR, L.Px(4.0f), KiteSurfHUDPrivate::PowerRingStartDeg, KiteSurfHUDPrivate::PowerRingStartDeg + KiteSurfHUDPrivate::PowerRingSweepDeg * FMath::Clamp(Grip / FullScale, 0.0f, 1.0f), GripColor, GripColor, true);
		const float LimitDeg = KiteSurfHUDPrivate::PowerRingStartDeg + KiteSurfHUDPrivate::PowerRingSweepDeg / FullScale;
		KiteHUDDraw::Line(Canvas, KiteHUDDraw::OnDial(C, GripR - L.Px(5.0f), LimitDeg), KiteHUDDraw::OnDial(C, GripR + L.Px(5.0f), LimitDeg), L.Px(2.0f), Ink, false);
		const float Slip = FMath::Clamp(BarState.OverGripSeconds / FMath::Max(RiderPawn->BarTunables.GripLimitSeconds, 0.01f), 0.0f, 1.0f);
		if (Slip > 0.0f)
		{
			KiteHUDDraw::Arc(Canvas, C, R, Thickness + L.Px(4.0f), KiteSurfHUDPrivate::PowerRingStartDeg, End, Fade(Danger, 0.25f + 0.45f * Slip), Fade(Danger, 0.25f + 0.45f * Slip), true);
		}
	}

	DrawControlBar(RiderPawn);

	// Under the ring: what the rider must know about the bar and the kite right now.
	TArray<TPair<FString, FLinearColor>> Chips;
	if (!RotateCueText.IsEmpty())
	{
		Chips.Emplace(RotateCueText, Accent);
	}
	if (RiderPawn->IsBarLost())
	{
		Chips.Emplace(TEXT("BAR LOST"), Danger);
	}
	else if (bUnhooked)
	{
		Chips.Emplace(TEXT("UNHOOKED"), Warn);
	}
	if (bLooping)
	{
		Chips.Emplace(TEXT("LOOP"), Kite);
	}
	if (RiderPawn->IsMotionBarActive())
	{
		Chips.Emplace(TEXT("MOTION"), Accent);
	}
	if (Chips.Num() > 0)
	{
		const float Size = L.Type(KiteHUDType::Caption);
		const float Gap = L.Px(6.0f);
		float Total = 0.0f;
		TArray<float> Widths;
		for (const TPair<FString, FLinearColor>& Chip : Chips)
		{
			Widths.Add(KiteHUDDraw::TextSize(Chip.Key, Size, EKiteHUDFont::Bold).X + 1.3f * Size);
			Total += Widths.Last();
		}
		Total += Gap * (Chips.Num() - 1);
		float X = C.X - Total * 0.5f;
		for (int32 Index = 0; Index < Chips.Num(); ++Index)
		{
			KiteHUDDraw::Chip(Canvas, Chips[Index].Key, X + Widths[Index] * 0.5f, C.Y + R + L.Px(KiteSurfHUDPrivate::PowerChipRowOffset), Size, Chips[Index].Value, GlassStrong, L.Scale);
			X += Widths[Index] + Gap;
		}
	}
}

void AKiteSurfHUD::GetBarEnds(float Steer, float Sheet, const FVector2D& ThrowTop, float ThrowLength, float HalfWidth, float MaxTiltDeg, FVector2D& OutLeftEnd, FVector2D& OutRightEnd)
{
	const FVector2D BarCentre(ThrowTop.X, ThrowTop.Y + FMath::Clamp(Sheet, 0.0f, 1.0f) * ThrowLength);
	const float TiltRad = FMath::DegreesToRadians(FMath::Clamp(Steer, -1.0f, 1.0f) * MaxTiltDeg);
	const FVector2D HalfBar(HalfWidth * FMath::Cos(TiltRad), HalfWidth * FMath::Sin(TiltRad));
	OutLeftEnd = BarCentre - HalfBar;
	OutRightEnd = BarCentre + HalfBar;
}

float AKiteSurfHUD::ComputeGripMeterFraction(float TensionN, float BodyWeightN, float GripLimitBW)
{
	return FMath::Max(TensionN, 0.0f) / FMath::Max(BodyWeightN, 1.0f) / FMath::Max(GripLimitBW, 0.01f);
}

void AKiteSurfHUD::DrawControlBar(AKiteRiderPawn* RiderPawn)
{
	using namespace KiteHUDPalette;
	UKiteComponent* KiteComp = RiderPawn ? RiderPawn->GetKite() : nullptr;
	if (!KiteComp)
	{
		return;
	}
	const FKiteHUDLayout& L = Layout;
	const FVector2D C = L.PowerCentre;
	const float R = L.PowerRadius;
	const bool bLooping = KiteComp->IsLooping();
	const bool bFlying = !KiteComp->IsCrashed() && KiteComp->AreLinesTaut();
	const bool bUnhooked = !RiderPawn->GetBarState().bHooked;
	const bool bBarLost = RiderPawn->IsBarLost();

	// The throw: the bar slides down it as it is pulled in, and tilts towards the hand that pulls.
	const FVector2D ThrowTop(C.X, C.Y - R * 0.30f);
	const float ThrowLength = R * 0.40f;
	const float HalfBar = R * 0.50f;
	const float LinesTopY = C.Y - R * 0.66f;
	FVector2D LeftEnd;
	FVector2D RightEnd;
	GetBarEnds(Gauges.Steer, Gauges.Sheet, ThrowTop, ThrowLength, HalfBar, AKiteRiderPawn::FullBarTiltDeg, LeftEnd, RightEnd);
	const FVector2D ChickenLoop(C.X, ThrowTop.Y + ThrowLength + R * 0.17f);

	// Lines glow with the load in them and go dull red when slack.
	const FLinearColor LineColor = bFlying
		? FMath::Lerp(Fade(Ink, 0.45f), Fade(Kite, 0.95f), Gauges.TensionFraction)
		: Fade(Danger, 0.5f);
	KiteHUDDraw::Line(Canvas, FVector2D(C.X, LinesTopY), ChickenLoop, L.Px(1.5f), LineColor, false);
	KiteHUDDraw::Line(Canvas, LeftEnd, FVector2D(C.X - R * 0.15f, LinesTopY), L.Px(1.3f), LineColor, false);
	KiteHUDDraw::Line(Canvas, RightEnd, FVector2D(C.X + R * 0.15f, LinesTopY), L.Px(1.3f), LineColor, false);
	// The ends of the throw, faint.
	for (const float Y : { ThrowTop.Y, ThrowTop.Y + ThrowLength })
	{
		KiteHUDDraw::Line(Canvas, FVector2D(C.X - L.Px(5.0f), Y), FVector2D(C.X + L.Px(5.0f), Y), L.Px(1.5f), Fade(Ink, 0.35f), false);
	}

	// The bar: red on the left hand as on a real bar, lit orange while looping.
	const FVector2D BarCentre = (LeftEnd + RightEnd) * 0.5f;
	const float BarThickness = L.Px(7.0f);
	KiteHUDDraw::Line(Canvas, LeftEnd, BarCentre, BarThickness, BarLeft, true);
	KiteHUDDraw::Line(Canvas, BarCentre, RightEnd, BarThickness, bLooping ? Kite : Ink, true);

	// The chicken loop: a ring on the harness hook while hooked in; unhooked it hangs open, lifted off the
	// hook, in orange; struck through in red once the bar is lost. The chips under the ring say it in words.
	{
		const FLinearColor LoopColor = bBarLost ? Danger : (bUnhooked ? Warn : Fade(Ink, 0.9f));
		const float LoopR = L.Px(5.0f);
		const float T = L.Px(2.2f);
		if (!bUnhooked)
		{
			KiteHUDDraw::Arc(Canvas, ChickenLoop, LoopR, T, 0.0f, 360.0f, LoopColor, LoopColor, false);
			// The hook it sits on.
			KiteHUDDraw::Line(Canvas, ChickenLoop + FVector2D(-L.Px(7.0f), LoopR + L.Px(3.0f)), ChickenLoop + FVector2D(L.Px(7.0f), LoopR + L.Px(3.0f)), L.Px(2.5f), Fade(Ink, 0.5f), true);
		}
		else
		{
			const FVector2D Lifted = ChickenLoop - FVector2D(0.0f, L.Px(3.0f));
			KiteHUDDraw::Arc(Canvas, Lifted, LoopR, T, 35.0f, 325.0f, LoopColor, LoopColor, true);
			KiteHUDDraw::Line(Canvas, ChickenLoop + FVector2D(-L.Px(7.0f), LoopR + L.Px(5.0f)), ChickenLoop + FVector2D(L.Px(7.0f), LoopR + L.Px(5.0f)), L.Px(2.5f), Fade(Ink, 0.3f), true);
		}
		if (bBarLost)
		{
			KiteHUDDraw::Line(Canvas, ChickenLoop + FVector2D(-L.Px(8.0f), -L.Px(8.0f)), ChickenLoop + FVector2D(L.Px(8.0f), L.Px(8.0f)), L.Px(2.0f), Danger, true);
		}
	}

	// Across the ring's opening: the steer, filled from the middle towards the hand that pulls, with what
	// actually reaches the kite as a dot (they differ while the assist flies the kite, and match looping).
	const float TrackY = C.Y + R * 0.86f;
	const float TrackHalf = R * 0.48f;
	const float TrackT = L.Px(6.0f);
	KiteHUDDraw::Line(Canvas, FVector2D(C.X - TrackHalf, TrackY), FVector2D(C.X + TrackHalf, TrackY), TrackT, Track, true);
	if (FMath::Abs(Gauges.Steer) > 0.01f)
	{
		KiteHUDDraw::Line(Canvas, FVector2D(C.X, TrackY), FVector2D(C.X + TrackHalf * Gauges.Steer, TrackY), TrackT, Accent, true);
	}
	KiteHUDDraw::Line(Canvas, FVector2D(C.X, TrackY - L.Px(6.0f)), FVector2D(C.X, TrackY + L.Px(6.0f)), L.Px(1.5f), Fade(Ink, 0.6f), false);
	KiteHUDDraw::Circle(Canvas, FVector2D(C.X + TrackHalf * Gauges.AppliedSteer, TrackY), L.Px(4.5f), Kite, 1.0f);
}


void AKiteSurfHUD::UpdateTutorialHint()
{
	TutorialHintLines.Reset();
	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	if (const USchoolOnboardingSubsystem* Onboarding = GameInstance ? GameInstance->GetSubsystem<USchoolOnboardingSubsystem>() : nullptr)
	{
		TutorialHintLines = Onboarding->GetHintLines(FindLessonDirector());
	}
}

float AKiteSurfHUD::DrawTutorialHint(float ScreenW, float ScreenH, float Top)
{
	if (TutorialHintLines.Num() == 0)
	{
		return Top;
	}
	// Sized with the HUD, centred between the gauge columns.
	const float Ui = FMath::Max(Layout.Scale, 0.85f);
	const float Pad = 12.0f * Ui;
	const float Spacing = 4.0f * Ui;
	const float Stripe = 8.0f * Ui;
	TArray<float> Scales;
	TArray<FVector2D> Sizes;
	float InnerW = 0.0f;
	float InnerH = 0.0f;
	// Measured for a text column MaxInnerW wide: lines that would not fit are shrunk.
	auto Measure = [&](float MaxInnerW)
	{
		Scales.Reset();
		Sizes.Reset();
		InnerW = 0.0f;
		InnerH = 0.0f;
		for (int32 I = 0; I < TutorialHintLines.Num(); ++I)
		{
			// The first line is the title: larger.
			float Scale = (I == 0 ? 1.25f : 1.05f) * Ui;
			float W = 0.0f;
			float H = 0.0f;
			GetTextSize(TutorialHintLines[I], W, H, nullptr, Scale);
			if (W > MaxInnerW && W > 0.0f)
			{
				Scale *= MaxInnerW / W;
				GetTextSize(TutorialHintLines[I], W, H, nullptr, Scale);
			}
			Scales.Add(Scale);
			Sizes.Add(FVector2D(W, H));
			InnerW = FMath::Max(InnerW, W);
			InnerH += H + Spacing;
		}
		InnerH -= Spacing;
	};
	// Centred between the gauge columns and clear of the touch buttons (below them if it does not fit beside).
	Measure(760.0f * Ui - 2.0f * Pad);
	const FBox2D Placed = Layout.PlaceCentred(Top, InnerW + 2.0f * Pad + Stripe, InnerH + 2.0f * Pad, 360.0f * Ui);
	Measure(FMath::Max(static_cast<float>(Placed.GetSize().X) - Stripe - 2.0f * Pad, 1.0f));
	const float BoxW = InnerW + 2.0f * Pad;
	const float BoxH = InnerH + 2.0f * Pad;
	Top = static_cast<float>(Placed.Min.Y);
	const float BoxX = FMath::Clamp(ScreenW * 0.5f - (BoxW - Stripe) * 0.5f, static_cast<float>(Placed.Min.X) + Stripe, FMath::Max(static_cast<float>(Placed.Max.X) - BoxW, static_cast<float>(Placed.Min.X) + Stripe));
	const FLinearColor Green = KiteHUDPalette::Good;
	KiteHUDDraw::Panel(Canvas, FBox2D(FVector2D(BoxX - Stripe, Top), FVector2D(BoxX + BoxW, Top + BoxH)), Ui, KiteHUDPalette::GlassStrong, Green);
	float Y = Top + Pad;
	for (int32 I = 0; I < TutorialHintLines.Num(); ++I)
	{
		DrawText(TutorialHintLines[I], I == 0 ? Green : KiteHUDPalette::Ink, BoxX + Pad, Y, nullptr, Scales[I]);
		Y += Sizes[I].Y + Spacing;
	}
	return Top + BoxH;
}

FString AKiteSurfHUD::FormatSessionClock(float SecondsLeft)
{
	const int32 Whole = FMath::Max(FMath::CeilToInt(SecondsLeft - KINDA_SMALL_NUMBER), 0);
	return FString::Printf(TEXT("%d:%02d"), Whole / 60, Whole % 60);
}

FString AKiteSurfHUD::FormatSessionSlot(const FJumpRecord& Counting)
{
	FString Slot = FString::Printf(TEXT("%.1f"), FBestThreeSession::Paid(Counting));
	if (Counting.RepeatFactor < 0.999f)
	{
		Slot += FString::Printf(TEXT(" x%.2f"), Counting.RepeatFactor);
	}
	return Slot;
}

TArray<FString> AKiteSurfHUD::FormatSessionPanel(const FBestThreeSession& Session)
{
	TArray<FString> Lines;
	FString Header = FString::Printf(TEXT("SESSION %s"), *FormatSessionClock(Session.GetTimeLeft()));
	if (Session.GetPhase() == EBestThreePhase::Overtime)
	{
		Header += TEXT("  OVERTIME");
	}
	Lines.Add(Header);
	const TArray<FJumpRecord> Counting = Session.GetCounting();
	for (int32 Slot = 0; Slot < FMath::Max(Session.Settings.CountingJumps, 0); ++Slot)
	{
		Lines.Add(FString::Printf(TEXT("%d  %s"), Slot + 1, Counting.IsValidIndex(Slot) ? *FormatSessionSlot(Counting[Slot]) : TEXT("--")));
	}
	return Lines;
}

TArray<FString> AKiteSurfHUD::FormatSessionResults(const FBestThreeSession& Session, float PreviousBest, bool bHadPreviousBest, bool bNewBest)
{
	TArray<FString> Lines;
	const int32 Seconds = FMath::RoundToInt(Session.GetDuration());
	Lines.Add(FString::Printf(TEXT("SESSION OVER  (%d s)"), Seconds));
	Lines.Add(FString::Printf(TEXT("TOTAL  %.1f"), Session.GetTotal()));
	if (bNewBest)
	{
		Lines.Add(TEXT("NEW BEST"));
	}
	const TArray<FJumpRecord> Counting = Session.GetCounting();
	for (int32 Rank = 0; Rank < Counting.Num(); ++Rank)
	{
		const FJumpRecord& Jump = Counting[Rank];
		Lines.Add(FString::Printf(TEXT("%d  %s  %.1f m  %.1f pts"), Rank + 1, Jump.TrickName.IsEmpty() ? TEXT("Jump") : *Jump.TrickName,
			KiteUnits::CmToM(Jump.ApexHeightCm), FBestThreeSession::Paid(Jump)));
	}
	if (Counting.Num() == 0)
	{
		Lines.Add(TEXT("No jumps counted"));
	}
	if (!bHadPreviousBest)
	{
		Lines.Add(FString::Printf(TEXT("First %d s session"), Seconds));
	}
	else
	{
		Lines.Add(FString::Printf(TEXT("%s  %.1f"), bNewBest ? TEXT("Previous best") : TEXT("Local best"), PreviousBest));
	}
	return Lines;
}

TArray<FString> AKiteSurfHUD::GetSessionLines() const
{
	const UWorld* World = GetWorld();
	const UTrickSessionSubsystem* Sessions = World ? World->GetSubsystem<UTrickSessionSubsystem>() : nullptr;
	if (!Sessions)
	{
		return TArray<FString>();
	}
	if (Sessions->IsSessionActive())
	{
		return FormatSessionPanel(Sessions->GetSession());
	}
	if (Sessions->IsShowingResults())
	{
		return FormatSessionResults(Sessions->GetSession(), Sessions->GetPreviousBest(), Sessions->HadPreviousBest(), Sessions->IsNewBest());
	}
	return TArray<FString>();
}

void AKiteSurfHUD::DrawSession(float ScreenW, float ScreenH)
{
	const UWorld* World = GetWorld();
	const UTrickSessionSubsystem* Sessions = World ? World->GetSubsystem<UTrickSessionSubsystem>() : nullptr;
	const TArray<FString> Lines = GetSessionLines();
	if (!Sessions || Lines.Num() == 0)
	{
		return;
	}
	// Sized with the HUD and placed inside its safe area, so it holds its place at any resolution.
	const float UiScale = FMath::Max(Layout.Scale, 0.85f);
	const float Margin = Layout.TopY;
	const FLinearColor Gold = KiteHUDPalette::Gold;

	if (Sessions->IsSessionActive())
	{
		// One row at the top centre, above the jump readout and the trick card: the clock, then the
		// counting slots.
		const FBestThreeSession& Session = Sessions->GetSession();
		const float Scale = 1.25f * UiScale;
		const float Gap = 28.0f * UiScale;
		TArray<float> Widths;
		float RowW = 0.0f;
		float RowH = 0.0f;
		for (const FString& Line : Lines)
		{
			float W = 0.0f;
			float H = 0.0f;
			GetTextSize(Line, W, H, nullptr, Scale);
			Widths.Add(W);
			RowW += W;
			RowH = FMath::Max(RowH, H);
		}
		RowW += Gap * (Lines.Num() - 1);
		float X = ScreenW * 0.5f - RowW * 0.5f;
		const float Y = Margin;
		const float Pad = 10.0f * UiScale;
		{
			const FBox2D RowBox(FVector2D(X - Pad * 1.8f, Y - Pad * 0.6f), FVector2D(X + RowW + Pad * 1.8f, Y + RowH + Pad * 0.6f));
			KiteHUDDraw::RoundedRect(Canvas, RowBox, RowBox.GetSize().Y * 0.5f, KiteHUDPalette::GlassStrong, 1.5f);
		}
		for (int32 Index = 0; Index < Lines.Num(); ++Index)
		{
			FLinearColor Ink = FLinearColor(0.6f, 1.0f, 0.7f);
			if (Index == 0)
			{
				const bool bHurry = Session.GetPhase() == EBestThreePhase::Overtime || Session.GetTimeLeft() <= 10.0f;
				Ink = bHurry ? FLinearColor(1.0f, 0.55f, 0.2f) : Gold;
			}
			else if (Lines[Index].EndsWith(TEXT("--")))
			{
				Ink = FLinearColor(0.6f, 0.65f, 0.7f);
			}
			DrawText(Lines[Index], Ink, X, Y, nullptr, Scale);
			X += Widths[Index] + Gap;
		}
		return;
	}

	// The results card, centred: title, total, the NEW BEST badge, the counting jumps, the local best.
	struct FStyledLine { FString Text; FLinearColor Ink; float Scale; float W = 0.0f; float H = 0.0f; };
	TArray<FStyledLine> Styled;
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		const FString& Line = Lines[Index];
		FStyledLine& Out = Styled.AddDefaulted_GetRef();
		Out.Text = Line;
		if (Index == 0)
		{
			Out.Ink = Gold;
			Out.Scale = 1.4f;
		}
		else if (Index == 1)
		{
			Out.Ink = FLinearColor::White;
			Out.Scale = 2.2f;
		}
		else if (Line == TEXT("NEW BEST"))
		{
			Out.Ink = Gold;
			Out.Scale = 1.7f;
		}
		else if (Index == Lines.Num() - 1)
		{
			Out.Ink = FLinearColor(0.55f, 0.9f, 1.0f);
			Out.Scale = 1.15f;
		}
		else
		{
			Out.Ink = FLinearColor(0.85f, 0.9f, 0.95f);
			Out.Scale = 1.2f;
		}
		Out.Scale *= UiScale;
		GetTextSize(Out.Text, Out.W, Out.H, nullptr, Out.Scale);
	}
	const float Spacing = 8.0f * UiScale;
	float CardW = 0.0f;
	float CardH = 0.0f;
	for (const FStyledLine& Line : Styled)
	{
		CardW = FMath::Max(CardW, Line.W);
		CardH += Line.H + Spacing;
	}
	CardH -= Spacing;
	const float Pad = 24.0f * UiScale;
	const float Top = FMath::Max(ScreenH * 0.3f, Margin + Pad);
	KiteHUDDraw::Panel(Canvas, FBox2D(FVector2D(ScreenW * 0.5f - CardW * 0.5f - Pad, Top - Pad), FVector2D(ScreenW * 0.5f + CardW * 0.5f + Pad, Top + CardH + Pad)), UiScale,
		FLinearColor(0.01f, 0.03f, 0.07f, 0.82f), Gold);
	float Y = Top;
	for (const FStyledLine& Line : Styled)
	{
		DrawText(Line.Text, Line.Ink, ScreenW * 0.5f - Line.W * 0.5f, Y, nullptr, Line.Scale);
		Y += Line.H + Spacing;
	}
}

TArray<FString> AKiteSurfHUD::FormatHeatRow(const FFreestyleHeat& Heat)
{
	TArray<FString> Row;
	Row.Add(TEXT("FREESTYLE HEAT"));
	Row.Add(FString::Printf(TEXT("Trick %d/%d"), Heat.GetCurrentTrickNumber(), Heat.GetAttemptLimit()));
	if (Heat.IsCountdownOn())
	{
		Row.Add(FormatSessionClock(Heat.GetCountdownLeft()));
	}
	const FHeatResult& Result = Heat.GetResult();
	FString Total = FString::Printf(TEXT("TOTAL %.1f"), Result.Total);
	if (Result.VarietyBonus > 0.0f)
	{
		Total += FString::Printf(TEXT(" (+%s variety)"), *FreestyleHeat::FormatBonus(Result.VarietyBonus));
	}
	Row.Add(Total);
	return Row;
}

TArray<FString> AKiteSurfHUD::FormatHeatList(const FFreestyleHeat& Heat)
{
	TArray<FString> Lines;
	Lines.Add(TEXT("COUNTING"));
	const TArray<FScoredTrick> Counting = Heat.GetCounting();
	const int32 Slots = FMath::Max(Heat.Settings.Rules.Counting, 0);
	for (int32 Slot = 0; Slot < Slots; ++Slot)
	{
		if (Counting.IsValidIndex(Slot))
		{
			const FScoredTrick& Trick = Counting[Slot];
			Lines.Add(FString::Printf(TEXT("%d  %s  %.1f  [%s]"), Slot + 1, Trick.Name.IsEmpty() ? TEXT("Trick") : *Trick.Name, Trick.Score,
				*FreestyleHeat::FamilyLabel(Trick.Family)));
		}
		else
		{
			Lines.Add(FString::Printf(TEXT("%d  --"), Slot + 1));
		}
	}
	return Lines;
}

TArray<FString> AKiteSurfHUD::FormatHeatResults(const FFreestyleHeat& Heat, float PreviousBest, bool bHadPreviousBest, bool bNewBest)
{
	TArray<FString> Lines;
	const FHeatResult& Result = Heat.GetResult();
	const int32 Attempts = Heat.GetAttemptLimit();
	Lines.Add(FString::Printf(TEXT("FREESTYLE HEAT OVER  (%d %s)"), Attempts, Attempts == 1 ? TEXT("trick") : TEXT("tricks")));
	Lines.Add(FString::Printf(TEXT("TOTAL  %.1f"), Result.Total));
	if (bNewBest)
	{
		Lines.Add(TEXT("NEW BEST"));
	}
	const TArray<FScoredTrick> Counting = Heat.GetCounting();
	for (int32 Rank = 0; Rank < Counting.Num(); ++Rank)
	{
		const FScoredTrick& Trick = Counting[Rank];
		Lines.Add(FString::Printf(TEXT("%d  %s  %.1f pts  %s"), Rank + 1, Trick.Name.IsEmpty() ? TEXT("Trick") : *Trick.Name, Trick.Score,
			*FreestyleHeat::FamilyLabel(Trick.Family)));
	}
	if (Counting.Num() == 0)
	{
		Lines.Add(TEXT("No tricks counted"));
	}
	const TArray<EGkaFamily> Families = Heat.GetFamiliesUsed();
	TArray<FString> Labels;
	for (const EGkaFamily Family : Families)
	{
		Labels.Add(FreestyleHeat::FamilyLabel(Family));
	}
	Lines.Add(Families.Num() > 0 ? FString::Printf(TEXT("Families  %d: %s"), Families.Num(), *FString::Join(Labels, TEXT(", ")))
		: FString(TEXT("Families  0")));
	Lines.Add(FString::Printf(TEXT("Variety bonus  +%s"), *FreestyleHeat::FormatBonus(Result.VarietyBonus)));
	if (!bHadPreviousBest)
	{
		Lines.Add(FString::Printf(TEXT("First %d-trick heat"), Attempts));
	}
	else
	{
		Lines.Add(FString::Printf(TEXT("%s  %.1f"), bNewBest ? TEXT("Previous best") : TEXT("Local best"), PreviousBest));
	}
	return Lines;
}

TArray<FString> AKiteSurfHUD::GetHeatLines() const
{
	const UWorld* World = GetWorld();
	const UFreestyleHeatSubsystem* Heats = World ? World->GetSubsystem<UFreestyleHeatSubsystem>() : nullptr;
	if (!Heats)
	{
		return TArray<FString>();
	}
	if (Heats->IsHeatActive())
	{
		TArray<FString> Lines = FormatHeatRow(Heats->GetHeat());
		Lines.Append(FormatHeatList(Heats->GetHeat()));
		return Lines;
	}
	if (Heats->IsShowingResults())
	{
		return FormatHeatResults(Heats->GetHeat(), Heats->GetPreviousBest(), Heats->HadPreviousBest(), Heats->IsNewBest());
	}
	return TArray<FString>();
}

void AKiteSurfHUD::UpdateHeatNotice()
{
	const UWorld* World = GetWorld();
	const UFreestyleHeatSubsystem* Heats = World ? World->GetSubsystem<UFreestyleHeatSubsystem>() : nullptr;
	if (!Heats || Heats->GetNoticeSerial() == SeenHeatNoticeSerial)
	{
		return;
	}
	SeenHeatNoticeSerial = Heats->GetNoticeSerial();
	ShowNotice(Heats->GetNotice());
}

void AKiteSurfHUD::DrawHeat(float ScreenW, float ScreenH)
{
	const UWorld* World = GetWorld();
	const UFreestyleHeatSubsystem* Heats = World ? World->GetSubsystem<UFreestyleHeatSubsystem>() : nullptr;
	if (!Heats || (!Heats->IsHeatActive() && !Heats->IsShowingResults()))
	{
		return;
	}
	// Sized with the HUD and placed inside its safe area, as the session panel.
	const float UiScale = FMath::Max(Layout.Scale, 0.85f);
	const float Margin = Layout.TopY;
	const FLinearColor Gold = KiteHUDPalette::Gold;
	const FLinearColor Grey(0.6f, 0.65f, 0.7f);
	const FFreestyleHeat& Heat = Heats->GetHeat();

	if (Heats->IsHeatActive())
	{
		// The row at the top centre: the title, "Trick 3/7", the countdown and the total.
		const TArray<FString> Row = FormatHeatRow(Heat);
		const float Scale = 1.25f * UiScale;
		const float Gap = 28.0f * UiScale;
		TArray<float> Widths;
		float RowW = 0.0f;
		float RowH = 0.0f;
		for (const FString& Item : Row)
		{
			float W = 0.0f;
			float H = 0.0f;
			GetTextSize(Item, W, H, nullptr, Scale);
			Widths.Add(W);
			RowW += W;
			RowH = FMath::Max(RowH, H);
		}
		RowW += Gap * (Row.Num() - 1);
		float X = ScreenW * 0.5f - RowW * 0.5f;
		const float Y = Margin;
		const float Pad = 10.0f * UiScale;
		{
			const FBox2D RowBox(FVector2D(X - Pad * 1.8f, Y - Pad * 0.6f), FVector2D(X + RowW + Pad * 1.8f, Y + RowH + Pad * 0.6f));
			KiteHUDDraw::RoundedRect(Canvas, RowBox, RowBox.GetSize().Y * 0.5f, KiteHUDPalette::GlassStrong, 1.5f);
		}
		for (int32 Index = 0; Index < Row.Num(); ++Index)
		{
			FLinearColor Ink = FLinearColor(0.6f, 1.0f, 0.7f);
			if (Index == 0)
			{
				Ink = Gold;
			}
			else if (Index == 1)
			{
				Ink = FLinearColor::White;
			}
			else if (Heat.IsCountdownOn() && Index == 2)
			{
				Ink = Heat.GetCountdownLeft() <= 10.0f ? FLinearColor(1.0f, 0.55f, 0.2f) : FLinearColor(0.55f, 0.9f, 1.0f);
			}
			DrawText(Row[Index], Ink, X, Y, nullptr, Scale);
			X += Widths[Index] + Gap;
		}

		// The counting list at the right edge, under the wind flag and above the power gauge.
		const TArray<FString> List = FormatHeatList(Heat);
		const float ListScale = 1.05f * UiScale;
		float ListW = 0.0f;
		float ListH = 0.0f;
		TArray<float> Heights;
		for (const FString& Line : List)
		{
			float W = 0.0f;
			float H = 0.0f;
			GetTextSize(Line, W, H, nullptr, ListScale);
			ListW = FMath::Max(ListW, W);
			Heights.Add(H);
			ListH += H + 4.0f * UiScale;
		}
		const float ListPad = 12.0f * UiScale;
		const float Left = Layout.Safe.Max.X - ListW - 2.0f * ListPad;
		// The top right corner on a desktop (the power ring is at the bottom); under the power ring on a touch screen.
		const float Top = Layout.bTouch ? Layout.PowerBox.Max.Y + Layout.Px(KiteHUDGrid::Gap) : Layout.Safe.Min.Y;

		KiteHUDDraw::Panel(Canvas, FBox2D(FVector2D(Left, Top), FVector2D(Left + ListW + 2.0f * ListPad, Top + ListH + 2.0f * ListPad)), UiScale, KiteHUDPalette::GlassStrong);
		float LineY = Top + ListPad;
		for (int32 Index = 0; Index < List.Num(); ++Index)
		{
			const FLinearColor Ink = Index == 0 ? Gold : (List[Index].EndsWith(TEXT("--")) ? Grey : FLinearColor(0.85f, 0.9f, 0.95f));
			DrawText(List[Index], Ink, Left + ListPad, LineY, nullptr, ListScale);
			LineY += Heights[Index] + 4.0f * UiScale;
		}
		return;
	}

	// The results card, centred: title, total, NEW BEST, the counting tricks, families, bonus, the local best.
	const TArray<FString> Lines = FormatHeatResults(Heat, Heats->GetPreviousBest(), Heats->HadPreviousBest(), Heats->IsNewBest());
	struct FStyledLine { FString Text; FLinearColor Ink; float Scale = 1.0f; float W = 0.0f; float H = 0.0f; };
	TArray<FStyledLine> Styled;
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		const FString& Line = Lines[Index];
		FStyledLine& Out = Styled.AddDefaulted_GetRef();
		Out.Text = Line;
		if (Index == 0)
		{
			Out.Ink = Gold;
			Out.Scale = 1.4f;
		}
		else if (Index == 1)
		{
			Out.Ink = FLinearColor::White;
			Out.Scale = 2.2f;
		}
		else if (Line == TEXT("NEW BEST"))
		{
			Out.Ink = Gold;
			Out.Scale = 1.7f;
		}
		else if (Line.StartsWith(TEXT("Families")) || Line.StartsWith(TEXT("Variety bonus")))
		{
			Out.Ink = FLinearColor(0.6f, 1.0f, 0.7f);
			Out.Scale = 1.15f;
		}
		else if (Index == Lines.Num() - 1)
		{
			Out.Ink = FLinearColor(0.55f, 0.9f, 1.0f);
			Out.Scale = 1.15f;
		}
		else
		{
			Out.Ink = FLinearColor(0.85f, 0.9f, 0.95f);
			Out.Scale = 1.2f;
		}
		Out.Scale *= UiScale;
		GetTextSize(Out.Text, Out.W, Out.H, nullptr, Out.Scale);
	}
	const float Spacing = 8.0f * UiScale;
	float CardW = 0.0f;
	float CardH = 0.0f;
	for (const FStyledLine& Line : Styled)
	{
		CardW = FMath::Max(CardW, Line.W);
		CardH += Line.H + Spacing;
	}
	CardH -= Spacing;
	const float Pad = 24.0f * UiScale;
	// Where the session's card goes: below the jump readout, the trick card and its NEW BEST line.
	const float Top = FMath::Max(ScreenH * 0.3f, Margin + Pad);
	KiteHUDDraw::Panel(Canvas, FBox2D(FVector2D(ScreenW * 0.5f - CardW * 0.5f - Pad, Top - Pad), FVector2D(ScreenW * 0.5f + CardW * 0.5f + Pad, Top + CardH + Pad)), UiScale,
		FLinearColor(0.01f, 0.03f, 0.07f, 0.82f), Gold);
	float Y = Top;
	for (const FStyledLine& Line : Styled)
	{
		DrawText(Line.Text, Line.Ink, ScreenW * 0.5f - Line.W * 0.5f, Y, nullptr, Line.Scale);
		Y += Line.H + Spacing;
	}
}

ACareerSessionDirector* AKiteSurfHUD::FindCareerDirector() const
{
	ACareerSessionDirector* Cached = CachedCareerDirector.Get();
	if (!Cached || !Cached->IsSessionOn())
	{
		Cached = ACareerSessionDirector::FindInWorld(GetWorld());
		CachedCareerDirector = Cached;
	}
	return Cached;
}

void AKiteSurfHUD::UpdateCareerLayer(float DeltaTime)
{
	ACareerSessionDirector* Director = FindCareerDirector();
	CareerInput = CareerHUD::Gather(Director);
	// A jump's readout and trick card have the middle of the screen until they fade: the results card waits for them.
	CareerInput.bAirborne = CareerInput.bAirborne || !JumpReadoutText.IsEmpty() || !JumpCardText.IsEmpty() || !TickerText.IsEmpty();
	if (!Director || CareerInput.Phase == ECareerSessionPhase::Idle)
	{
		// No session: a character card left on screen goes.
		const UGameInstance* GameInstance = GetGameInstance();
		if (UCareerSubsystem* Career = GameInstance ? GameInstance->GetSubsystem<UCareerSubsystem>() : nullptr)
		{
			Career->TickCards(DeltaTime, false);
		}
		CharacterCardView = FCareerCharacterCardView();
		CharacterCardGeometry = FCareerCharacterCardGeometry();
		CareerResultsLineSerial = -1;
		CareerView = FCareerHUDView();
		CareerCardGeometry = FCareerCardGeometry();
		CareerNoticeQueue.Reset();
		SeenCareerDirector.Reset();
		SeenCareerRunSerial = -1;
		return;
	}
	// A new run: its numbers start again, and its start is said ("Mirror Lagoon: Something with a grab").
	const bool bFinished = CareerInput.Phase == ECareerSessionPhase::Finished;
	if (SeenCareerDirector.Get() != Director || SeenCareerRunSerial != Director->GetRunSerial())
	{
		SeenCareerDirector = Director;
		SeenCareerRunSerial = Director->GetRunSerial();
		SeenCareerValues.Reset();
		SeenCareerBanked.Reset();
		CareerNoticeQueue.Reset();
		CareerResultsAge = 0.0f;
		CareerPipAge = 100.0f;
		if (!bFinished)
		{
			CareerNoticeQueue.Add(FString::Printf(TEXT("%s: %s"), *CareerInput.StopTitle, *CareerInput.SessionTitle));
		}
	}
	for (const FCareerHUDGoal& Goal : CareerInput.Goals)
	{
		// A goal banked: its line, with its tier ("SOLID: Back roll"). Two at one landing get a line each.
		if (Goal.bBankedThisRun && !SeenCareerBanked.Contains(Goal.Id))
		{
			SeenCareerBanked.Add(Goal.Id);
			CareerNoticeQueue.Add(FString::Printf(TEXT("%s: %s"), *ACareerSessionDirector::TierLabel(Goal.Tier), *Goal.Title));
			CareerPipAge = 0.0f;
		}
		// A counted goal that moved without banking: its number, once per change.
		float& Seen = SeenCareerValues.FindOrAdd(Goal.Id);
		if (!FMath::IsNearlyEqual(Seen, Goal.Value, 0.001f))
		{
			const FString Line = bFinished ? FString() : CareerHUD::ProgressLine(Goal, Seen);
			if (!Line.IsEmpty())
			{
				CareerNoticeQueue.Add(Line);
			}
			Seen = Goal.Value;
		}
	}
	CareerPipAge += DeltaTime;
	CareerNoticeHold = FMath::Max(CareerNoticeHold - DeltaTime, 0.0f);
	// One line at a time, two seconds each, and never while the rider is in the air.
	if (CareerNoticeQueue.Num() > 0 && CareerNoticeHold <= 0.0f && !CareerInput.bAirborne)
	{
		ShowNotice(CareerNoticeQueue[0]);
		CareerNoticeQueue.RemoveAt(0);
		CareerNoticeHold = 2.0f;
	}
	CareerResultsAge = bFinished && !CareerInput.bAirborne ? CareerResultsAge + DeltaTime : (bFinished ? CareerResultsAge : 0.0f);
	// The cast (CR5). On the water a card shows only while the battery runs, the rider is down and no jump
	// readout, trick card or lesson has the screen; the results card carries one line of its own.
	UCareerSubsystem* Career = Director->GetCareerSubsystem();
	const bool bRunning = CareerInput.Phase == ECareerSessionPhase::Running || CareerInput.Phase == ECareerSessionPhase::Overtime;
	const FCareerCard* Showing = Career ? Career->TickCards(DeltaTime, bRunning && !CareerInput.bAirborne && !LessonLayer.IsVisible()) : nullptr;
	CharacterCardView = CareerHUD::BuildCharacterCard(Showing, Career ? Career->GetCardQueue().GetAge() : 0.0f, Career ? Career->GetCardQueue().GetLife() : 0.0f);
	if (!CharacterCardView.bVisible)
	{
		CharacterCardGeometry = FCareerCharacterCardGeometry();
	}
	if (!bFinished)
	{
		CareerResultsLineSerial = -1;
	}
	else if (!CareerInput.bAirborne && CareerResultsLineSerial != Director->GetRunSerial())
	{
		CareerResultsLineSerial = Director->GetRunSerial();
		int32 BankedThisRun = 0;
		for (const FCareerHUDGoal& Goal : CareerInput.Goals)
		{
			BankedThisRun += Goal.bBankedThisRun ? 1 : 0;
		}
		const FCareerCard* Line = Career ? Career->TakeResultsCard(Director->GetStopId(), BankedThisRun, CareerInput.bNewBest) : nullptr;
		const FCareerCharacter* Who = Line ? CareerCards::FindCharacter(Line->Character) : nullptr;
		CareerResultsName = Who ? Who->Name.ToString() : FString();
		CareerResultsLine = Line ? Line->Line.ToString() : FString();
	}
	if (bFinished && CareerResultsLineSerial == Director->GetRunSerial())
	{
		CareerInput.CharacterName = CareerResultsName;
		CareerInput.CharacterLine = CareerResultsLine;
	}
	CareerView = CareerHUD::BuildView(CareerInput, CareerResultsAge);
	if (!CareerView.bCard)
	{
		CareerCardGeometry = FCareerCardGeometry();
	}
}

float AKiteSurfHUD::DrawCareerRow(float Top)
{
	if (!CareerView.bRow || !Canvas)
	{
		return Top;
	}
	// A pip swells for a moment when its goal banks.
	const float PipPop = 1.0f - FMath::Clamp(CareerPipAge / 0.6f, 0.0f, 1.0f);
	const FCareerRowGeometry Row = CareerHUD::DrawRow(Canvas, CareerView, Layout, PipPop);
	return Row.IsValid() ? static_cast<float>(Row.Box.Max.Y) : Top;
}

void AKiteSurfHUD::DrawCharacterCard()
{
	if (!CharacterCardView.bVisible || !Canvas)
	{
		return;
	}
	TObjectPtr<UTexture2D>& Portrait = CareerPortraits.FindOrAdd(CharacterCardView.Character);
	if (!Portrait)
	{
		if (const FCareerCharacter* Who = CareerCards::FindCharacter(CharacterCardView.Character))
		{
			Portrait = LoadObject<UTexture2D>(nullptr, *Who->PortraitPath());
		}
	}
	CharacterCardGeometry = CareerHUD::DrawCharacterCard(Canvas, CharacterCardView, Layout, Portrait);
}

void AKiteSurfHUD::DrawCareerCard()
{
#if !UE_BUILD_SHIPPING
	if (const int32 Preview = KiteSurfHUDPrivate::CVarHUDCareerCardPreview.GetValueOnGameThread(); Preview > 0 && Canvas && !CareerView.bCard)
	{
		CareerHUD::DrawCard(Canvas, KiteSurfHUDPrivate::SampleCareerCard(Preview > 1), Layout, GetLessonCardMinButtonHeight());
		return;
	}
#endif
	if (!CareerView.bCard || !Canvas)
	{
		return;
	}
	bool Pressed[SKiteLessonCardInput::MaxButtons] = {};
	for (int32 I = 0; I < SKiteLessonCardInput::MaxButtons; ++I)
	{
		Pressed[I] = LessonCardInput.IsValid() && LessonCardInput->IsButtonPressed(I);
	}
	CareerCardGeometry = CareerHUD::DrawCard(Canvas, CareerView, Layout, GetLessonCardMinButtonHeight(), TConstArrayView<bool>(Pressed, SKiteLessonCardInput::MaxButtons));
	CareerCardFrame = GFrameCounter;
	// The Canvas is drawn inside the platform's safe zone: where its origin lands in the whole viewport.
	FMargin Applied(0.0f);
	if (Canvas->CachedDisplayWidth > 0 && Canvas->CachedDisplayHeight > 0)
	{
		const float FullW = Canvas->ClipX + Canvas->SafeZonePadX + Canvas->SafeZonePadEX;
		const float FullH = Canvas->ClipY + Canvas->SafeZonePadY + Canvas->SafeZonePadEY;
		const float SX = FullW / Canvas->CachedDisplayWidth;
		const float SY = FullH / Canvas->CachedDisplayHeight;
		Applied = FMargin(Canvas->SafeZonePadX * SX, Canvas->SafeZonePadY * SY, Canvas->SafeZonePadEX * SX, Canvas->SafeZonePadEY * SY);
	}
	LessonCardCanvasOrigin = FVector2D(Applied.Left, Applied.Top);
	LessonCardViewSize = Layout.Screen + FVector2D(Applied.Left + Applied.Right, Applied.Top + Applied.Bottom);
	if (CareerCardGeometry.IsValid() && CareerCardGeometry.Buttons.Num() > 0)
	{
		EnsureLessonCardInput();
	}
}

void AKiteSurfHUD::LayOutCareerCard(const FKiteHUDLayout& InLayout, float MinButtonHeight)
{
	CareerCardGeometry = CareerHUD::ComputeCard(CareerView, InLayout, MinButtonHeight);
	CareerCardFrame = GFrameCounter;
	LessonCardCanvasOrigin = FVector2D::ZeroVector;
	LessonCardViewSize = InLayout.Screen;
}

bool AKiteSurfHUD::IsCareerCardInputLive() const
{
	if (!CareerView.bCard || !CareerCardGeometry.IsValid() || CareerCardGeometry.Buttons.Num() == 0 || GFrameCounter > CareerCardFrame + 2)
	{
		return false;
	}
	// Under the pause menu the card waits.
	const UWorld* World = GetWorld();
	return !(World && World->IsPaused());
}

bool AKiteSurfHUD::HandleCareerAction(ECareerCardAction Action)
{
	ACareerSessionDirector* Director = FindCareerDirector();
	if (!Director)
	{
		return false;
	}
	UCareerSubsystem* Career = Director->GetCareerSubsystem();
	bool bDone = false;
	switch (Action)
	{
	case ECareerCardAction::Retry:
		bDone = Director->Retry();
		break;
	case ECareerCardAction::Next:
		if (Career)
		{
			const FName StopId = Director->GetStopId();
			const FName Next = CareerRules::NextSession(Career->GetSave(), StopId, Director->GetSessionId(), CareerCatalog::Get());
			// The rider is at the stop already: its lock is not asked again.
			bDone = !Next.IsNone() && Career->StartSession(StopId, Next, true);
		}
		break;
	case ECareerCardAction::Map:
		if (Career)
		{
			Career->LeaveForMap(GetWorld());
			bDone = true;
		}
		break;
	}
	if (bDone)
	{
		// The card is gone: its pills stop taking taps until it is drawn again.
		CareerCardGeometry = FCareerCardGeometry();
		CachedCareerDirector.Reset();
	}
	return bDone;
}

FBox2D AKiteSurfHUD::GetCardButtonViewBox(int32 Index) const
{
	if (CareerView.bCard && CareerCardGeometry.IsValid())
	{
		if (!CareerCardGeometry.Buttons.IsValidIndex(Index) || LessonCardViewSize.X < 1.0 || LessonCardViewSize.Y < 1.0)
		{
			return FBox2D(ForceInit);
		}
		const FBox2D& Box = CareerCardGeometry.Buttons[Index];
		return FBox2D((Box.Min + LessonCardCanvasOrigin) / LessonCardViewSize, (Box.Max + LessonCardCanvasOrigin) / LessonCardViewSize);
	}
	return GetLessonCardButtonViewBox(Index);
}

bool AKiteSurfHUD::IsCardInputLive() const
{
	return IsCareerCardInputLive() || IsLessonCardInputLive();
}

bool AKiteSurfHUD::PressCardButton(int32 Index)
{
	if (CareerView.bCard && CareerCardGeometry.IsValid())
	{
		if (!CareerView.CardButtons.IsValidIndex(Index))
		{
			return false;
		}
		const FCareerCardButton Button = CareerView.CardButtons[Index];
		const bool bDone = HandleCareerAction(Button.Action);
		UE_LOG(LogKiteCareer, Display, TEXT("HUD: results card button %s pressed: %s"), *Button.Label, bDone ? TEXT("done") : TEXT("nothing to do"));
		return bDone;
	}
	return PressLessonCardButton(Index);
}

ALessonDirector* AKiteSurfHUD::FindLessonDirector() const
{
	if (ALessonDirector* Cached = CachedLessonDirector.Get())
	{
		if (Cached->IsRunning())
		{
			return Cached;
		}
	}
	CachedLessonDirector.Reset();
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<ALessonDirector> It(World); It; ++It)
	{
		if (It->IsRunning())
		{
			CachedLessonDirector = *It;
			return *It;
		}
	}
	return nullptr;
}

void AKiteSurfHUD::UpdateLessonLayer(float DeltaTime)
{
	// The world's time dilation (a lesson's slow motion) scaled DeltaTime; the drop-back hold is
	// timed in real seconds.
	float Dilation = 1.0f;
	if (const UWorld* World = GetWorld())
	{
		if (const AWorldSettings* Settings = World->GetWorldSettings())
		{
			Dilation = Settings->GetEffectiveTimeDilation();
		}
	}
	const float RealDeltaTime = Dilation > KINDA_SMALL_NUMBER ? DeltaTime / Dilation : DeltaTime;
	ALessonDirector* Director = FindLessonDirector();
	LessonLayer.Update(Director, DeltaTime, RealDeltaTime);
	if (Director && LessonLayer.ConsumeDropBackHold() && Director->IsDropBackOffered())
	{
		UE_LOG(LogKiteSchool, Display, TEXT("HUD: reset held %.1f s on the drop-back offer: dropping back"), LessonHUD::DropBackHoldSeconds);
		Director->AcceptDropBack();
		LessonLayer.Update(FindLessonDirector(), 0.0f, 0.0f);
	}
}

void AKiteSurfHUD::SetLessonResetHeld(bool bHeld)
{
	LessonLayer.SetResetHeld(bHeld);
}

bool AKiteSurfHUD::HandleLessonAction(ELessonHUDAction Action)
{
	ALessonDirector* Director = FindLessonDirector();
	if (!Director)
	{
		return false;
	}
	const bool bCard = Director->GetPhase() == ELessonPhase::Result
		&& (Director->GetOutcome() == ELessonOutcome::Passed || Director->GetOutcome() == ELessonOutcome::Failed);
	switch (Action)
	{
	case ELessonHUDAction::Confirm:
		return bCard && Director->GetOutcome() == ELessonOutcome::Passed && Director->Next();
	case ELessonHUDAction::Retry:
		// Off the card a press is the rider's reset; the drop-back offer needs it held (SetLessonResetHeld).
		return bCard && Director->Retry();
	case ELessonHUDAction::Menu:
		if (bCard)
		{
			ULessonSubsystem* Lessons = Director->GetLessonSubsystem();
			return Lessons && Lessons->RequestLessonMenu();
		}
		return false;
	case ELessonHUDAction::Easier:
		return bCard && Director->StartEasierLesson();
	default:
		return false;
	}
}

void AKiteSurfHUD::BindLessonInput(AKiteRiderPawn* RiderPawn)
{
	UEnhancedInputComponent* Input = RiderPawn ? Cast<UEnhancedInputComponent>(RiderPawn->InputComponent) : nullptr;
	if (!Input || LessonInputComponent.Get() == Input)
	{
		return;
	}
	LessonInputComponent = Input;
	// The rider's own actions: no new input assets. Its handlers still run; these only act while the
	// result card or the drop-back offer is up.
	if (UInputAction* Jump = RiderPawn->GetJumpAction())
	{
		Input->BindAction(Jump, ETriggerEvent::Started, this, &AKiteSurfHUD::OnLessonJumpInput);
	}
	if (UInputAction* Reset = LoadObject<UInputAction>(nullptr, TEXT("/Game/Input/IA_Reset.IA_Reset")))
	{
		Input->BindAction(Reset, ETriggerEvent::Started, this, &AKiteSurfHUD::OnLessonResetInput);
		// IA_Reset has no triggers: Completed when let go (Canceled for safety).
		Input->BindAction(Reset, ETriggerEvent::Completed, this, &AKiteSurfHUD::OnLessonResetReleased);
		Input->BindAction(Reset, ETriggerEvent::Canceled, this, &AKiteSurfHUD::OnLessonResetReleased);
	}
	// The hook button: EASIER on a failed card (it does nothing else for the card).
	if (UInputAction* Hook = RiderPawn->GetHookAction())
	{
		Input->BindAction(Hook, ETriggerEvent::Started, this, &AKiteSurfHUD::OnLessonHookInput);
	}
}

void AKiteSurfHUD::OnLessonJumpInput()
{
	HandleLessonAction(ELessonHUDAction::Confirm);
}

void AKiteSurfHUD::OnLessonResetInput()
{
	// The result card's Retry on a press; otherwise the start of a possible hold on the drop-back offer.
	if (!HandleLessonAction(ELessonHUDAction::Retry))
	{
		SetLessonResetHeld(true);
	}
}

void AKiteSurfHUD::OnLessonResetReleased()
{
	SetLessonResetHeld(false);
}

void AKiteSurfHUD::OnLessonHookInput()
{
	// Not the touch controls' HOOK button: on touch the card has its own EASIER button.
	if (LessonHUD::HookOnCardIsEasier(KiteInputHints::Get(GetWorld())))
	{
		HandleLessonAction(ELessonHUDAction::Easier);
	}
}

namespace KiteSurfHUDPrivate
{
	/** The estimate a Canvas-less layout measures the card's text with (tests), as SchoolTouchLayoutTests does. */
	FVector2D EstimateTextSize(const FString& Text, float Scale)
	{
		return KiteHUDDraw::TextSize(Text, 24.0f * Scale, EKiteHUDFont::Regular);
	}
}

float AKiteSurfHUD::GetLessonCardMinButtonHeight() const
{
	// A point's size in Canvas px is known on a touch screen (or the desktop stand-in for one).
	float PixelsPerPoint = 0.0f;
	if (UseTouchLayout() || KiteSurfMenuLayout::IsTouchUI())
	{
		const FKiteMenuLayoutInput In = KiteSurfMenuLayout::GatherInput();
		PixelsPerPoint = KiteSurfMenuLayout::Compute(In).UnitsPerPoint * In.DPIScale;
	}
	return LessonHUD::CardButtonMinHeight(Layout.Scale, PixelsPerPoint);
}

void AKiteSurfHUD::DrawLessonResultCard(float Top)
{
	bool Pressed[SKiteLessonCardInput::MaxButtons] = {};
	for (int32 I = 0; I < SKiteLessonCardInput::MaxButtons; ++I)
	{
		Pressed[I] = LessonCardInput.IsValid() && LessonCardInput->IsButtonPressed(I);
	}
	LessonCardGeometry = LessonLayer.DrawResultCard(*this, Layout, Top, GetLessonCardMinButtonHeight(), TConstArrayView<bool>(Pressed, SKiteLessonCardInput::MaxButtons));
	LessonCardFrame = GFrameCounter;
	// The Canvas is drawn inside the platform's safe zone: where its origin lands in the whole viewport.
	FMargin Applied(0.0f);
	if (Canvas && Canvas->CachedDisplayWidth > 0 && Canvas->CachedDisplayHeight > 0)
	{
		const float FullW = Canvas->ClipX + Canvas->SafeZonePadX + Canvas->SafeZonePadEX;
		const float FullH = Canvas->ClipY + Canvas->SafeZonePadY + Canvas->SafeZonePadEY;
		const float SX = FullW / Canvas->CachedDisplayWidth;
		const float SY = FullH / Canvas->CachedDisplayHeight;
		Applied = FMargin(Canvas->SafeZonePadX * SX, Canvas->SafeZonePadY * SY, Canvas->SafeZonePadEX * SX, Canvas->SafeZonePadEY * SY);
	}
	LessonCardCanvasOrigin = FVector2D(Applied.Left, Applied.Top);
	LessonCardViewSize = Layout.Screen + FVector2D(Applied.Left + Applied.Right, Applied.Top + Applied.Bottom);
	if (LessonCardGeometry.IsValid() && LessonCardGeometry.Buttons.Num() > 0)
	{
		EnsureLessonCardInput();
	}
}

void AKiteSurfHUD::LayOutLessonCard(const FKiteHUDLayout& InLayout, float Top, float MinButtonHeight)
{
	LessonCardGeometry = LessonLayer.ComputeResultCard(InLayout, Top, MinButtonHeight, &KiteSurfHUDPrivate::EstimateTextSize);
	LessonCardFrame = GFrameCounter;
	LessonCardCanvasOrigin = FVector2D::ZeroVector;
	LessonCardViewSize = InLayout.Screen;
}

FBox2D AKiteSurfHUD::GetLessonCardButtonViewBox(int32 Index) const
{
	if (!LessonCardGeometry.IsValid() || !LessonCardGeometry.Buttons.IsValidIndex(Index) || LessonCardViewSize.X < 1.0 || LessonCardViewSize.Y < 1.0)
	{
		return FBox2D(ForceInit);
	}
	const FBox2D& Box = LessonCardGeometry.Buttons[Index];
	return FBox2D((Box.Min + LessonCardCanvasOrigin) / LessonCardViewSize, (Box.Max + LessonCardCanvasOrigin) / LessonCardViewSize);
}

bool AKiteSurfHUD::IsLessonCardInputLive() const
{
	if (!LessonCardGeometry.IsValid() || LessonCardGeometry.Buttons.Num() == 0 || GFrameCounter > LessonCardFrame + 2 || !LessonLayer.GetView().bResultCard)
	{
		return false;
	}
	// Under a menu (the pause menu, the lesson menu) the card waits.
	const UWorld* World = GetWorld();
	return !(World && World->IsPaused());
}

bool AKiteSurfHUD::PressLessonCardButton(int32 Index)
{
	const TArray<FLessonCardButton>& Buttons = LessonLayer.GetView().CardButtons;
	if (!LessonLayer.GetView().bResultCard || !Buttons.IsValidIndex(Index))
	{
		return false;
	}
	const FLessonCardButton Button = Buttons[Index];
	const bool bDone = HandleLessonAction(Button.Action);
	UE_LOG(LogKiteSchool, Display, TEXT("HUD: result card button %s pressed: %s"), *Button.Label, bDone ? TEXT("done") : TEXT("nothing to do"));
	if (bDone)
	{
		// The card is gone (or a menu is over it): its buttons stop taking taps until it is drawn again.
		LessonCardGeometry = FLessonCardGeometry();
	}
	return bDone;
}

bool AKiteSurfHUD::TapLessonCard(const FVector2D& CanvasPoint)
{
	const int32 Index = LessonHUD::HitCardButton(LessonCardGeometry.Buttons, CanvasPoint);
	return Index != INDEX_NONE && PressLessonCardButton(Index);
}

void AKiteSurfHUD::EnsureLessonCardInput()
{
	const UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!Viewport || (LessonCardInput.IsValid() && LessonCardViewport.Get() == Viewport))
	{
		return;
	}
	RemoveLessonCardInput();
	LessonCardInput = SNew(SKiteLessonCardInput, this);
	Viewport->AddViewportWidgetContent(LessonCardInput.ToSharedRef(), SKiteLessonCardInput::ViewportZOrder);
	LessonCardViewport = Viewport;
}

void AKiteSurfHUD::RemoveLessonCardInput()
{
	if (LessonCardInput.IsValid())
	{
		if (UGameViewportClient* Viewport = LessonCardViewport.Get())
		{
			Viewport->RemoveViewportWidgetContent(LessonCardInput.ToSharedRef());
		}
	}
	LessonCardInput.Reset();
	LessonCardViewport.Reset();
}

void AKiteSurfHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveLessonCardInput();
	Super::EndPlay(EndPlayReason);
}
