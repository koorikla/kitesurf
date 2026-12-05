#include "UI/KiteSurfTouchInput.h"
#include "InputCoreTypes.h"

// ---------------------------------------------------------------------------------------------
// Layout

FKiteTouchLayout::FKiteTouchLayout()
{
	for (int32 Index = 0; Index < static_cast<int32>(EKiteTouchButton::Count); ++Index)
	{
		ButtonCentre[Index] = FVector2D::ZeroVector;
		ButtonRadius[Index] = 0.0f;
	}
}

namespace
{
	/** A direction at this angle (deg, counter-clockwise from right, y up) in local units (y down). */
	FVector2D LocalDirection(float AngleDeg)
	{
		const float Radians = FMath::DegreesToRadians(AngleDeg);
		return FVector2D(FMath::Cos(Radians), -FMath::Sin(Radians));
	}

	/** The trick buttons placed round JUMP (KiteTouch::PlaceTrickButtons). */
	const EKiteTouchButton TrickButtons[] = { EKiteTouchButton::GrabFront, EKiteTouchButton::GrabBack, EKiteTouchButton::OneFoot, EKiteTouchButton::Pass, EKiteTouchButton::Hook };
}

FBox2D FKiteTouchLayout::ButtonRect(EKiteTouchButton Button) const
{
	const float R = Radius(Button);
	return FBox2D(Centre(Button) - FVector2D(R, R), Centre(Button) + FVector2D(R, R));
}

FBox2D FKiteTouchLayout::SystemRect() const
{
	return ButtonRect(EKiteTouchButton::Pause) + ButtonRect(EKiteTouchButton::Recentre);
}

FBox2D FKiteTouchLayout::RightThumbRect() const
{
	FBox2D Box = JumpRect();
	for (const EKiteTouchButton Button : TrickButtons)
	{
		Box += ButtonRect(Button);
	}
	return Box;
}

float FKiteTouchLayout::PowerSliderValueAt(float Y) const
{
	// The knob's centre travels between the strip's rounded ends: the top is the bar out, the bottom in.
	const float R = PowerSliderKnobRadius();
	const float Top = static_cast<float>(PowerSlider.Min.Y) + R;
	const float Travel = static_cast<float>(PowerSlider.Max.Y) - R - Top;
	return Travel > KINDA_SMALL_NUMBER ? FMath::Clamp((Y - Top) / Travel, 0.0f, 1.0f) : 0.0f;
}

FVector2D FKiteTouchLayout::PowerSliderKnob(float Value) const
{
	const float R = PowerSliderKnobRadius();
	const float Top = static_cast<float>(PowerSlider.Min.Y) + R;
	const float Bottom = static_cast<float>(PowerSlider.Max.Y) - R;
	return FVector2D(PowerSlider.GetCenter().X, FMath::Lerp(Top, Bottom, FMath::Clamp(Value, 0.0f, 1.0f)));
}

float KiteTouch::UnshapeStickSteer(float Steer, float DeadZone, float FullBarAt)
{
	// The inverse of the rider's linear ramp from the dead zone's edge to FullBarAt, with its clamps.
	const float Magnitude = FMath::Min(FMath::Abs(Steer), 1.0f);
	if (Magnitude <= KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}
	const float Inner = FMath::Clamp(DeadZone, 0.0f, 0.95f);
	const float Outer = FMath::Clamp(FullBarAt, Inner + 0.05f, 1.0f);
	return FMath::Sign(Steer) * (Inner + Magnitude * (Outer - Inner));
}

FVector2D KiteTouch::ApplyTiltToFrame(const FKiteTiltBar& Bar, const FVector& ScreenUp, EKiteTouchPowerMode PowerMode, FKiteTouchFrame& Frame)
{
	Frame.Steer = Bar.GetSteer(ScreenUp);
	float TiltSheet = 0.0f;
	if (PowerMode == EKiteTouchPowerMode::Tilt)
	{
		TiltSheet = Bar.GetSheet(ScreenUp);
		Frame.Sheet = TiltSheet;
	}
	return FVector2D(Frame.Steer, TiltSheet);
}

float KiteTouch::UnitsPerMm(float PixelsPerInch, float PixelsPerUnit)
{
	return FMath::Max(PixelsPerInch, 1.0f) / 25.4f / FMath::Max(PixelsPerUnit, 0.01f);
}

FVector2D KiteTouch::HUDCanvasToView(const FVector2D& CanvasPoint, const FVector2D& CanvasSize, const FVector2D& ViewSize, const FVector4f& SafeInsets, float PixelsPerUnit)
{
	const float P = FMath::Max(PixelsPerUnit, 0.01f);
	// What the safe zone took off each axis, split between the two sides as the insets are.
	auto Offset = [](double Missing, float Before, float After)
	{
		if (Missing <= 0.5)
		{
			return 0.0;
		}
		const float Sum = Before + After;
		return Sum > KINDA_SMALL_NUMBER ? Missing * Before / Sum : 0.5 * Missing;
	};
	const FVector2D Missing = ViewSize - CanvasSize / P;
	return CanvasPoint / P + FVector2D(Offset(Missing.X, SafeInsets.X, SafeInsets.Z), Offset(Missing.Y, SafeInsets.Y, SafeInsets.W));
}

