#pragma once

#include "CoreMinimal.h"
#include "Layout/Margin.h"

class UCanvas;

/**
 * The riding HUD's look (AKiteSurfHUD, the lesson layer): one palette, one type scale, one layout that
 * scales with the screen and keeps inside the safe area, eased motion, and the Canvas shapes the gauges
 * are drawn with. Everything here is procedural: no textures, fonts or materials to generate.
 */
namespace KiteHUDPalette
{
	/** Primary text and glyphs. */
	inline const FLinearColor Ink(0.96f, 0.98f, 1.0f, 1.0f);
	/** Secondary text: captions, units, details. */
	inline const FLinearColor InkDim(0.72f, 0.80f, 0.88f, 1.0f);
	/** The glass behind a gauge or card: dark, mostly see-through. */
	inline const FLinearColor Glass(0.01f, 0.04f, 0.08f, 0.38f);
	/** Glass for a card that holds several lines of text (results, lesson panel). */
	inline const FLinearColor GlassStrong(0.01f, 0.035f, 0.07f, 0.66f);
	/** An empty gauge track. */
	inline const FLinearColor Track(1.0f, 1.0f, 1.0f, 0.16f);
	/** The rider's own input: the bar, the steer. */
	inline const FLinearColor Accent(0.25f, 0.85f, 1.0f, 1.0f);
	/** The kite: its marker, its loop. */
	inline const FLinearColor Kite(1.0f, 0.58f, 0.16f, 1.0f);
	/** Records: a new best, the session clock. */
	inline const FLinearColor Gold(1.0f, 0.84f, 0.30f, 1.0f);
	inline const FLinearColor Good(0.40f, 0.95f, 0.55f, 1.0f);
	inline const FLinearColor Warn(1.0f, 0.64f, 0.20f, 1.0f);
	inline const FLinearColor Danger(1.0f, 0.36f, 0.36f, 1.0f);
	/** The red of the bar's left half, as on a real bar. */
	inline const FLinearColor BarLeft(0.95f, 0.25f, 0.25f, 1.0f);

	/** A colour with its alpha multiplied by Alpha. */
	inline FLinearColor Fade(const FLinearColor& Color, float Alpha) { return FLinearColor(Color.R, Color.G, Color.B, Color.A * FMath::Clamp(Alpha, 0.0f, 1.0f)); }

	/** The power gauge's colour for a tension fraction 0..1: green, gold at the rider's weight, orange, red at the top. */
	KITESURF_API FLinearColor PowerColor(float Fraction);
}

/** The layout's spacing grid, in design pixels (multiply by FKiteHUDLayout::Scale). */
namespace KiteHUDGrid
{
	/** Between neighbouring gauges and cards. */
	constexpr float Gap = 12.0f;
	/** The top row's height: the speed card and the wind dial's glass. */
	constexpr float RowHeight = 128.0f;
	/** A chip's height per pixel of its type size (KiteHUDDraw::Chip: a 1.2 line and 0.18 padding above and below). */
	constexpr float ChipHeight = 1.56f;
	/** The type size of the wind window's caption ("WIND WINDOW"), under its base. */
	constexpr float WindowCaptionType = 13.0f;
}

/**
 * Type sizes in design pixels. Draw text at FKiteHUDLayout::Type(size), not Px(size): on a phone the small
 * sizes are lifted towards Gauge (PhoneLift), so captions and body text stay readable at arm's length.
 */
namespace KiteHUDType
{
	constexpr float Caption = 15.0f;
	constexpr float Body = 20.0f;
	constexpr float Title = 26.0f;
	constexpr float Gauge = 30.0f;
	constexpr float Big = 54.0f;
	constexpr float Hero = 76.0f;

	/**
	 * On a phone (the touch layout on a screen at least PhoneAspect wide for its height) a size below Gauge
	 * moves this share of the way up to it: Caption 15 -> 21, Body 20 -> 24, Title 26 -> 27.6; Gauge and
	 * up are unchanged. On an iPhone 17 Pro that is a caption of about 10 pt and body text of about 11.5 pt
	 * (7 and 9.5 pt without it). A tablet's screen is big enough as it is.
	 */
	constexpr float PhoneLift = 0.4f;
	constexpr float PhoneAspect = 1.7f;
	/** The smallest a phone's caption and body text may be, in points (KiteSurf.HUD.PhoneTextIsReadable). */
	constexpr float PhoneMinCaptionPt = 9.5f;
	constexpr float PhoneMinBodyPt = 11.0f;
}

