#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "BoardMovementComponent.h"
#include "Tricks/TrickTypes.h"
#include "School/LessonHUD.h"
#include "Career/CareerHUD.h"
#include "UI/KiteSurfHUDStyle.h"
#include "UI/KiteSurfJumpGuide.h"
#include "KiteSurfHUD.generated.h"

class AKiteRiderPawn;
class UTrickTrackerComponent;
class FBestThreeSession;
class FFreestyleHeat;
class ALessonDirector;
class UInputComponent;
struct FJumpRecord;

/**
 * The riding HUD's gauge values, eased towards the rider's state every frame (AKiteSurfHUD::UpdateGauges) so
 * needles and meters glide instead of jumping. The bar and the steer are eased only a little: they are the
 * player's own input and must feel immediate.
 */
struct FKiteHUDGauges
{
	float SpeedKnots = 0.0f;
	/** Line tension as a fraction of the power gauge's full scale (AKiteSurfHUD::PowerGaugeFullScaleN). */
	float TensionFraction = 0.0f;
	/** The rider's weight on the same scale: the gauge's 1 g tick. */
	float RiderWeightFraction = 0.6f;
	float Steer = 0.0f;
	/** The steer that reaches the kite (assist, loops). */
	float AppliedSteer = 0.0f;
	float Sheet = 0.0f;
	/** The kite's clock position (deg, + right) and how deep it is in the window (deg). */
	float KiteClockDeg = 0.0f;
	float KiteDepthDeg = 0.0f;
	/** Where the wind blows towards on screen, as a dial angle (0 up the screen, 90 right). */
	float WindScreenDeg = 0.0f;
	float WindKnots = 0.0f;
	/** The unhooked grip meter (AKiteSurfHUD::ComputeGripMeterFraction). */
	float Grip = 0.0f;
	/** The power surge pulse, 1 when it fires, decaying to 0 (FKiteHUDPowerSurge). */
	float PowerSurge = 0.0f;
	/** Set once the gauges have read a rider; the first read snaps instead of easing from zero. */
	bool bValid = false;
};

/** Where the centre stack's readout and the trick card under it went on the last frame (Canvas pixels). */
struct FKiteHUDCentreStack
{
	/** Round the readout's text lines (the height and the detail line); invalid with no readout. */
	FBox2D Readout = FBox2D(ForceInit);
	/** The trick ticker's pill or the landed jump's card; invalid with neither. */
	FBox2D Card = FBox2D(ForceInit);
};

UCLASS()
class KITESURF_API AKiteSurfHUD : public AHUD
{
	GENERATED_BODY()

public:
	AKiteSurfHUD();