FVector2D KiteTouch::ViewToHUDCanvas(const FVector2D& ViewPoint, const FVector2D& CanvasSize, const FVector2D& ViewSize, const FVector4f& SafeInsets, float PixelsPerUnit)
{
	// HUDCanvasToView is a scale and an offset: the offset is where the Canvas origin lands.
	const float P = FMath::Max(PixelsPerUnit, 0.01f);
	const FVector2D Origin = HUDCanvasToView(FVector2D::ZeroVector, CanvasSize, ViewSize, SafeInsets, P);
	return (ViewPoint - Origin) * P;
}

namespace
{
	/** The boxes round the buttons that pass the filter, round the sticks and round the power slider, with a millimetre of air. */
	template <typename FilterType>
	TArray<FBox2D> ControlBoxes(const FKiteTouchModel& Model, FilterType&& Filter)
	{
		TArray<FBox2D> Boxes;
		const FKiteTouchLayout& Layout = Model.GetLayout();
		if (!Layout.IsValid())
		{
			return Boxes;
		}
		const float Air = Layout.UnitsPerMm;
		auto Add = [&Boxes, Air](const FVector2D& Centre, float Radius)
		{
			const FVector2D Half(Radius + Air, Radius + Air);
			Boxes.Add(FBox2D(Centre - Half, Centre + Half));
		};
		for (int32 Index = 0; Index < static_cast<int32>(EKiteTouchButton::Count); ++Index)
		{
			const EKiteTouchButton Button = static_cast<EKiteTouchButton>(Index);
			if (Filter(Button))
			{
				Add(Layout.Centre(Button), Layout.Radius(Button));
			}
		}
		// The board stick's base is drawn at its full throw; the kite stick's idle hint is smaller.
		Add(Layout.BoardStickHome, Layout.StickRadius);
		if (Model.GetKiteMode() == EKiteTouchKiteMode::Drag)
		{
			Add(Layout.KiteStickHome, Layout.StickIdleRadius);
		}
		if (Model.IsPowerSliderShown())
		{
			Boxes.Add(Layout.PowerSlider.ExpandBy(Air));
		}
		return Boxes;
	}
}

TArray<FBox2D> KiteTouch::ReservedBoxes(const FKiteTouchModel& Model)
{
	return ControlBoxes(Model, [&Model](EKiteTouchButton Button) { return Model.IsButtonShown(Button); });
}

TArray<FBox2D> KiteTouch::GaugeKeepOutBoxes(const FKiteTouchModel& Model)
{
	return ControlBoxes(Model, [&Model](EKiteTouchButton Button) { return Model.MayShowButton(Button); });
}

void KiteTouch::PlaceTrickButtons(FKiteTouchLayout& Layout, float ButtonRadius, float Gap)
{
	using namespace KiteTouchSizes;
	// The trick buttons sit on arcs round the jump button, where the right thumb rolls to them. The
	// air's grabs and one-footer on the inner arc (back hand above JUMP, front hand up and left, the
	// one-footer left); on the water HOOK takes the one-footer's place (it must be held, so a
	// one-footer tapped a moment early does not unhook the rider). The pass on the outer arc, out
	// between the grabs, where it shows in the air and on the water. Everything is relative to JUMP's
	// centre and radius, so the buttons follow JUMP wherever the layout puts it. Only the buttons that
	// can be used now show (FKiteTouchModel::IsButtonShown).
	const FVector2D Jump = Layout.Centre(EKiteTouchButton::Jump);
	const float R = FMath::Max(ButtonRadius, 0.0f);
	const float InnerArc = Layout.Radius(EKiteTouchButton::Jump) + Gap + R;
	const float OuterArc = InnerArc + 2.0f * R + Gap;
	auto Set = [&Layout, R](EKiteTouchButton Button, const FVector2D& Centre)
	{
		Layout.ButtonCentre[static_cast<int32>(Button)] = Centre;
		Layout.ButtonRadius[static_cast<int32>(Button)] = R;
	};
	Set(EKiteTouchButton::GrabBack, Jump + LocalDirection(GrabBackArcDeg) * InnerArc);
	Set(EKiteTouchButton::GrabFront, Jump + LocalDirection(GrabFrontArcDeg) * InnerArc);
	Set(EKiteTouchButton::OneFoot, Jump + LocalDirection(OneFootArcDeg) * InnerArc);
	Set(EKiteTouchButton::Hook, Jump + LocalDirection(OneFootArcDeg) * InnerArc);
	Set(EKiteTouchButton::Pass, Jump + LocalDirection(PassArcDeg) * OuterArc);
	// Between the two grabs: one thumb on the gap presses both, the board-off. The spot covers the gap
	// and a little of each button's near side.
	const FVector2D Front = Layout.Centre(EKiteTouchButton::GrabFront);
	const FVector2D Back = Layout.Centre(EKiteTouchButton::GrabBack);
	Layout.GrabChordCentre = 0.5 * (Front + Back);
	const float GrabGap = FMath::Max(static_cast<float>(FVector2D::Distance(Front, Back)) - 2.0f * R, 0.0f);
	Layout.GrabChordRadius = 0.5f * GrabGap + GrabChordReach * R;
}