enum class EKiteHUDFont : uint8
{
	Regular,
	Bold
};

enum class EKiteHUDAlign : uint8
{
	Left,
	Centre,
	Right
};

/**
 * Where everything goes on a screen. Positions are Canvas pixels. Design sizes are for a 1080-pixel-tall
 * 16:9 screen and multiplied by Scale. Placement is anchored to the corners of the safe rectangle, never
 * to absolute pixels.
 *
 * Zones, the same on every screen: the rider's numbers top left (the speed card and the wind dial in one
 * row, sharing its top and bottom edges), the kite's power and bar on the right, the centred cards (lesson
 * panel, session row, jump readout, trick card) top centre, the alert pills bottom centre. Every gauge's
 * top edge is the safe area's top edge, and neighbours are KiteHUDGrid::Gap apart.
 *
 * Desktop: the wind window bottom left and the power ring bottom right, standing on the safe area's
 * bottom edge. Touch (iPhone, iPad, or kitesurf.HUD.TouchLayout 1): the bottom corners are the thumbs'
 * (the board stick, JUMP and its trick buttons), so the wind window goes under the top row and the power
 * ring into the top right corner, each as big as fits above the thumbs' controls; II and LEVEL sit in the
 * top left corner and the left cluster starts right of them. Everything is drawn larger for a small
 * screen held at arm's length.
 */
struct KITESURF_API FKiteHUDLayout
{
	FVector2D Screen = FVector2D::ZeroVector;
	/** Inside the platform's safe zone (notch, rounded corners) and the HUD's own edge margins. */
	FBox2D Safe = FBox2D(ForceInit);
	/** Design pixels to Canvas pixels. */
	float Scale = 1.0f;
	bool bTouch = false;
	/** The bottom corners kept free for touch controls; empty boxes on desktop. */
	FBox2D TouchLeft = FBox2D(ForceInit);
	FBox2D TouchRight = FBox2D(ForceInit);

	/** Where the left cluster starts: the safe area's left edge, or right of the touch controls' II and LEVEL. */
	float ClusterLeft = 0.0f;

	/** The speed readout, top left. */
	FBox2D SpeedBox = FBox2D(ForceInit);
	/** Where the kite school's speed band goes. */
	FVector2D SpeedBandOrigin = FVector2D::ZeroVector;
	float SpeedBandWidth = 0.0f;

	/** The wind dial, beside the speed card. */
	FVector2D CompassCentre = FVector2D::ZeroVector;
	float CompassRadius = 0.0f;
	FBox2D CompassBox = FBox2D(ForceInit);

	/** The wind window: the centre of the semicircle's base (the rider), its radius, and its bounds with the caption. */
	FVector2D WindowCentre = FVector2D::ZeroVector;
	float WindowRadius = 0.0f;
	FBox2D WindowBox = FBox2D(ForceInit);

	/** The power ring with the bar inside it. */
	FVector2D PowerCentre = FVector2D::ZeroVector;
	float PowerRadius = 0.0f;
	FBox2D PowerBox = FBox2D(ForceInit);

	/** The horizontal band between the two columns, for cards centred on the screen. */
	float CentreLeft = 0.0f;
	float CentreRight = 0.0f;
	/** The top of the centre stack (jump readout, trick card). */
	float TopY = 0.0f;
	/** The bottom of the bottom-centre stack (notices, the landing card, kite alerts), growing upwards. */
	float AlertBottomY = 0.0f;

	/**
	 * Areas drawn over the HUD by something else, in Canvas pixels: the touch controls' buttons and idle sticks
	 * (UKiteSurfTouchControls::GetHUDReservedBoxes), set by AKiteSurfHUD every frame; empty when no touch
	 * controls show. Compute leaves it empty. The centred cards (the lesson panel, the tutorial banner, the
	 * jump card, the alert pills) are placed with CentreBand / PlaceCentred so they keep out of these.
	 */
	TArray<FBox2D> Reserved;

	/** How far small type is lifted towards KiteHUDType::Gauge: KiteHUDType::PhoneLift on a phone, else 0. */
	float TypeLift = 0.0f;

	/** A design size in Canvas pixels. */
	float Px(float Design) const { return Design * Scale; }