	virtual void DrawHUD() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintCallable, Category = "UI|Jump")
	void ShowJumpRejection(EJumpRejectReason Reason);

	/** Shows a short message in the same place for a couple of seconds ("Ran aground", "Shark!"). */
	UFUNCTION(BlueprintCallable, Category = "UI")
	void ShowNotice(const FString& Text);

	UFUNCTION(BlueprintPure, Category = "UI|Jump")
	FString GetJumpRejectionText() const { return JumpRejectionRemainingTime > 0.0f ? JumpRejectionText : FString(); }

	UFUNCTION(BlueprintPure, Category = "UI|Jump")
	float GetJumpRejectionRemainingTime() const { return JumpRejectionRemainingTime; }

	/**
	 * The landing card's text for a landing of this load (g): "LANDED 4.2 g", with "HOT" after it for a
	 * hot landing (the rider sank fast or the kite was low), and "CRASH" instead of "LANDED" for a crash.
	 */
	UFUNCTION(BlueprintPure, Category = "UI|Jump")
	static FString FormatLandingCard(float LandingG, bool bHot, bool bClean);

	// --- Look and layout (UI/KiteSurfHUDStyle.h). ---

	/** The power gauge's full scale (N): about 1.6 times a 75 kg rider's weight. */
	static constexpr float PowerGaugeFullScaleN = 1200.0f;

	/**
	 * The debug overlay (kitesurf.HUD.Debug 1, off by default): the frame rate and the raw telemetry the
	 * riding HUD leaves out (state, heading, tension in N, bar and steer percentages, window angles).
	 */
	static bool IsDebugOverlayEnabled();
	static void SetDebugOverlayEnabled(bool bEnabled);

	/** The debug overlay's lines for this rider; the frame rate alone with no rider. */
	static TArray<FString> BuildDebugLines(const AKiteRiderPawn* RiderPawn, const UWorld* World);

	/** What the debug overlay shows now: BuildDebugLines for the owning rider while it is on, else nothing. */
	TArray<FString> GetDebugOverlayLines() const;

	/**
	 * The touch layout (bottom corners free for touch controls): kitesurf.HUD.TouchLayout 1 or 0; when it is -1
	 * (the default), on iOS and Android, and on a desktop while the touch controls show (mouse as touch).
	 */
	static bool UseTouchLayout(bool bTouchControlsShown = false);

	/** The layout for a Canvas this size, with the platform's safe zone when there is a Canvas. */
	FKiteHUDLayout ComputeLayout(float ScreenW, float ScreenH) const;

	/** The layout the last frame was drawn with. */
	const FKiteHUDLayout& GetLayout() const { return Layout; }

	/** The Canvas being drawn on, for the lesson layer's shapes; only valid while the HUD draws. */
	UCanvas* GetDrawCanvas() const { return Canvas; }

	/**
	 * The kite alert under the rider, by priority: "KITE DOWN  relaunch 3 s" (crashed), "LINES SLACK"
	 * (falling), "KITE STALLED  sheet out", "KITE LOOP x2" while flying a loop; empty when the kite just flies.
	 * OutColor, when given, gets the alert's colour.
	 */
	static FString FormatKiteAlert(bool bCrashed, bool bLinesTaut, bool bStalled, float RelaunchSeconds, int32 Loops, FLinearColor* OutColor = nullptr);

	/** Eases the gauge values towards the rider's state (snaps on the first call). DrawHUD calls it every frame; tests can too. */
	void UpdateGauges(const AKiteRiderPawn* RiderPawn, float DeltaTime);

	const FKiteHUDGauges& GetGauges() const { return Gauges; }

	/** Seconds since the last finished jump's height callout popped up; below 0 when none is showing. */
	float GetJumpCalloutAge() const { return JumpCalloutAge; }

	/** The frame-rate readout, "FPS: 60", from a frame's real length (s). */
	static FString FormatFPS(float RealFrameSeconds);

	/**
	 * The frame length the frame-rate readout uses: the world's real, undilated delta (s). A lesson's slow motion
	 * dilates game time, not the frames, so the dilated delta would read 0.6x the frame rate. 0 without a world.
	 */
	static float GetRealFrameSeconds(const UWorld* World);

	/**
	 * A finished jump is a new best for the readout: landed (not crashed), higher than the best landed jump before
	 * it, and there was one. A crashed jump never is, however high.
	 */
	static bool IsNewBestJump(float ApexCm, float BestLandedBeforeCm, bool bLandedClean);

	/** "NEW BEST" is drawn under the finished jump: a new best, the readout showing its result, and the trick card not a crash. */
	bool ShouldShowNewBest() const;

	/**
	 * Shows the landing card for LandingCardSeconds when the board has landed since the last call
	 * (UBoardMovementComponent::GetLandingCount), and counts it down by DeltaTime. DrawHUD calls it with
	 * the rider's board every frame.
	 */
	void UpdateLandingCard(const UBoardMovementComponent* Board, float DeltaTime);

	UFUNCTION(BlueprintPure, Category = "UI|Jump")
	FString GetLandingCardText() const { return LandingCardRemainingTime > 0.0f ? LandingCardText : FString(); }

	UFUNCTION(BlueprintPure, Category = "UI|Jump")
	bool IsLandingCardHot() const { return LandingCardRemainingTime > 0.0f && bLandingCardHot; }

	/**
	 * "ROTATE" while the rider's IA_Rotate modifier (batch A) is held, so the gate problem 1 added is
	 * visible rather than something only the README explains; empty otherwise. Pure, for review
	 * batch E's HUDShowsRotateCue.
	 */
	static FString FormatRotateCue(bool bRotateHeld);

	/**
	 * The pre-wind meter's fill, 0 to 1 (review batch E): the rider's pre-wind amount while a
	 * modified load is building (the jump button and IA_Rotate both held on the water), 0 (so the
	 * meter is hidden) the moment either one is not, even if the pre-wind itself has not decayed yet
	 * (AKiteRiderPawn::RotateReleaseGraceSeconds). PreWindAmount is already clamped 0 to 1; clamped
	 * again here for a caller that is not.
	 */
	static float ComputePreWindMeterFraction(float PreWindAmount, bool bLoading, bool bRotateHeld);

	/**
	 * Reads the rider's rotate modifier and pre-wind amount for the ROTATE cue and the pre-wind meter
	 * (review batch E). DrawHUD calls it every frame the pawn is known; tests can call it directly.
	 * With no pawn, both read as hidden.
	 */
	void UpdateRotateHUD(const AKiteRiderPawn* RiderPawn);

	UFUNCTION(BlueprintPure, Category = "UI")
	FString GetRotateCueText() const { return RotateCueText; }

	/**
	 * The jump guide (UI/KiteSurfJumpGuide.h): reads the ride and the JUMP GUIDE setting and works out the
	 * cue for this frame. Hidden with no rider, in a lesson (bLesson: it has its own prompts), in the air and
	 * when switched off.
	 */
	void UpdateJumpGuide(const AKiteRiderPawn* RiderPawn, bool bLesson);

	/** What the jump guide shows this frame. */
	const FJumpGuideView& GetJumpGuideView() const { return JumpGuideView; }

	UFUNCTION(BlueprintPure, Category = "UI")
	float GetPreWindMeterFraction() const { return PreWindMeterFraction; }

	/** How long the landing card stays up after a landing (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI|Jump", meta = (ClampMin = "0.0"))
	float LandingCardSeconds = 3.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI")
	TSubclassOf<class UKiteSurfPauseMenuWidget> PauseMenuWidgetClass;

	UFUNCTION(BlueprintCallable, Category = "UI")
	void TogglePauseMenu();

	UFUNCTION(BlueprintCallable, Category = "UI")
	void ShowPauseMenu();

	UFUNCTION(BlueprintCallable, Category = "UI")
	void HidePauseMenu();

	UPROPERTY(Transient, BlueprintReadOnly, Category = "UI")
	TObjectPtr<class UKiteSurfPauseMenuWidget> ActivePauseMenuWidget;

	UFUNCTION(BlueprintCallable, Category = "UI")
	UKiteSurfPauseMenuWidget* GetActivePauseMenuWidget() const { return ActivePauseMenuWidget; }

	/** Converts velocity in cm/s to formatted knots string, e.g. "15.0 kn" */
	UFUNCTION(BlueprintPure, Category = "KiteSurf|HUD")
	static FString FormatKnots(float SpeedCmPerSec, bool bIncludeUnit = true);

	/** Converts cm/s to knots (KiteUnits::CmPerKnot) */
	UFUNCTION(BlueprintPure, Category = "KiteSurf|HUD")
	static float CmPerSecToKnots(float SpeedCmPerSec);

	/** Converts knots to cm/s (KiteUnits::CmPerKnot) */
	UFUNCTION(BlueprintPure, Category = "KiteSurf|HUD")
	static float KnotsToCmPerSec(float Knots);

	/**
	 * Which way the wind blows as seen on screen, for a view looking along CameraYawDeg: a unit
	 * vector with x to the right and y down the screen, so wind from behind the camera points up.
	 * Zero in a calm.
	 */
	static FVector2D GetWindOnScreen(const FVector& Wind, float CameraYawDeg);

	/** Where the wind comes from relative to the view, in words: "from behind", "from the left", ... */
	static FString DescribeWindSource(const FVector2D& WindOnScreen);

	/**
	 * Where the two ends of the control bar are drawn. The bar slides down the throw as it is
	 * pulled in (Sheet 0 at ThrowTop, 1 at ThrowTop + ThrowLength) and the end of the hand that
	 * is pulling drops towards the rider: steer right lowers the right end.
	 */
	/**
	 * The control bar's grip meter (T3.1, unhooked): the line tension as a fraction of the grip limit,
	 * (TensionN / BodyWeightN) / GripLimitBW, 0 or more; past 1 the bar is slipping from the hands.
	 */
	static float ComputeGripMeterFraction(float TensionN, float BodyWeightN, float GripLimitBW);

	static void GetBarEnds(float Steer, float Sheet, const FVector2D& ThrowTop, float ThrowLength, float HalfWidth, float MaxTiltDeg, FVector2D& OutLeftEnd, FVector2D& OutRightEnd);

	/** A jump in progress, e.g. "12.4 m high   35 m far   2.1 s". */
	static FString FormatJumpLive(float HeightCm, float DistanceCm, float AirSeconds);

	/** A finished jump, e.g. "JUMP  14.8 m high   62 m far   4.1 s". */
	static FString FormatJumpResult(float ApexCm, float DistanceCm, float AirSeconds);

	/**
	 * Follows the board's jumps: the height and distance so far while the rider is in the air,
	 * then the finished jump's figures for a few seconds after it. Hops under a metre are ignored.
	 */
	void UpdateJumpReadout(const class UBoardMovementComponent* Board, float DeltaTime);

	/** What the jump readout shows now; empty when there is nothing to show. */
	UFUNCTION(BlueprintPure, Category = "UI|Jump")
	FString GetJumpReadoutText() const { return JumpReadoutText; }

	/** Whether the jump being shown beat the session's best landed height (a crash never does). */
	UFUNCTION(BlueprintPure, Category = "UI|Jump")
	bool IsJumpReadoutNewBest() const { return bJumpReadoutNewBest; }

	/**
	 * The trick card for a finished jump (T0.5), two lines:
	 * "<Name>  <GRADE>  <N> pts" and "<g> g landing", e.g. "Kiteloop  CLEAN  41 pts\n3.2 g landing".
	 * The points are what the session paid (Score.Total x RepeatFactor), rounded; a repeat paid less
	 * than in full adds "  (repeat NN%)" to the first line.
	 * The grade is the board's landing verdict's (the record's Grade). A record whose verdict named a
	 * cause adds a third line, the cause's LandingCauseLine (T2.6): "Back roll  CRASH  0 pts\n5.1 g
	 * landing\nUnder-rotated: commit the roll earlier". The verdict names one only for a sketchy
	 * landing or a crash, so a stomped or clean card has two lines.
	 */
	static FString FormatJumpCard(const FJumpRecord& Record);

	/**
	 * The one-line failure message for a landing cause (T2.6), e.g. "Under-rotated: commit the roll
	 * earlier" or "Kite too low at touchdown"; empty for None.
	 */
	static FString LandingCauseLine(ELandingCause Cause);

	/** The card's cause line (its third line), empty when the card has none or is not up. */
	UFUNCTION(BlueprintPure, Category = "UI|Jump")
	FString GetJumpCardCauseText() const;

	/** STOMPED, CLEAN, SKETCHY or CRASH. */
	static FString GradeText(ELandingGrade Grade);

	/** Green, white, amber or red (the red of the rejection notice). */
	static FLinearColor GradeColor(ELandingGrade Grade);

	/**
	 * Follows the trick tracker: when its record count goes up after a jump of at least a metre
	 * (the jump readout's threshold), shows that jump's card for a few seconds; while a jump is in
	 * the air and has an element such as a completed kite loop, names it live in the ticker.
	 * Polls the record count, as UpdateJumpReadout polls the board's jump count.
	 */
	void UpdateJumpCard(const UTrickTrackerComponent* Tracker, float DeltaTime);

	/**
	 * Shows a record's card now (and clears the ticker). UpdateJumpCard calls it; tests can too.
	 * bIsNewTrick is UTrickTrackerComponent::WasLastLandingNewTrick: the first landing of that
	 * trick this save, shown as GetNewTrickNoticeText's "NEW TRICK: <name>" (review batch D).
	 */
	void ShowJumpCard(const FJumpRecord& Record, bool bIsNewTrick = false);

	/** Lays the centre stack out on InLayout from ReadoutTop as a frame would, without drawing (tests). */
	const FKiteHUDCentreStack& LayCentreStack(const FKiteHUDLayout& InLayout, float ReadoutTop)
	{
		Layout = InLayout;
		UCanvas* Saved = Canvas;
		Canvas = nullptr;
		DrawCentreStack(ReadoutTop);
		Canvas = Saved;
		return CentreStack;
	}
	const FKiteHUDCentreStack& GetCentreStack() const { return CentreStack; }

	/**
	 * Names a jump in progress for the ticker; empty while it has no element (loop, rotation, grab...).
	 * Rotations appear as the recogniser credits them: "Back roll", then "Double back roll".
	 */
	static FString FormatTrickTicker(const FJumpRecord& LiveJump);

	/**
	 * The degrees turned so far in the live jump's rotation (review batch E, "show and teach the
	 * rotation"): the magnitude of the rider's accumulated body rotation since take-off
	 * (FRotationRecognizer::GetBodyAxisRad, which tracks a committed axis exactly since posture
	 * damping is off while it is held). 0 with no jump in progress, no rotation tracked, or the
	 * attitude never simulated.
	 */
	static float GetLiveRotationDegrees(const UTrickTrackerComponent* Tracker);

	/**
	 * "<n>°" for the ticker's degrees line, e.g. "240°"; empty below 10 deg, so a grab or loop with
	 * no rotation (or a roll just starting) never shows a stray number next to its name.
	 */
	static FString FormatTickerDegrees(float DegreesTurned);

	/** What the trick card shows now; empty when there is nothing to show. */
	UFUNCTION(BlueprintPure, Category = "UI|Jump")
	FString GetJumpCardText() const { return JumpCardText; }

	/** The grade of the card being shown. */
	UFUNCTION(BlueprintPure, Category = "UI|Jump")
	ELandingGrade GetJumpCardGrade() const { return JumpCardGrade; }

	/** The live trick name while in the air; empty when there is nothing to name. */
	UFUNCTION(BlueprintPure, Category = "UI|Jump")
	FString GetTrickTickerText() const { return TickerText; }

	/**
	 * The ticker's degrees line, drawn after the name ("Back roll" + "240°"), kept separate from
	 * GetTrickTickerText so the existing exact-match tests on the name (the moment a roll is first
	 * credited, grabs, loops, board-offs) are unaffected by this batch's addition. Empty whenever
	 * GetTrickTickerText is, or the live jump has turned less than FormatTickerDegrees's threshold.
	 */
	UFUNCTION(BlueprintPure, Category = "UI|Jump")
	FString GetTrickTickerDegreesText() const { return TickerDegreesText; }

	/**
	 * "NEW TRICK: <name>" while the jump card now showing is the first landing of its trick this
	 * save; empty otherwise, including once the card itself has gone (review batch D, problem 7).
	 */
	UFUNCTION(BlueprintPure, Category = "UI|Jump")
	FString GetNewTrickNoticeText() const { return (bJumpCardIsNewTrick && !JumpCardText.IsEmpty()) ? FString::Printf(TEXT("NEW TRICK: %s"), *NewTrickRecordName) : FString(); }

	/** A session clock: seconds left rounded up, as "1:30", "0:09" or "0:00". */
	static FString FormatSessionClock(float SecondsLeft);

	/**
	 * One counting jump in the session panel (T2.5): its points to 1 dp, with " x0.75" when the
	 * session paid it as a repeat. Only the score, so the row stays narrow; the results card names
	 * the jumps.
	 */
	static FString FormatSessionSlot(const FJumpRecord& Counting);

	/**
	 * The session panel while a best-three session runs: the clock ("SESSION 1:12", or
	 * "SESSION 0:00  OVERTIME" while a jump that took off before the horn is in the air), then
	 * one line per counting slot, "1  <slot>" or "1  --" while it is empty.
	 */
	static TArray<FString> FormatSessionPanel(const FBestThreeSession& Session);

	/**
	 * The results card: "SESSION OVER  (90 s)", "TOTAL  <total to 1 dp>", "NEW BEST" when it
	 * beat the local best, one line per counting jump ("1  <Name>  <height> m  <points> pts") or
	 * "No jumps counted", then the local best: "Local best  <best>" when it was not beaten,
	 * "Previous best  <best>" when it was, "First <N> s session" when there was none.
	 */
	static TArray<FString> FormatSessionResults(const FBestThreeSession& Session, float PreviousBest, bool bHadPreviousBest, bool bNewBest);

	/**
	 * What the session part of the HUD shows now, from the world's UTrickSessionSubsystem: the
	 * panel while a session runs, the results card while it is up, otherwise nothing. DrawHUD draws
	 * these lines; tests read them with no Canvas.
	 */
	TArray<FString> GetSessionLines() const;

	// --- Freestyle heat (T3.6): UFreestyleHeatSubsystem. ---

	/**
	 * The heat row at the top centre while a heat runs: "FREESTYLE HEAT", "Trick 3/7", the trick
	 * countdown ("1:12", only when it is on) and the running total with the variety bonus,
	 * "TOTAL 27.5 (+4 variety)" ("TOTAL 0.0" with no bonus yet).
	 */
	static TArray<FString> FormatHeatRow(const FFreestyleHeat& Heat);

	/**
	 * The counting list beside the row: "COUNTING", then one line per counting slot (four): "1  KGB
	 * 8.0  [KGB/Slim]" (name, score to 1 dp, short family) best first, or "2  --" while empty.
	 */
	static TArray<FString> FormatHeatList(const FFreestyleHeat& Heat);

	/**
	 * The results card: "FREESTYLE HEAT OVER  (7 tricks)" ("(1 trick)" for one), "TOTAL  <total to 1 dp>", "NEW BEST" when
	 * it beat the local best, one line per counting trick ("1  <Name>  <score> pts  <family>") or
	 * "No tricks counted", "Families  <n>: <labels>" (or "Families  0"), "Variety bonus  +<bonus>",
	 * then the local best: "Local best  <best>", "Previous best  <best>" when beaten, or
	 * "First <N>-trick heat" when there was none.
	 */
	static TArray<FString> FormatHeatResults(const FFreestyleHeat& Heat, float PreviousBest, bool bHadPreviousBest, bool bNewBest);

	/**
	 * What the heat part of the HUD shows now, from the world's UFreestyleHeatSubsystem: the row then
	 * the counting list while a heat runs, the results card while it is up, otherwise nothing.
	 * DrawHUD draws these lines; tests read them with no Canvas.
	 */
	TArray<FString> GetHeatLines() const;

	/**
	 * Shows the heat's newest notice ("Unhook for freestyle", a refusal, a lost attempt) on the notice
	 * line when the subsystem has posted one since the last call. DrawHUD calls it; tests can too.
	 */
	void UpdateHeatNotice();

	// --- Kite school lesson layer (docs/tutorials.md S4). ---

	/** The running lesson director in this HUD's world, or null. */
	ALessonDirector* FindLessonDirector() const;

	/**
	 * Reads the running lesson's director into the lesson layer and moves its timers on (DeltaTime is
	 * game time; the drop-back hold runs in real time, undoing the world's time dilation), and takes
	 * the drop-back offer once the reset button has been held for LessonHUD::DropBackHoldSeconds.
	 * DrawHUD calls it every frame; tests call it with no Canvas and read GetLessonView.
	 */
	void UpdateLessonLayer(float DeltaTime);

	/**
	 * The reset button went down or up (the HUD's own IA_Reset Started and Completed bindings; tests
	 * call it). Held from while the drop-back offer shows, it takes the offer after
	 * LessonHUD::DropBackHoldSeconds; a tap only resets the rider, as the rider's own handler does.
	 */
	void SetLessonResetHeld(bool bHeld);

	/** What the lesson layer shows now: the panel, the cue lines, the result card. Invisible with no lesson running. */
	const FLessonHUDView& GetLessonView() const { return LessonLayer.GetView(); }

	/** Whether a lesson is up. */
	bool IsLessonLayerVisible() const { return LessonLayer.IsVisible(); }

	// --- First-run tutorial (docs/tutorials.md S7): lessons A1 to A3 replaced the old four-step onboarding prompt. ---

	/**
	 * Reads the tutorial line for the running lesson from the game instance's
	 * USchoolOnboardingSubsystem (GetHintLines): the welcome and how to skip during A1 to A3, the
	 * "tutorial complete" choices on A3's result card. DrawHUD calls it; tests call it with no Canvas.
	 */
	void UpdateTutorialHint();

	/** What the tutorial line shows now; empty outside the tutorial. */
	const TArray<FString>& GetTutorialHintLines() const { return TutorialHintLines; }

	/**
	 * The result card's actions, from the existing inputs: the jump button (Confirm) goes to the next
	 * lesson after a pass; the reset button (Retry) retries from the result card (the drop-back offer
	 * needs the button held: SetLessonResetHeld); the pause button (Menu) on the result card asks
	 * ULessonSubsystem::RequestLessonMenu, and opens the pause menu as usual when nothing answers.
	 * True when the action did something.
	 */
	bool HandleLessonAction(ELessonHUDAction Action);

	// --- The result card's buttons (touch, mouse): drawn by the lesson layer, made tappable by SKiteLessonCardInput. ---

	/** The card's buttons in Canvas px where they were last laid out (DrawHUD, or LayOutLessonCard); empty with no card. */
	const TArray<FBox2D>& GetLessonCardButtonBoxes() const { return LessonCardGeometry.Buttons; }
	const FLessonCardGeometry& GetLessonCardGeometry() const { return LessonCardGeometry; }

	/** Button Index as fractions (0..1) of the game viewport, the Canvas's safe-zone offset included; invalid when there is none. */
	FBox2D GetLessonCardButtonViewBox(int32 Index) const;

	/** Whether the card's buttons take taps now: a card with buttons drawn this frame, the game not paused. */
	bool IsLessonCardInputLive() const;

	/**
	 * Presses the card's button Index, as a tap or a click on it does: the same as its key
	 * (HandleLessonAction with the button's action). True when it did something.
	 */
	bool PressLessonCardButton(int32 Index);

	/** A tap at a Canvas point: presses the card button under it. False when it hit none or did nothing. */
	bool TapLessonCard(const FVector2D& CanvasPoint);

	/**
	 * Lays the result card out on InLayout without a Canvas (tests), as DrawHUD would place it (text
	 * measured by estimate); GetLessonCardButtonBoxes then has its buttons. The viewport is taken to be the Canvas.
	 */
	void LayOutLessonCard(const FKiteHUDLayout& InLayout, float Top, float MinButtonHeight);

	/** The card buttons' least height on this screen (Canvas px): 44 pt on a touch screen (LessonHUD::CardButtonMinHeight). */
	float GetLessonCardMinButtonHeight() const;