FKiteTouchLayout KiteTouch::ComputeLayout(const FVector2D& ViewSize, const FVector4f& SafeInsets, float UnitsPerMmIn, const TOptional<FVector2D>& SystemCorner)
{
	using namespace KiteTouchSizes;
	FKiteTouchLayout Layout;
	Layout.ViewSize = ViewSize;
	const float U = FMath::Max(UnitsPerMmIn, 0.01f);
	Layout.UnitsPerMm = U;

	const float Left = FMath::Clamp(SafeInsets.X, 0.0f, static_cast<float>(ViewSize.X) * 0.4f);
	const float Top = FMath::Clamp(SafeInsets.Y, 0.0f, static_cast<float>(ViewSize.Y) * 0.4f);
	const float Right = FMath::Clamp(SafeInsets.Z, 0.0f, static_cast<float>(ViewSize.X) * 0.4f);
	const float Bottom = FMath::Clamp(SafeInsets.W, 0.0f, static_cast<float>(ViewSize.Y) * 0.4f);
	Layout.Safe = FBox2D(FVector2D(Left, Top), FVector2D(ViewSize.X - Right, ViewSize.Y - Bottom));
	const FVector2D SafeSize = Layout.Safe.GetSize();

	// The right thumb's column, bottom to top: JUMP where the thumb rests, the trick buttons' two arcs
	// above it. If the safe height cannot take it at full size, everything shrinks together, but no
	// button below Apple's minimum target.
	const float NeededHeightMm = ThumbFromBottomMm + JumpRadiusMm + 2.0f * GapMm + 4.0f * SmallRadiusMm + EdgeMarginMm;
	const float NeededWidthMm = 2.0f * (2.0f * EdgeMarginMm + 2.6f * StickRadiusMm) + 2.0f * JumpRadiusMm + 4.0f * SmallRadiusMm;
	const float Fit = FMath::Min3(1.0f, static_cast<float>(SafeSize.Y) / (NeededHeightMm * U), static_cast<float>(SafeSize.X) / (NeededWidthMm * U));
	const float MinRadius = 0.5f * MinTargetMm * U;
	auto Size = [U, Fit](float Mm) { return Mm * U * FMath::Max(Fit, 0.0f); };

	const float Margin = Size(EdgeMarginMm);
	const float Corner = Size(CornerMarginMm);
	const float Gap = Size(GapMm);
	const float JumpR = FMath::Max(Size(JumpRadiusMm), MinRadius);
	const float SmallR = FMath::Max(Size(SmallRadiusMm), MinRadius);
	const float TopR = FMath::Max(Size(TopRadiusMm), MinRadius);
	Layout.StickRadius = FMath::Max(Size(StickRadiusMm), 2.0f * MinRadius);
	Layout.StickIdleRadius = FMath::Min(FMath::Max(Size(StickIdleRadiusMm), MinRadius), Layout.StickRadius);
	Layout.HitSlop = HitSlopMm * U;

	auto Set = [&Layout](EKiteTouchButton Button, const FVector2D& Centre, float Radius)
	{
		Layout.ButtonCentre[static_cast<int32>(Button)] = Centre;
		Layout.ButtonRadius[static_cast<int32>(Button)] = Radius;
	};

	// Where a thumb rests in a bottom corner: so far from the screen's side and bottom edges, or further in
	// when the safe area (the Dynamic Island's side, the home indicator) needs it for a control this big.
	const float ThumbSide = Size(ThumbFromSideMm);
	const float ThumbBottom = Size(ThumbFromBottomMm);
	auto ThumbY = [&](float Radius) { return static_cast<float>(ViewSize.Y) - FMath::Max(ThumbBottom, Bottom + Corner + Radius); };

	// JUMP under the right thumb, the trick buttons on arcs round it. Then the whole cluster is moved in
	// as far as it needs to sit inside the safe area (the one-footer's slot dips below JUMP's centre).
	FVector2D Jump(static_cast<float>(ViewSize.X) - FMath::Max(ThumbSide, Right + Corner + JumpR), ThumbY(JumpR));
	Set(EKiteTouchButton::Jump, Jump, JumpR);
	KiteTouch::PlaceTrickButtons(Layout, SmallR, Gap);
	{
		const FBox2D Cluster = Layout.RightThumbRect();
		const FBox2D Inner(Layout.Safe.Min + FVector2D(Corner, Corner), Layout.Safe.Max - FVector2D(Corner, Corner));
		FVector2D Shift = FVector2D::ZeroVector;
		Shift.X = FMath::Min(0.0, Inner.Max.X - Cluster.Max.X);
		Shift.Y = FMath::Min(0.0, Inner.Max.Y - Cluster.Max.Y);
		if (!Shift.IsZero())
		{
			Jump += Shift;
			Set(EKiteTouchButton::Jump, Jump, JumpR);
			KiteTouch::PlaceTrickButtons(Layout, SmallR, Gap);
		}
	}

	// II and LEVEL stacked in the top left corner, small: lined up with the riding HUD's top left corner
	// when it gives one (its gauges then start right of them), never outside the safe area.
	FVector2D SystemTopLeft = SystemCorner.IsSet() ? SystemCorner.GetValue() : Layout.Safe.Min + FVector2D(Margin, Margin);
	SystemTopLeft.X = FMath::Max(SystemTopLeft.X, Layout.Safe.Min.X);
	SystemTopLeft.Y = FMath::Max(SystemTopLeft.Y, Layout.Safe.Min.Y);
	const FVector2D Pause = SystemTopLeft + FVector2D(TopR, TopR);
	Set(EKiteTouchButton::Pause, Pause, TopR);
	Set(EKiteTouchButton::Recentre, Pause + FVector2D(0.0f, 2.0f * TopR + Size(SystemGapMm)), TopR);

	// The thumbs' zones: each half of the screen below the system buttons. They reach the screen's
	// edges: a thumb that lands under the rounded corner still counts.
	const float ZoneTop = FMath::Min(static_cast<float>(Layout.ButtonRect(EKiteTouchButton::Recentre).Max.Y) + Margin, static_cast<float>(ViewSize.Y) * 0.5f);
	const float Middle = static_cast<float>(ViewSize.X) * 0.5f;
	Layout.LeftZone = FBox2D(FVector2D(0.0f, ZoneTop), FVector2D(Middle, ViewSize.Y));
	Layout.RightZone = FBox2D(FVector2D(Middle, ZoneTop), FVector2D(ViewSize.X, ViewSize.Y));

	// The power slider just inside the right thumb's cluster, towards the middle of the screen: beside
	// JUMP there is no room (the trick buttons are above and to its left, the safe area's edge to its
	// right), and a strip on the far side of the trick buttons is reached by the thumb's tip alone, so a
	// thumb on JUMP or a trick button never lies across it. Its foot is level with JUMP's.
	const FBox2D Inner(Layout.Safe.Min + FVector2D(Corner, Corner), Layout.Safe.Max - FVector2D(Corner, Corner));
	const float ClusterLeft = static_cast<float>(Layout.RightThumbRect().Min.X);
	const float SliderW = FMath::Max(Size(PowerSliderWidthMm), 2.0f * MinRadius);
	const float SliderH = FMath::Max(Size(PowerSliderLengthMm), 3.0f * SliderW);
	const float SliderRight = FMath::Max(ClusterLeft - Gap, Middle + SliderW);
	const float SliderBottom = FMath::Min(static_cast<float>(Jump.Y) + JumpR, static_cast<float>(Inner.Max.Y));
	Layout.PowerSlider = FBox2D(FVector2D(SliderRight - SliderW, SliderBottom - SliderH), FVector2D(SliderRight, SliderBottom));

	// The board stick's fixed base where the left thumb rests: far enough from the side and the bottom
	// that a full throw in every direction is inside the safe area (the Dynamic Island's side, the home
	// indicator), so the thumb never has to leave the glass to reach full lock. The kite stick's idle
	// hint (Drag mode) left of the power slider.
	const float IdleR = Layout.StickIdleRadius;
	const float Throw = Layout.StickRadius;
	Layout.BoardStickHome = FVector2D(
		FMath::Max(Size(BoardStickFromSideMm), Left + Corner + Throw),
		static_cast<float>(ViewSize.Y) - FMath::Max(Size(BoardStickFromBottomMm), Bottom + Corner + Throw));
	Layout.KiteStickHome = FVector2D(FMath::Max(static_cast<float>(Layout.PowerSlider.Min.X) - Gap - IdleR, Middle + IdleR), Jump.Y);
	return Layout;
}