	/** A type size in design pixels after the phone's lift (KiteHUDType::PhoneLift). */
	float TypeDesign(float Design) const { return Design + TypeLift * FMath::Max(KiteHUDType::Gauge - Design, 0.0f); }

	/** A type size (KiteHUDType) in Canvas pixels: the size to draw text at. */
	float Type(float Design) const { return TypeDesign(Design) * Scale; }

	/**
	 * The free horizontal stretch (X left, Y right) for something centred on the screen that spans Top..Bottom:
	 * CentreLeft..CentreRight, narrowed past every Reserved box it would overlap: a box left of the screen's
	 * middle moves the left end to its right edge, one right of it the right end to its left edge, with a gap.
	 */
	FVector2D CentreBand(float Top, float Bottom) const;

	/**
	 * A box for a card Width x Height centred on the screen with its top at Top, kept inside CentreBand: as
	 * near the middle as it fits, narrowed to the band when wider. When the band beside the reserved areas is
	 * narrower than MinWidth, the card moves down below them instead (a phone's top buttons). Never overlaps
	 * a Reserved box unless no place is free at all.
	 */
	FBox2D PlaceCentred(float Top, float Width, float Height, float MinWidth) const;

	/** True when Box overlaps any Reserved area (edges touching do not count). */
	bool OverlapsReserved(const FBox2D& Box) const;

	/**
	 * The layout for a Canvas of ScreenSize, the touch layout on or off, and the player's HUD scale
	 * (kitesurf.HUD.Scale, 0.5..2). PlatformSafePadding is the safe-zone inset the engine has already taken
	 * off the Canvas (UCanvas::ApplySafeZoneTransform: the Canvas is drawn inside it), in Canvas pixels; the
	 * HUD's own edge margins are measured from the screen's edge, so that much of them is not added again.
	 *
	 * KeepOut (Canvas pixels) is what the touch controls draw over the HUD and the gauges must stay clear of
	 * (UKiteSurfTouchControls::GetHUDKeepOutBoxes: II and LEVEL, the idle board stick, JUMP and every trick
	 * button round it): the left cluster starts right of what is in the top left corner, and the touch
	 * layout's columns end above what is below them. Reserved is left empty.
	 */
	static FKiteHUDLayout Compute(const FVector2D& ScreenSize, const FMargin& PlatformSafePadding, bool bTouchLayout, float UserScale = 1.0f, TConstArrayView<FBox2D> KeepOut = TConstArrayView<FBox2D>());

	/** The boxes of the always-on gauges, for overlap checks. */
	TArray<FBox2D> GetGaugeBoxes() const { return { SpeedBox, CompassBox, WindowBox, PowerBox }; }
};

/** Eased motion for gauges and callouts. All of it is frame-rate independent. */
namespace KiteHUDEase
{
	/**
	 * Moves Current towards Target, closing half the gap every HalfLifeSeconds: the same curve at any
	 * frame rate, never overshooting. A half-life of 0 (or less) snaps.
	 */
	KITESURF_API float Towards(float Current, float Target, float DeltaSeconds, float HalfLifeSeconds);

	/** As Towards for an angle in degrees, the short way round; the result is in -180..180. */
	KITESURF_API float TowardsAngleDeg(float CurrentDeg, float TargetDeg, float DeltaSeconds, float HalfLifeSeconds);

	/** Ease-out with overshoot ("back"), 0 at T=0 and 1 at T=1, peaking a little above 1 on the way. */
	KITESURF_API float OutBack(float T);

	/**
	 * The scale of a callout that pops in: from 0.6 at Age 0, overshooting to about 1.1, settled at 1 by
	 * PopSeconds.
	 */
	KITESURF_API float PopScale(float AgeSeconds, float PopSeconds = 0.35f);

	/** The alpha of a callout shown for LifeSeconds: fades in over 0.12 s and out over the last FadeSeconds. */
	KITESURF_API float CalloutAlpha(float AgeSeconds, float LifeSeconds, float FadeSeconds = 0.5f);
}

/**
 * The power surge cue: a short pulse on the power gauge when the line tension jumps (a gust, a sent kite,
 * a pop). It fires on a rise of at least RiseThreshold of full scale within about a fifth of a second,
 * decays over DecaySeconds, and cannot fire again for CooldownSeconds, so a tension that keeps rising or
 * hovers high does not flicker it.
 */