protected:
	FLessonHUDLayer LessonLayer;
	mutable TWeakObjectPtr<ALessonDirector> CachedLessonDirector;

	// --- Career session (docs/story.md section 7, CR3): the battery row, the bank lines and the results card. ---
public:
	/**
	 * Reads the career session in this world into the view (CareerHUD::Gather and BuildView), ages the
	 * results card and queues the notices: a goal banked ("SOLID: Back roll"), a counted goal's progress
	 * ("Three different grabs  2 / 3"), the session's start. A notice waits while the rider is in the air and
	 * each holds the notice lane for two seconds. DrawHUD calls it every frame; tests call it with no Canvas.
	 */
	void UpdateCareerLayer(float DeltaTime);

	const FCareerHUDView& GetCareerView() const { return CareerView; }
	/** Career notices waiting for the notice lane. */
	const TArray<FString>& GetCareerNoticeQueue() const { return CareerNoticeQueue; }

	/** What a pill of the results card does: RETRY, NEXT (the stop's next session with goals to bank) or MAP. True when it did something. */
	bool HandleCareerAction(ECareerCardAction Action);

	/** Places the results card for a layout without drawing (tests); GetCardButtonViewBox then has its pills. The viewport is taken to be the Canvas. */
	void LayOutCareerCard(const FKiteHUDLayout& InLayout, float MinButtonHeight);
	const FCareerCardGeometry& GetCareerCardGeometry() const { return CareerCardGeometry; }

	/** The character card on the water (CR5): what UCareerSubsystem's queue has on screen, never in the air. */
	const FCareerCharacterCardView& GetCharacterCardView() const { return CharacterCardView; }
	/** Where it was last drawn; invalid when it is not up. */
	const FCareerCharacterCardGeometry& GetCharacterCardGeometry() const { return CharacterCardGeometry; }

	// --- The card on screen, the lesson's or the career's (one mode at a time): what SKiteLessonCardInput makes tappable. ---

	/** Button Index of the card that is up, as fractions of the viewport; invalid when there is none. */
	FBox2D GetCardButtonViewBox(int32 Index) const;
	/** The card that is up takes taps now. */
	bool IsCardInputLive() const;
	/** Presses button Index of the card that is up. True when it did something. */
	bool PressCardButton(int32 Index);