// ---------------------------------------------------------------------------------------------
// Sticks and hits

FVector2D KiteTouch::StickValue(const FVector2D& Offset, float Radius, float DeadzoneFraction)
{
	if (Radius <= KINDA_SMALL_NUMBER)
	{
		return FVector2D::ZeroVector;
	}
	// Screen y grows downwards; a stick's Y is up.
	const FVector2D Stick(Offset.X / Radius, -Offset.Y / Radius);
	const float Magnitude = static_cast<float>(Stick.Size());
	const float Dead = FMath::Clamp(DeadzoneFraction, 0.0f, 0.95f);
	if (Magnitude <= Dead)
	{
		return FVector2D::ZeroVector;
	}
	// Radial: the direction is kept, the length ramps from 0 at the deadzone's edge to 1 at the rim.
	const float Scaled = FMath::Clamp((Magnitude - Dead) / (1.0f - Dead), 0.0f, 1.0f);
	return Stick / Magnitude * Scaled;
}

bool KiteTouch::HitCircle(const FVector2D& Point, const FVector2D& Centre, float Radius)
{
	return FVector2D::DistSquared(Point, Centre) <= FMath::Square(FMath::Max(Radius, 0.0f));
}

void FKiteTouchStick::Begin(int32 InPointerIndex, const FVector2D& At)
{
	PointerIndex = InPointerIndex;
	bFixed = false;
	Origin = At;
	Finger = At;
}

void FKiteTouchStick::BeginFixed(int32 InPointerIndex, const FVector2D& Centre, const FVector2D& At)
{
	PointerIndex = InPointerIndex;
	bFixed = true;
	Origin = Centre;
	Finger = At;
}

void FKiteTouchStick::Move(const FVector2D& At)
{
	if (!IsActive())
	{
		return;
	}
	Finger = At;
	const FVector2D Offset = Finger - Origin;
	const double Distance = Offset.Size();
	if (bFollow && !bFixed && Distance > Radius && Radius > 0.0f)
	{
		// Dragged past the rim: the base comes along, so pulling back starts to reverse at once.
		Origin = Finger - Offset / Distance * Radius;
	}
}