struct KITESURF_API FKiteHUDPowerSurge
{
	float RiseThreshold = 0.22f;
	float WindowSeconds = 0.2f;
	float DecaySeconds = 0.6f;
	float CooldownSeconds = 1.0f;

	/** Feeds this frame's tension fraction (0..1); returns the pulse, 1 when it has just fired, down to 0. */
	float Update(float TensionFraction, float DeltaSeconds);

	float GetPulse() const { return Pulse; }
	int32 GetSurgeCount() const { return SurgeCount; }

private:
	/** The lowest fraction seen over the last WindowSeconds (a decaying floor). */
	float Floor = -1.0f;
	float Pulse = 0.0f;
	float Cooldown = 0.0f;
	int32 SurgeCount = 0;
};

/** The Canvas shapes the HUD is drawn with: filled, with a feathered (anti-aliased) edge. Angles are degrees, 0 up, clockwise. */
namespace KiteHUDDraw
{
	/** The point at Radius from Centre at the angle AngleDeg (0 up, 90 right). */
	KITESURF_API FVector2D OnDial(const FVector2D& Centre, float Radius, float AngleDeg);

	KITESURF_API void ConvexPolygon(UCanvas* Canvas, TConstArrayView<FVector2D> Points, const FLinearColor& Color, float Feather = 1.0f);
	KITESURF_API void RoundedRect(UCanvas* Canvas, const FBox2D& Box, float Radius, const FLinearColor& Color, float Feather = 1.0f);
	/** A glass card: a rounded, see-through panel, with an accent stripe down its left side when Accent has alpha. */
	KITESURF_API void Panel(UCanvas* Canvas, const FBox2D& Box, float Scale, const FLinearColor& Fill = KiteHUDPalette::Glass, const FLinearColor& Accent = FLinearColor::Transparent);
	KITESURF_API void Circle(UCanvas* Canvas, const FVector2D& Centre, float Radius, const FLinearColor& Color, float Feather = 1.0f);
	/** A pie slice from StartDeg to EndDeg, InnerColor at the centre blending to OuterColor at the rim. */
	KITESURF_API void Pie(UCanvas* Canvas, const FVector2D& Centre, float Radius, float StartDeg, float EndDeg, const FLinearColor& InnerColor, const FLinearColor& OuterColor, float Feather = 1.0f);
	/** A stroked arc, its colour blending from StartColor to EndColor along it, with rounded ends if bRoundCaps. */
	KITESURF_API void Arc(UCanvas* Canvas, const FVector2D& Centre, float Radius, float Thickness, float StartDeg, float EndDeg, const FLinearColor& StartColor, const FLinearColor& EndColor, bool bRoundCaps = true, float Feather = 1.0f);
	KITESURF_API void Line(UCanvas* Canvas, const FVector2D& A, const FVector2D& B, float Thickness, const FLinearColor& Color, bool bRoundCaps = true, float Feather = 1.0f);

	/** The size a string takes at SizePx (Canvas pixels); estimated when Slate is not running (tests). */
	KITESURF_API FVector2D TextSize(const FString& Text, float SizePx, EKiteHUDFont Font = EKiteHUDFont::Regular);
	/**
	 * Draws a string with its top at Position.Y, aligned on Position.X, crisp at any size (the font is
	 * rasterised at SizePx, not stretched), with a soft drop shadow that keeps it readable over sky and
	 * spray. Returns its size.
	 */
	KITESURF_API FVector2D Text(UCanvas* Canvas, const FString& Text, const FVector2D& Position, float SizePx, EKiteHUDFont Font, const FLinearColor& Color, EKiteHUDAlign Align = EKiteHUDAlign::Left, bool bShadow = true);
	/** A rounded pill with a label in it, centred on CentreX with its top at Top; returns its box. */
	KITESURF_API FBox2D Chip(UCanvas* Canvas, const FString& Label, float CentreX, float Top, float SizePx, const FLinearColor& Ink, const FLinearColor& Fill, float Scale);
	/**
	 * A card's tappable pill filling Box, its label centred: gold when bPrimary, glass with a soft rim
	 * otherwise; bDown (a finger on it) sinks it a little. The look of the kite school's result card buttons.
	 */
	KITESURF_API void PillButton(UCanvas* Canvas, const FBox2D& Box, const FString& Label, float SizePx, bool bPrimary, bool bDown, float Scale);
}