protected:
	/** The career session director with a session on in this world, or null. */
	class ACareerSessionDirector* FindCareerDirector() const;
	/** Draws the battery row; returns its bottom (Top when there is none). */
	float DrawCareerRow(float Top);
	/** Draws the results card and keeps its pills' places for SKiteLessonCardInput. */
	void DrawCareerCard();
	bool IsCareerCardInputLive() const;
	mutable TWeakObjectPtr<class ACareerSessionDirector> CachedCareerDirector;
	FCareerHUDView CareerView;
	FCareerHUDInput CareerInput;
	FCareerCardGeometry CareerCardGeometry;
	uint64 CareerCardFrame = 0;
	/** The run the HUD's career state belongs to: the director and its run serial. */
	TWeakObjectPtr<class ACareerSessionDirector> SeenCareerDirector;
	int32 SeenCareerRunSerial = -1;
	/** The goals whose bank line has been said in this run. */
	TSet<FName> SeenCareerBanked;
	/** Each goal's number when last looked at, for the progress lines. */
	TMap<FName, float> SeenCareerValues;
	TArray<FString> CareerNoticeQueue;
	/** Seconds the notice lane is still held by the last career notice. */
	float CareerNoticeHold = 0.0f;
	/** Seconds the results card has been up. */
	float CareerResultsAge = 0.0f;
	/** Seconds since a goal last banked (the pips swell). */
	float CareerPipAge = 100.0f;
	/** Draws the character card in its place left of the rider's column. */
	void DrawCharacterCard();
	FCareerCharacterCardView CharacterCardView;
	FCareerCharacterCardGeometry CharacterCardGeometry;
	/** Portraits loaded so far, by character. */
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<class UTexture2D>> CareerPortraits;
	/** The run whose results line has been taken, and the line. */
	int32 CareerResultsLineSerial = -1;
	FString CareerResultsName;
	FString CareerResultsLine;
	/** The rider's input component the lesson actions are bound on. */
	TWeakObjectPtr<UInputComponent> LessonInputComponent;
	/** Binds the lesson actions to the rider's existing jump and reset actions, beside the rider's own handlers. */
	void BindLessonInput(AKiteRiderPawn* RiderPawn);
	void OnLessonJumpInput();
	void OnLessonResetInput();
	void OnLessonResetReleased();
	/** The hook button (F, Y): EASIER on a failed result card. */
	void OnLessonHookInput();

	/** Draws the result card from Top and keeps its buttons' places for SKiteLessonCardInput. */
	void DrawLessonResultCard(float Top);
	/** Adds SKiteLessonCardInput to the game viewport (once per viewport). */
	void EnsureLessonCardInput();
	void RemoveLessonCardInput();

	FLessonCardGeometry LessonCardGeometry;
	/** Where the Canvas's origin is in the viewport, and the viewport's size, in Canvas px (the safe zone moves the Canvas in). */
	FVector2D LessonCardCanvasOrigin = FVector2D::ZeroVector;
	FVector2D LessonCardViewSize = FVector2D::ZeroVector;
	/** GFrameCounter when the card was last laid out: stale buttons stop taking taps. */
	uint64 LessonCardFrame = 0;
	TSharedPtr<class SKiteLessonCardInput> LessonCardInput;
	TWeakObjectPtr<class UGameViewportClient> LessonCardViewport;

	/** Draws GetSessionLines: the panel as one row at the top centre, above the jump readout and trick card; the results card in the middle. */
	void DrawSession(float ScreenW, float ScreenH);

	/** Draws GetHeatLines: the row at the top centre (where the session's row goes; they never run together), the counting list at the right (under the power ring in the touch layout), the results card in the middle. */
	void DrawHeat(float ScreenW, float ScreenH);

	/** The heat notice serial last shown (UpdateHeatNotice). */
	int32 SeenHeatNoticeSerial = 0;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "UI|Jump")
	FString JumpRejectionText;

	FString JumpReadoutText;
	float JumpResultRemainingTime = 0.0f;
	int32 SeenJumpCount = 0;
	/** The highest jump landed (not crashed) so far (cm). */
	float BestHeightBeforeJumpCm = 0.0f;
	bool bJumpReadoutNewBest = false;
	bool bJumpReadoutLive = false;

	FString JumpCardText;
	FString TickerText;
	/** The ticker's degrees line, alongside TickerText (review batch E); see GetTrickTickerDegreesText. */
	FString TickerDegreesText;
	ELandingGrade JumpCardGrade = ELandingGrade::Clean;
	float JumpCardRemainingTime = 0.0f;
	int32 SeenRecordCount = 0;
	/** The jump card now showing is also the first landing of its trick (review batch D, problem 7). */
	bool bJumpCardIsNewTrick = false;
	FString NewTrickRecordName;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "UI|Jump")
	float JumpRejectionRemainingTime = 0.0f;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "UI|Jump")
	FString LandingCardText;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "UI|Jump")
	float LandingCardRemainingTime = 0.0f;

	bool bLandingCardHot = false;
	bool bLandingCardClean = true;
	/** The board's landing count when the card last looked; -1 before it has seen the board. */
	int32 SeenLandingCount = -1;

	/** "ROTATE" while the modifier is held; see GetRotateCueText. */
	FString RotateCueText;
	FJumpGuideView JumpGuideView;
	/** The pre-wind meter's fill, 0 to 1; see GetPreWindMeterFraction. */
	float PreWindMeterFraction = 0.0f;

	/** The layout this frame is drawn with (DrawHUD sets it first). */
	FKiteHUDLayout Layout;
	FKiteHUDGauges Gauges;
	FKiteHUDPowerSurge PowerSurge;

	/** The finished jump's height callout: its age (s, below 0 when none) and figures. */
	float JumpCalloutAge = -1.0f;
	float JumpCalloutApexCm = 0.0f;
	float JumpCalloutDistanceCm = 0.0f;
	float JumpCalloutAirSeconds = 0.0f;
	bool bJumpCalloutClean = true;
	/** The jump in progress, for the live readout. */
	float LiveJumpHeightCm = 0.0f;
	float LiveJumpDistanceCm = 0.0f;
	float LiveJumpAirSeconds = 0.0f;

	/** Speed, top left, with the best landed height under it. */
	void DrawSpeed(AKiteRiderPawn* RiderPawn);
	/** The wind dial: which way the wind blows across the view, its strength, gusts. */
	void DrawWindFlag(AKiteRiderPawn* RiderPawn);
	/** The wind window: the kite's place in it, with the lesson's cue on the arc. */
	void DrawWindWindowArc(AKiteRiderPawn* RiderPawn);
	/** The power ring with the bar inside it (DrawControlBar), its 1 g tick, the surge pulse, the grip meter unhooked. */
	void DrawPowerGauge(AKiteRiderPawn* RiderPawn);
	/** The bar, its lines and the hook inside the power ring, and the steer track across the ring's opening. */
	void DrawControlBar(AKiteRiderPawn* RiderPawn);
	/** The pre-wind meter under the power ring's chip row when it has a fill (review batch E); the ROTATE chip itself leads that row (DrawPowerGauge). */
	void DrawRotateCue();
	/** The jump readout, the trick ticker or card, NEW TRICK and NEW BEST, from ReadoutTop down. */
	void DrawCentreStack(float ReadoutTop);
	FKiteHUDCentreStack CentreStack;
	/** The notice, the landing card and the kite alert, stacked up from the layout's AlertBottomY. */
	void DrawAlertStack(AKiteRiderPawn* RiderPawn, float DeltaTime);
	/** The jump guide's pill at the bottom of the alert stack; returns its top, or Bottom when nothing was drawn. */
	float DrawJumpGuide(float Bottom);
	/** The debug overlay's lines in a panel, when it is on. */
	void DrawDebugOverlay();

	TArray<FString> TutorialHintLines;
	/** Draws GetTutorialHintLines in a box at the top centre, from Top; returns the box's bottom (Top when there is nothing). */
	float DrawTutorialHint(float ScreenW, float ScreenH, float Top);
};