void FKiteTouchStick::End()
{
	PointerIndex = INDEX_NONE;
}

FVector2D FKiteTouchStick::GetValue() const
{
	return IsActive() ? KiteTouch::StickValue(Finger - Origin, Radius, DeadzoneFraction) : FVector2D::ZeroVector;
}

FVector2D FKiteTouchStick::GetKnob() const
{
	const FVector2D Offset = Finger - Origin;
	const double Distance = Offset.Size();
	return Distance > Radius && Distance > 0.0 ? Origin + Offset / Distance * Radius : Finger;
}

// ---------------------------------------------------------------------------------------------
// Model

FKiteTouchModel::FKiteTouchModel()
{
	for (int32& Pointer : ButtonPointer)
	{
		Pointer = INDEX_NONE;
	}
	// The kite stick springs the bar back to the middle like the right stick: it does not follow.
	KiteStick.bFollow = false;
	// The board stick's base is fixed (BeginFixed).
	BoardStick.bFollow = false;
}

void FKiteTouchModel::SetLayout(const FKiteTouchLayout& InLayout)
{
	Layout = InLayout;
	BoardStick.Radius = Layout.StickRadius;
	KiteStick.Radius = Layout.StickRadius;
}

void FKiteTouchModel::SetKiteMode(EKiteTouchKiteMode InMode)
{
	if (KiteMode != InMode)
	{
		KiteMode = InMode;
		KiteStick.End();
		ButtonPointer[static_cast<int32>(EKiteTouchButton::Recentre)] = INDEX_NONE;
	}
}

void FKiteTouchModel::SetPowerMode(EKiteTouchPowerMode InMode)
{
	if (PowerMode != InMode)
	{
		PowerMode = InMode;
		// The slider comes or goes: the thumb on it lets go, and the bar stays where it is.
		SliderPointer = INDEX_NONE;
		bSliderPending = false;
	}
}

void FKiteTouchModel::PowerSliderArrived()
{
	if (!IsPowerSliderHeld())
	{
		bSliderPending = false;
	}
}

void FKiteTouchModel::SyncPowerSlider(float Bar)
{
	if (!HasPowerSliderRequest())
	{
		SliderValue = FMath::Clamp(Bar, 0.0f, 1.0f);
	}
}

bool FKiteTouchModel::HitsPowerSlider(const FVector2D& At, bool bWithSlop) const
{
	if (!IsPowerSliderShown() || Layout.PowerSlider.GetSize().X <= 0.0)
	{
		return false;
	}
	const float Slop = bWithSlop ? Layout.HitSlop : 0.0f;
	return Layout.PowerSlider.ExpandBy(Slop).IsInsideOrOn(At);
}

bool FKiteTouchModel::IsButtonShown(EKiteTouchButton Button) const
{
	switch (Button)
	{
	case EKiteTouchButton::Recentre:
		return KiteMode == EKiteTouchKiteMode::Tilt;
	case EKiteTouchButton::GrabFront:
	case EKiteTouchButton::GrabBack:
	case EKiteTouchButton::OneFoot:
		return bTrickButtons && Context.bAirborne;
	case EKiteTouchButton::Pass:
		return bTrickButtons && Context.bPassAvailable && !Context.bBarLost;
	case EKiteTouchButton::Hook:
		return bTrickButtons && !Context.bAirborne && !Context.bBarLost;
	default:
		return Button != EKiteTouchButton::Count;
	}
}

bool FKiteTouchModel::MayShowButton(EKiteTouchButton Button) const
{
	switch (Button)
	{
	case EKiteTouchButton::Recentre:
		return KiteMode == EKiteTouchKiteMode::Tilt;
	case EKiteTouchButton::GrabFront:
	case EKiteTouchButton::GrabBack:
	case EKiteTouchButton::OneFoot:
	case EKiteTouchButton::Pass:
	case EKiteTouchButton::Hook:
		return bTrickButtons;
	default:
		return Button != EKiteTouchButton::Count;
	}
}

void FKiteTouchModel::SetRiderContext(const FKiteTouchRiderContext& InContext)
{
	const bool bLanded = Context.bAirborne && !InContext.bAirborne;
	Context = InContext;
	if (bLanded)
	{
		// Back on the water the stick is the board again, under the same thumb.
		bBoardStickTrick = false;
	}
	// A button that hides under the thumb lets go: a grab held into the landing must not still be
	// held at the next take-off.
	for (int32 Index = 0; Index < static_cast<int32>(EKiteTouchButton::Count); ++Index)
	{
		if (!IsButtonShown(static_cast<EKiteTouchButton>(Index)))
		{
			ButtonPointer[Index] = INDEX_NONE;
		}
	}
}

EKiteTouchButton FKiteTouchModel::HitButton(const FVector2D& At) const
{
	EKiteTouchButton Best = EKiteTouchButton::Count;
	float BestOver = TNumericLimits<float>::Max();
	for (int32 Index = 0; Index < static_cast<int32>(EKiteTouchButton::Count); ++Index)
	{
		const EKiteTouchButton Button = static_cast<EKiteTouchButton>(Index);
		if (!IsButtonShown(Button) || Layout.ButtonRadius[Index] <= 0.0f)
		{
			continue;
		}
		const float Distance = static_cast<float>(FVector2D::Distance(At, Layout.ButtonCentre[Index]));
		const float Over = Distance - Layout.ButtonRadius[Index];
		if (Over <= Layout.HitSlop && Over < BestOver)
		{
			Best = Button;
			BestOver = Over;
		}
	}
	return Best;
}

bool FKiteTouchModel::HitsGrabChord(const FVector2D& At) const
{
	return IsButtonShown(EKiteTouchButton::GrabFront) && IsButtonShown(EKiteTouchButton::GrabBack) && Layout.GrabChordRadius > 0.0f
		&& KiteTouch::HitCircle(At, Layout.GrabChordCentre, Layout.GrabChordRadius);
}

void FKiteTouchModel::Press(EKiteTouchButton Button, int32 PointerIndex)
{
	int32& Holder = ButtonPointer[static_cast<int32>(Button)];
	if (Holder != INDEX_NONE)
	{
		return;
	}
	Holder = PointerIndex;
	bPausePending |= Button == EKiteTouchButton::Pause;
	bRecentrePending |= Button == EKiteTouchButton::Recentre;
	bPassPending |= Button == EKiteTouchButton::Pass;
	if (Button == EKiteTouchButton::Hook)
	{
		// HOOK fires once held long enough (AdvanceTime).
		HookHeldSeconds = 0.0f;
	}
}

void FKiteTouchModel::AdvanceTime(float DeltaSeconds)
{
	if (!IsHeld(EKiteTouchButton::Hook) || HookHeldSeconds < 0.0f)
	{
		return;
	}
	HookHeldSeconds += FMath::Max(DeltaSeconds, 0.0f);
	if (HookHeldSeconds >= HookHoldSeconds)
	{
		bHookPending = true;
		HookHeldSeconds = -1.0f;
	}
}

float FKiteTouchModel::GetHookHoldFraction() const
{
	return IsHeld(EKiteTouchButton::Hook) && HookHeldSeconds >= 0.0f ? FMath::Clamp(HookHeldSeconds / HookHoldSeconds, 0.0f, 1.0f) : 0.0f;
}

void FKiteTouchModel::RollGrabs(int32 PointerIndex, const FVector2D& At)
{
	int32& Front = ButtonPointer[static_cast<int32>(EKiteTouchButton::GrabFront)];
	int32& Back = ButtonPointer[static_cast<int32>(EKiteTouchButton::GrabBack)];
	if (Front != PointerIndex && Back != PointerIndex)
	{
		return;
	}
	if (HitsGrabChord(At))
	{
		// Rolled on to the spot between them: both hands, the board-off.
		Press(EKiteTouchButton::GrabFront, PointerIndex);
		Press(EKiteTouchButton::GrabBack, PointerIndex);
		return;
	}
	auto Over = [this, &At](EKiteTouchButton Button)
	{
		return IsButtonShown(Button) && KiteTouch::HitCircle(At, Layout.Centre(Button), Layout.Radius(Button));
	};
	// Rolled off the spot on to one grab: that hand stays, the other lets go (the board-off's catch).
	// Anywhere else the thumb keeps what it holds, as on every other button.
	if (Over(EKiteTouchButton::GrabFront))
	{
		Press(EKiteTouchButton::GrabFront, PointerIndex);
		if (Back == PointerIndex)
		{
			Back = INDEX_NONE;
		}
	}
	else if (Over(EKiteTouchButton::GrabBack))
	{
		Press(EKiteTouchButton::GrabBack, PointerIndex);
		if (Front == PointerIndex)
		{
			Front = INDEX_NONE;
		}
	}
}

bool FKiteTouchModel::PointerDown(int32 PointerIndex, const FVector2D& At)
{
	if (!Layout.IsValid())
	{
		return false;
	}
	if (BoardStick.GetPointerIndex() == PointerIndex || KiteStick.GetPointerIndex() == PointerIndex || SliderPointer == PointerIndex)
	{
		return true;
	}
	for (const int32 Pointer : ButtonPointer)
	{
		if (Pointer == PointerIndex)
		{
			return true;
		}
	}

	auto TakeSlider = [this, PointerIndex, &At]()
	{
		// The knob goes to the thumb and stays the thumb's until it lifts.
		SliderPointer = PointerIndex;
		SliderValue = Layout.PowerSliderValueAt(static_cast<float>(At.Y));
		bSliderPending = true;
	};
	// On the strip itself the slider wins; in the slop round it a button that is also hit comes first.
	if (!IsPowerSliderHeld() && HitsPowerSlider(At, false))
	{
		TakeSlider();
		return true;
	}
	if (HitsGrabChord(At))
	{
		Press(EKiteTouchButton::GrabFront, PointerIndex);
		Press(EKiteTouchButton::GrabBack, PointerIndex);
		return true;
	}
	const EKiteTouchButton Button = HitButton(At);
	if (Button != EKiteTouchButton::Count)
	{
		const bool bJumpFree = !IsHeld(EKiteTouchButton::Jump);
		Press(Button, PointerIndex);
		bJumpPressUnreported |= Button == EKiteTouchButton::Jump && bJumpFree;
		return true;
	}
	if (!IsPowerSliderHeld() && HitsPowerSlider(At))
	{
		TakeSlider();
		return true;
	}
	if (Layout.LeftZone.IsInsideOrOn(At) && !BoardStick.IsActive())
	{
		// The base is fixed: the thumb's offset from it is the stick's deflection from the first frame.
		BoardStick.BeginFixed(PointerIndex, Layout.BoardStickHome, At);
		// Touched down while loading or in the air: the trick stick (IA_Rotate held with it).
		bBoardStickTrick = bTrickButtons && (Context.bAirborne || IsJumpDown());
		return true;
	}
	if (KiteMode == EKiteTouchKiteMode::Drag && Layout.RightZone.IsInsideOrOn(At) && !KiteStick.IsActive())
	{
		KiteStick.Begin(PointerIndex, At);
		return true;
	}
	return false;
}

bool FKiteTouchModel::PointerMove(int32 PointerIndex, const FVector2D& At)
{
	if (BoardStick.GetPointerIndex() == PointerIndex)
	{
		BoardStick.Move(At);
		return true;
	}
	if (KiteStick.GetPointerIndex() == PointerIndex)
	{
		KiteStick.Move(At);
		return true;
	}
	if (SliderPointer == PointerIndex)
	{
		// The touch is the slider's wherever it goes: it never presses a button on the way.
		SliderValue = Layout.PowerSliderValueAt(static_cast<float>(At.Y));
		bSliderPending = true;
		return true;
	}
	// A thumb that slides off a button keeps holding it: a load is not popped by a wobble. The grabs
	// roll: on to the spot between them for both, back on to one to let the other go.
	RollGrabs(PointerIndex, At);
	for (const int32 Pointer : ButtonPointer)
	{
		if (Pointer == PointerIndex)
		{
			return true;
		}
	}
	return false;
}

bool FKiteTouchModel::PointerUp(int32 PointerIndex, const FVector2D& At)
{
	bool bTaken = false;
	if (BoardStick.GetPointerIndex() == PointerIndex)
	{
		BoardStick.End();
		bBoardStickTrick = false;
		bTaken = true;
	}
	if (KiteStick.GetPointerIndex() == PointerIndex)
	{
		KiteStick.End();
		bTaken = true;
	}
	if (SliderPointer == PointerIndex)
	{
		// Let go where the thumb last moved it (the lift's own position is not trusted: some platforms
		// report none). The knob stays there.
		SliderPointer = INDEX_NONE;
		bTaken = true;
	}
	for (int32& Pointer : ButtonPointer)
	{
		if (Pointer == PointerIndex)
		{
			Pointer = INDEX_NONE;
			bTaken = true;
		}
	}
	return bTaken;
}

void FKiteTouchModel::ReleaseAll()
{
	BoardStick.End();
	KiteStick.End();
	SliderPointer = INDEX_NONE;
	bSliderPending = false;
	bBoardStickTrick = false;
	for (int32& Pointer : ButtonPointer)
	{
		Pointer = INDEX_NONE;
	}
	bJumpPressUnreported = false;
	bPausePending = false;
	bRecentrePending = false;
	bHookPending = false;
	bPassPending = false;
}

FKiteTouchFrame FKiteTouchModel::ConsumeFrame()
{
	FKiteTouchFrame Frame;
	Frame.BoardStick = BoardStick.GetValue();
	if (KiteMode == EKiteTouchKiteMode::Drag)
	{
		const FVector2D Kite = KiteStick.GetValue();
		Frame.Steer = static_cast<float>(Kite.X);
		// Thumb down is the stick pulled back: the bar in. With the power slider the bar is the slider's
		// alone (a stick that springs back would pull the bar off where the slider left it).
		Frame.Sheet = PowerMode == EKiteTouchPowerMode::Slider ? 0.0f : static_cast<float>(-Kite.Y);
	}
	Frame.bJump = IsJumpDown() || bJumpPressUnreported;
	bJumpPressUnreported = false;
	Frame.bRotate = IsBoardStickTrick();
	Frame.bGrabFront = IsHeld(EKiteTouchButton::GrabFront);
	Frame.bGrabBack = IsHeld(EKiteTouchButton::GrabBack);
	Frame.bOneFoot = IsHeld(EKiteTouchButton::OneFoot);
	Frame.bPausePressed = bPausePending;
	Frame.bRecentrePressed = bRecentrePending;
	Frame.bHookPressed = bHookPending;
	Frame.bPassPressed = bPassPending;
	bPausePending = false;
	bRecentrePending = false;
	bHookPending = false;
	bPassPending = false;
	return Frame;
}

// ---------------------------------------------------------------------------------------------
// Device policy

bool KiteTouch::ShouldShowControls(bool bTouchCapable, EKiteInputDevice LastDevice, int32 ForceMode)
{
	if (ForceMode == 1)
	{
		return true;
	}
	if (ForceMode == 2)
	{
		return false;
	}
	return bTouchCapable && LastDevice != EKiteInputDevice::Gamepad;
}

EKiteInputDevice KiteTouch::ActiveInputDevice(bool bTouchCapable, EKiteInputDevice LastDevice, int32 ForceMode)
{
	if (LastDevice != EKiteInputDevice::Unknown)
	{
		return LastDevice;
	}
	return ShouldShowControls(bTouchCapable, LastDevice, ForceMode) ? EKiteInputDevice::Touch : EKiteInputDevice::Unknown;
}

EKiteInputDevice KiteTouch::DeviceForKey(const FKey& Key)
{
	if (Key.IsGamepadKey())
	{
		return EKiteInputDevice::Gamepad;
	}
	if (Key.IsTouch() || Key.IsGesture())
	{
		return EKiteInputDevice::Touch;
	}
	return Key.IsValid() ? EKiteInputDevice::KeyboardMouse : EKiteInputDevice::Unknown;
}

// ---------------------------------------------------------------------------------------------
// Tilt

FVector KiteTilt::ScreenUpFromEngineGravity(const FVector& Gravity, int32 UnifyMotionSpace)
{
	if (UnifyMotionSpace == 0)
	{
		// Legacy: the engine has already turned the device's axes to the screen's.
		return (-Gravity).GetSafeNormal();
	}
	FVector Unreal = Gravity;
	if (UnifyMotionSpace == 2)
	{
		Unreal = FVector(Gravity.Y, Gravity.X, Gravity.Z);
	}
	// Unreal's space: X into the screen, Y to its right, Z up it.
	const FVector Up = -Unreal;
	return FVector(Up.Y, Up.Z, -Up.X).GetSafeNormal();
}

FVector KiteTilt::EngineGravityFromScreenUp(const FVector& ScreenUp, int32 UnifyMotionSpace)
{
	if (UnifyMotionSpace == 0)
	{
		return -ScreenUp;
	}
	const FVector Up(-ScreenUp.Z, ScreenUp.X, ScreenUp.Y);
	const FVector Unreal = -Up;
	return UnifyMotionSpace == 2 ? FVector(Unreal.Y, Unreal.X, Unreal.Z) : Unreal;
}

float KiteTilt::RollDeg(const FVector& ScreenUp)
{
	// One end down: the screen's right axis points below the horizon, so "up" leans to the left.
	const FVector Up = ScreenUp.GetSafeNormal();
	return FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(static_cast<float>(-Up.X), -1.0f, 1.0f)));
}

float KiteTilt::PitchDeg(const FVector& ScreenUp)
{
	// Upright and facing the player, up is along the screen: 0. Tipped back to look at, up gains a
	// part out of the screen (negative); tipped towards the player, into it (positive).
	const FVector Up = ScreenUp.GetSafeNormal();
	return FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(-Up.Z), static_cast<float>(Up.Y)));
}

FVector KiteTilt::ScreenUpFor(float InRollDeg, float InPitchDeg)
{
	const float Roll = FMath::DegreesToRadians(InRollDeg);
	const float Pitch = FMath::DegreesToRadians(InPitchDeg);
	return FVector(-FMath::Sin(Roll), FMath::Cos(Roll) * FMath::Cos(Pitch), -FMath::Cos(Roll) * FMath::Sin(Pitch)).GetSafeNormal();
}

void FKiteTiltOrientation::Apply(FVector& InOutScreenUp)
{
	if (bFlipped)
	{
		InOutScreenUp.X = -InOutScreenUp.X;
		InOutScreenUp.Y = -InOutScreenUp.Y;
	}
	if (InOutScreenUp.Y < -FlipThreshold)
	{
		// Gravity towards the top edge of an upright interface: the axes are for the other landscape.
		bFlipped = !bFlipped;
		InOutScreenUp.X = -InOutScreenUp.X;
		InOutScreenUp.Y = -InOutScreenUp.Y;
	}
}

FKiteTiltBar::FKiteTiltBar()
{
	Mapping.SteerFullDeg = BaseSteerFullDeg;
	Mapping.SteerDeadzoneDeg = BaseSteerDeadzoneDeg;
	SheetFullDeg = BaseSheetFullDeg;
}

void FKiteTiltBar::Calibrate(const FVector& ScreenUp)
{
	// However the phone is held now is the bar level and in the middle.
	Mapping.Calibrate(KiteTilt::RollDeg(ScreenUp), KiteTilt::PitchDeg(ScreenUp), 0.5f);
	bCalibrated = true;
}

float FKiteTiltBar::GetSteer(const FVector& ScreenUp) const
{
	if (!bCalibrated)
	{
		return 0.0f;
	}
	FMotionBarMapping Scaled = Mapping;
	Scaled.SteerFullDeg = FMath::Max(Mapping.SteerFullDeg / FMath::Max(Sensitivity, 0.1f), Mapping.SteerDeadzoneDeg + 1.0f);
	return Scaled.GetSteer(KiteTilt::RollDeg(ScreenUp));
}

float FKiteTiltBar::GetSheet(const FVector& ScreenUp) const
{
	if (!bCalibrated)
	{
		return 0.0f;
	}
	const float Off = FMath::FindDeltaAngleDegrees(Mapping.NeutralPitchDeg, KiteTilt::PitchDeg(ScreenUp));
	const float Beyond = FMath::Max(FMath::Abs(Off) - SheetDeadzoneDeg, 0.0f);
	const float Full = FMath::Max(SheetFullDeg / FMath::Max(Sensitivity, 0.1f), SheetDeadzoneDeg + 1.0f);
	return FMath::Clamp(Beyond / (Full - SheetDeadzoneDeg), 0.0f, 1.0f) * FMath::Sign(Off);
}
