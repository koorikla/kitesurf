#include "UI/KiteSurfHUDStyle.h"

#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"

FLinearColor KiteHUDPalette::PowerColor(float Fraction)
{
	const float F = FMath::Clamp(Fraction, 0.0f, 1.0f);
	// The rider's weight sits at about 0.6 of full scale: gold there, green below, orange then red above.
	if (F < 0.45f)
	{
		return FMath::Lerp(Good, Gold, F / 0.45f);
	}
	if (F < 0.75f)
	{
		return FMath::Lerp(Gold, Warn, (F - 0.45f) / 0.30f);
	}
	return FMath::Lerp(Warn, Danger, (F - 0.75f) / 0.25f);
}

// --- Layout ---

FKiteHUDLayout FKiteHUDLayout::Compute(const FVector2D& ScreenSize, const FMargin& PlatformSafePadding, bool bTouchLayout, float UserScale, TConstArrayView<FBox2D> KeepOut)
{
	FKiteHUDLayout L;
	const float W = FMath::Max(static_cast<float>(ScreenSize.X), 1.0f);
	const float H = FMath::Max(static_cast<float>(ScreenSize.Y), 1.0f);
	L.Screen = FVector2D(W, H);
	L.bTouch = bTouchLayout;

	// The design is for 1920x1080; a narrower screen fits by width. A phone held at arm's length needs
	// everything larger than its share of a monitor would be, so the touch layout is drawn 1.35x bigger.
	const float Fit = FMath::Min(H / 1080.0f, W / 1920.0f);
	const float User = FMath::Clamp(UserScale, 0.5f, 2.0f);
	L.Scale = (bTouchLayout ? FMath::Clamp(Fit * 1.35f, 0.5f, 3.0f) : FMath::Clamp(Fit, 0.7f, 3.0f)) * User;
	const float S = L.Scale;
	// A phone's small type is lifted (KiteHUDType::PhoneLift); a tablet's screen is big enough as it is.
	L.TypeLift = bTouchLayout && W / H >= KiteHUDType::PhoneAspect ? KiteHUDType::PhoneLift : 0.0f;

	// Edges. On a touch screen the notch and the rounded corners sit at the short sides, so the sides keep
	// a wide margin, measured from the screen's edge: the part of it the platform's safe zone already took
	// off the Canvas (UCanvas::ApplySafeZoneTransform) is not added again. A desktop preview of the touch
	// layout, with no safe zone, gets the whole margin.
	FMargin Edge;
	if (bTouchLayout)
	{
		Edge = FMargin(0.065f * W, 0.035f * H, 0.065f * W, 0.05f * H);
	}
	else
	{
		const float M = FMath::Max(12.0f, 0.022f * H);
		Edge = FMargin(M, M, M, M);
	}
	const float MinEdge = FMath::Max(8.0f, 0.012f * H);
	const float Left = FMath::Max(Edge.Left - PlatformSafePadding.Left, MinEdge);
	const float Top = FMath::Max(Edge.Top - PlatformSafePadding.Top, MinEdge);
	const float Right = FMath::Max(Edge.Right - PlatformSafePadding.Right, MinEdge);
	const float Bottom = FMath::Max(Edge.Bottom - PlatformSafePadding.Bottom, MinEdge);
	L.Safe = FBox2D(FVector2D(Left, Top), FVector2D(W - Right, H - Bottom));

	// One spacing unit between neighbours, everywhere.
	const float Gap = KiteHUDGrid::Gap * S;
	// Design sizes. The speed card and the wind dial's glass are the same height, so the top row shares
	// one top and one bottom edge; the power ring's glass shares the top edge.
	const float SpeedW = 220.0f;
	const float SpeedH = KiteHUDGrid::RowHeight;
	const float CompassPad = 8.0f;
	const float CompassR = 0.5f * KiteHUDGrid::RowHeight - CompassPad;
	/** The GUST / LULL chip sits on the dial's bottom rim and sticks out this far. */
	const float CompassChip = 16.0f + KiteHUDGrid::ChipHeight * (L.TypeDesign(KiteHUDType::Caption) - KiteHUDType::Caption);
	const float WindowPad = 12.0f;
	const float WindowCaption = FMath::Max(26.0f, 10.0f + 1.2f * L.TypeDesign(KiteHUDGrid::WindowCaptionType));
	const float WindowMaxR = 120.0f;
	const float PowerPad = 14.0f;
	/** Under the power ring: its chip row (UNHOOKED, LOOP, ROTATE...) and the pre-wind meter. */
	const float PowerBelow = 56.0f + KiteHUDGrid::ChipHeight * (L.TypeDesign(KiteHUDType::Caption) - KiteHUDType::Caption);
	const float PowerMaxR = 86.0f;

	L.CompassRadius = CompassR * S;
	L.WindowRadius = WindowMaxR * S;
	L.PowerRadius = PowerMaxR * S;

	auto CompassBoxAt = [&](const FVector2D& Centre)
	{
		const float R = L.CompassRadius + CompassPad * S;
		return FBox2D(Centre - FVector2D(R, R), Centre + FVector2D(R, R + CompassChip * S));
	};
	auto WindowBoxAt = [&](const FVector2D& Base, float Radius)
	{
		const float R = Radius + WindowPad * S;
		return FBox2D(FVector2D(Base.X - R, Base.Y - R), FVector2D(Base.X + R, Base.Y + WindowCaption * S));
	};
	auto PowerBoxAt = [&](const FVector2D& Centre, float Radius)
	{
		return FBox2D(FVector2D(Centre.X - Radius - PowerPad * S, Centre.Y - Radius - PowerPad * S), FVector2D(Centre.X + Radius + PowerPad * S, Centre.Y + Radius + PowerBelow * S));
	};
	// The lowest a column spanning X0..X1 from Y0 down may reach: above every keep-out area in its way.
	auto ColumnBottom = [&](float X0, float X1, float Y0, float Limit)
	{
		for (const FBox2D& K : KeepOut)
		{
			if (K.bIsValid && K.Max.X > X0 && K.Min.X < X1 && K.Max.Y > Y0)
			{
				Limit = FMath::Min(Limit, static_cast<float>(K.Min.Y));
			}
		}
		return Limit;
	};

	// The left cluster starts at the safe area's left edge, or right of what the touch controls put in the
	// top left corner (II and LEVEL), so the two read as columns.
	float ClusterLeft = L.Safe.Min.X;
	for (const FBox2D& K : KeepOut)
	{
		if (K.bIsValid && K.Min.X < 0.3f * W && K.Max.Y < 0.5f * H && K.Max.Y > L.Safe.Min.Y)
		{
			ClusterLeft = FMath::Max(ClusterLeft, static_cast<float>(K.Max.X) + Gap);
		}
	}
	L.ClusterLeft = ClusterLeft;

	// Top left, on every screen: the speed card, the wind dial beside it.
	L.SpeedBox = FBox2D(FVector2D(ClusterLeft, L.Safe.Min.Y), FVector2D(ClusterLeft, L.Safe.Min.Y) + FVector2D(SpeedW, SpeedH) * S);
	L.CompassCentre = FVector2D(L.SpeedBox.Max.X + Gap + (CompassR + CompassPad) * S, L.Safe.Min.Y + (CompassR + CompassPad) * S);
	L.CompassBox = CompassBoxAt(L.CompassCentre);
	const float RowBottom = FMath::Max(L.SpeedBox.Max.Y, L.CompassBox.Max.Y);

	if (!bTouchLayout)
	{
		// No thumbs in the bottom corners: the wind window bottom left, the power ring bottom right, both
		// standing on the safe area's bottom edge.
		L.WindowCentre = FVector2D(L.Safe.Min.X + L.WindowRadius + WindowPad * S, L.Safe.Max.Y - WindowCaption * S);
		L.WindowBox = WindowBoxAt(L.WindowCentre, L.WindowRadius);
		L.PowerCentre = FVector2D(L.Safe.Max.X - L.PowerRadius - PowerPad * S, L.Safe.Max.Y - L.PowerRadius - PowerBelow * S);
		L.PowerBox = PowerBoxAt(L.PowerCentre, L.PowerRadius);
		L.SpeedBandOrigin = FVector2D(L.SpeedBox.Min.X, RowBottom + Gap);
		L.SpeedBandWidth = 330.0f * S;
	}
	else
	{
		// The thumbs' corners: a quarter of the width, the lower part of the height, from the screen edges.
		L.TouchLeft = FBox2D(FVector2D(0.0f, 0.56f * H), FVector2D(0.27f * W, H));
		L.TouchRight = FBox2D(FVector2D(0.73f * W, 0.56f * H), FVector2D(W, H));

		// Left column: the wind window under the top row, as big as fits above the left thumb's corner.
		const float WindowTop = RowBottom + Gap;
		const float WindowSpan = 2.0f * (WindowMaxR + WindowPad) * S;
		const float LeftLimit = ColumnBottom(ClusterLeft, ClusterLeft + WindowSpan, WindowTop, FMath::Min(L.TouchLeft.Min.Y, L.Safe.Max.Y)) - Gap;
		const float WindowR = FMath::Clamp((LeftLimit - WindowTop) / S - WindowPad - WindowCaption, 60.0f, WindowMaxR);
		L.WindowRadius = WindowR * S;
		L.WindowCentre = FVector2D(ClusterLeft + (WindowR + WindowPad) * S, WindowTop + (WindowR + WindowPad) * S);
		L.WindowBox = WindowBoxAt(L.WindowCentre, L.WindowRadius);

		// Right column: the power ring in the top right corner, as big as fits above JUMP and its trick buttons.
		const float PowerSpan = 2.0f * (PowerMaxR + PowerPad) * S;
		const float RightLimit = ColumnBottom(L.Safe.Max.X - PowerSpan, L.Safe.Max.X, L.Safe.Min.Y, FMath::Min(L.TouchRight.Min.Y, L.Safe.Max.Y)) - Gap;
		const float PowerR = FMath::Clamp(((RightLimit - L.Safe.Min.Y) / S - PowerPad - PowerBelow) * 0.5f, 50.0f, PowerMaxR);
		L.PowerRadius = PowerR * S;
		L.PowerCentre = FVector2D(L.Safe.Max.X - (PowerR + PowerPad) * S, L.Safe.Min.Y + (PowerR + PowerPad) * S);
		L.PowerBox = PowerBoxAt(L.PowerCentre, L.PowerRadius);

		L.SpeedBandWidth = 330.0f * S;
		L.SpeedBandOrigin = FVector2D(W * 0.5f - L.SpeedBandWidth * 0.5f, L.Safe.Min.Y + 170.0f * S);
	}

	// The band between the left cluster and the right column, for the cards centred on the screen (top)
	// and the alert pills (bottom).
	L.CentreLeft = FMath::Max3(L.SpeedBox.Max.X, L.CompassBox.Max.X, L.WindowBox.Max.X) + Gap;
	L.CentreRight = L.PowerBox.Min.X - Gap;
	L.TopY = L.Safe.Min.Y;
	L.AlertBottomY = L.Safe.Max.Y - 8.0f * S;
	return L;
}

namespace KiteHUDLayoutPrivate
{
	/** Strict overlap: boxes that only share an edge do not overlap. */
	bool Overlaps(const FBox2D& A, const FBox2D& B)
	{
		return A.Min.X < B.Max.X && B.Min.X < A.Max.X && A.Min.Y < B.Max.Y && B.Min.Y < A.Max.Y;
	}
}

FVector2D FKiteHUDLayout::CentreBand(float Top, float Bottom) const
{
	const float Gap = Px(10.0f);
	const float Middle = static_cast<float>(Screen.X) * 0.5f;
	float Left = CentreLeft;
	float Right = CentreRight;
	for (const FBox2D& Box : Reserved)
	{
		if (!Box.bIsValid || Box.Max.Y <= Top || Box.Min.Y >= Bottom || Box.Max.X <= Left || Box.Min.X >= Right)
		{
			continue;
		}
		if (Box.GetCenter().X < Middle)
		{
			Left = FMath::Max(Left, static_cast<float>(Box.Max.X) + Gap);
		}
		else
		{
			Right = FMath::Min(Right, static_cast<float>(Box.Min.X) - Gap);
		}
	}
	return FVector2D(Left, FMath::Max(Left, Right));
}

FBox2D FKiteHUDLayout::PlaceCentred(float Top, float Width, float Height, float MinWidth) const
{
	const float Middle = static_cast<float>(Screen.X) * 0.5f;
	auto At = [&](float Y)
	{
		const FVector2D Band = CentreBand(Y, Y + Height);
		const float W = FMath::Min(Width, static_cast<float>(Band.Y - Band.X));
		const float X = FMath::Clamp(Middle - W * 0.5f, static_cast<float>(Band.X), static_cast<float>(Band.Y) - W);
		return FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + Height));
	};
	float Y = Top;
	FBox2D Box = At(Y);
	// Too narrow beside the reserved areas: step down below the lowest one in the way, a few times at most.
	for (int32 Step = 0; Step < 4 && Box.GetSize().X + 0.5f < FMath::Min(MinWidth, Width); ++Step)
	{
		const FBox2D Span(FVector2D(CentreLeft, Y), FVector2D(CentreRight, Y + Height));
		float Below = Y;
		for (const FBox2D& R : Reserved)
		{
			if (R.bIsValid && KiteHUDLayoutPrivate::Overlaps(R, Span))
			{
				Below = FMath::Max(Below, static_cast<float>(R.Max.Y) + Px(8.0f));
			}
		}
		if (Below <= Y)
		{
			break;
		}
		Y = Below;
		Box = At(Y);
	}
	return Box;
}

bool FKiteHUDLayout::OverlapsReserved(const FBox2D& Box) const
{
	for (const FBox2D& R : Reserved)
	{
		if (R.bIsValid && KiteHUDLayoutPrivate::Overlaps(R, Box))
		{
			return true;
		}
	}
	return false;
}

// --- Easing ---

float KiteHUDEase::Towards(float Current, float Target, float DeltaSeconds, float HalfLifeSeconds)
{
	if (HalfLifeSeconds <= 0.0f)
	{
		return Target;
	}
	if (DeltaSeconds <= 0.0f)
	{
		return Current;
	}
	// The gap left after DeltaSeconds is 2^(-dt/halflife) of what it was: the same at any step size.
	const float Remaining = FMath::Exp2(-DeltaSeconds / HalfLifeSeconds);
	return Target + (Current - Target) * Remaining;
}

float KiteHUDEase::TowardsAngleDeg(float CurrentDeg, float TargetDeg, float DeltaSeconds, float HalfLifeSeconds)
{
	const float Delta = FRotator::NormalizeAxis(TargetDeg - CurrentDeg);
	const float Eased = Towards(0.0f, Delta, DeltaSeconds, HalfLifeSeconds);
	return FRotator::NormalizeAxis(CurrentDeg + Eased);
}

float KiteHUDEase::OutBack(float T)
{
	const float X = FMath::Clamp(T, 0.0f, 1.0f);
	const float C1 = 1.70158f;
	const float C3 = C1 + 1.0f;
	return 1.0f + C3 * FMath::Pow(X - 1.0f, 3.0f) + C1 * FMath::Pow(X - 1.0f, 2.0f);
}

float KiteHUDEase::PopScale(float AgeSeconds, float PopSeconds)
{
	if (PopSeconds <= 0.0f || AgeSeconds >= PopSeconds)
	{
		return 1.0f;
	}
	return FMath::Lerp(0.6f, 1.0f, OutBack(FMath::Max(AgeSeconds, 0.0f) / PopSeconds));
}

float KiteHUDEase::CalloutAlpha(float AgeSeconds, float LifeSeconds, float FadeSeconds)
{
	if (AgeSeconds < 0.0f || AgeSeconds >= LifeSeconds)
	{
		return 0.0f;
	}
	const float In = FMath::Clamp(AgeSeconds / 0.12f, 0.0f, 1.0f);
	const float Out = FadeSeconds > 0.0f ? FMath::Clamp((LifeSeconds - AgeSeconds) / FadeSeconds, 0.0f, 1.0f) : 1.0f;
	return FMath::Min(In, Out);
}

// --- Power surge ---

float FKiteHUDPowerSurge::Update(float TensionFraction, float DeltaSeconds)
{
	const float F = FMath::Clamp(TensionFraction, 0.0f, 1.0f);
	const float Dt = FMath::Max(DeltaSeconds, 0.0f);
	if (Floor < 0.0f)
	{
		Floor = F;
	}
	// The floor follows a falling tension at once and creeps up after a rising one over about the window,
	// so the gap F - Floor is the rise over roughly the last WindowSeconds.
	Floor = F < Floor ? F : KiteHUDEase::Towards(Floor, F, Dt, WindowSeconds * 0.5f);
	Cooldown = FMath::Max(0.0f, Cooldown - Dt);
	Pulse = DecaySeconds > 0.0f ? FMath::Max(0.0f, Pulse - Dt / DecaySeconds) : 0.0f;
	if (Cooldown <= 0.0f && F - Floor >= RiseThreshold)
	{
		Pulse = 1.0f;
		Cooldown = CooldownSeconds;
		Floor = F;
		++SurgeCount;
	}
	return Pulse;
}

// --- Drawing ---

namespace KiteHUDStylePrivate
{
	/** The triangles of one shape, drawn in one Canvas item. */
	struct FTriBuilder
	{
		TArray<FCanvasUVTri> Tris;

		void Add(const FVector2D& A, const FLinearColor& CA, const FVector2D& B, const FLinearColor& CB, const FVector2D& C, const FLinearColor& CC)
		{
			FCanvasUVTri& T = Tris.AddDefaulted_GetRef();
			T.V0_Pos = A;
			T.V0_Color = CA;
			T.V0_UV = FVector2D::ZeroVector;
			T.V1_Pos = B;
			T.V1_Color = CB;
			T.V1_UV = FVector2D::ZeroVector;
			T.V2_Pos = C;
			T.V2_Color = CC;
			T.V2_UV = FVector2D::ZeroVector;
		}

		/** A quad A-B-C-D (in order round it), each corner its own colour. */
		void Quad(const FVector2D& A, const FLinearColor& CA, const FVector2D& B, const FLinearColor& CB, const FVector2D& C, const FLinearColor& CC, const FVector2D& D, const FLinearColor& CD)
		{
			Add(A, CA, B, CB, C, CC);
			Add(A, CA, C, CC, D, CD);
		}

		void Draw(UCanvas* Canvas) const
		{
			const FTexture* White = (Canvas && Canvas->DefaultTexture) ? Canvas->DefaultTexture->GetResource() : nullptr;
			if (!Canvas || Tris.Num() == 0 || !White)
			{
				return;
			}
			FCanvasTriangleItem Item(Tris, White);
			Item.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Item);
		}
	};

	FLinearColor Clear(const FLinearColor& Color)
	{
		return FLinearColor(Color.R, Color.G, Color.B, 0.0f);
	}

	int32 SegmentsFor(float SweepDeg, float Radius)
	{
		// About one segment per 4 degrees, more on a big radius so the edge stays round.
		const float PerDeg = FMath::Clamp(Radius / 60.0f, 0.25f, 1.0f) * 0.25f;
		return FMath::Clamp(FMath::CeilToInt(FMath::Abs(SweepDeg) * PerDeg) + 2, 4, 160);
	}

	/** Fans a convex outline from its centroid and feathers its edge outwards. */
	void FillConvex(FTriBuilder& B, TConstArrayView<FVector2D> P, const FVector2D& Centre, const FLinearColor& CentreColor, const FLinearColor& EdgeColor, float Feather)
	{
		const int32 N = P.Num();
		if (N < 3)
		{
			return;
		}
		for (int32 I = 0; I < N; ++I)
		{
			B.Add(Centre, CentreColor, P[I], EdgeColor, P[(I + 1) % N], EdgeColor);
		}
		if (Feather <= 0.0f)
		{
			return;
		}
		// Each vertex moves out along the average of its two edge normals.
		TArray<FVector2D> Out;
		Out.SetNum(N);
		for (int32 I = 0; I < N; ++I)
		{
			const FVector2D Prev = P[(I + N - 1) % N];
			const FVector2D Next = P[(I + 1) % N];
			FVector2D Normal = ((P[I] - Prev).GetSafeNormal() + (Next - P[I]).GetSafeNormal());
			Normal = FVector2D(Normal.Y, -Normal.X).GetSafeNormal();
			// Outward is away from the centre.
			if (FVector2D::DotProduct(Normal, P[I] - Centre) < 0.0f)
			{
				Normal = -Normal;
			}
			Out[I] = P[I] + Normal * Feather;
		}
		const FLinearColor Edge0 = Clear(EdgeColor);
		for (int32 I = 0; I < N; ++I)
		{
			const int32 J = (I + 1) % N;
			B.Quad(P[I], EdgeColor, P[J], EdgeColor, Out[J], Edge0, Out[I], Edge0);
		}
	}

	TArray<FVector2D> RoundedRectOutline(const FBox2D& Box, float Radius)
	{
		const FVector2D Size = Box.GetSize();
		const float R = FMath::Clamp(Radius, 0.0f, FMath::Min(Size.X, Size.Y) * 0.5f);
		TArray<FVector2D> P;
		const int32 PerCorner = R > 6.0f ? 6 : 3;
		const FVector2D Corners[4] = {
			FVector2D(Box.Max.X - R, Box.Min.Y + R), // top right
			FVector2D(Box.Max.X - R, Box.Max.Y - R), // bottom right
			FVector2D(Box.Min.X + R, Box.Max.Y - R), // bottom left
			FVector2D(Box.Min.X + R, Box.Min.Y + R), // top left
		};
		for (int32 C = 0; C < 4; ++C)
		{
			for (int32 I = 0; I <= PerCorner; ++I)
			{
				P.Add(KiteHUDDraw::OnDial(Corners[C], R, 90.0f * C + 90.0f * I / PerCorner));
			}
		}
		return P;
	}

	FSlateFontInfo HUDFont(float SizePx, EKiteHUDFont Font)
	{
		const UFont* Roboto = GEngine ? GEngine->GetMediumFont() : nullptr;
		// Slate sizes are points at 96 dpi: 0.75 pt per pixel.
		const int32 Points = FMath::Max(1, FMath::RoundToInt(SizePx * 0.75f));
		return FSlateFontInfo(Roboto, Points, Font == EKiteHUDFont::Bold ? FName(TEXT("Bold")) : FName(TEXT("Regular")));
	}
}

FVector2D KiteHUDDraw::OnDial(const FVector2D& Centre, float Radius, float AngleDeg)
{
	using namespace KiteHUDStylePrivate;
	const float Rad = FMath::DegreesToRadians(AngleDeg);
	return Centre + FVector2D(FMath::Sin(Rad), -FMath::Cos(Rad)) * Radius;
}

void KiteHUDDraw::ConvexPolygon(UCanvas* Canvas, TConstArrayView<FVector2D> Points, const FLinearColor& Color, float Feather)
{
	using namespace KiteHUDStylePrivate;
	if (Points.Num() < 3)
	{
		return;
	}
	FVector2D Centre = FVector2D::ZeroVector;
	for (const FVector2D& P : Points)
	{
		Centre += P;
	}
	Centre /= Points.Num();
	FTriBuilder B;
	FillConvex(B, Points, Centre, Color, Color, Feather);
	B.Draw(Canvas);
}

void KiteHUDDraw::RoundedRect(UCanvas* Canvas, const FBox2D& Box, float Radius, const FLinearColor& Color, float Feather)
{
	using namespace KiteHUDStylePrivate;
	if (Box.GetSize().X <= 0.0f || Box.GetSize().Y <= 0.0f)
	{
		return;
	}
	const TArray<FVector2D> P = RoundedRectOutline(Box, Radius);
	FTriBuilder B;
	FillConvex(B, P, Box.GetCenter(), Color, Color, Feather);
	B.Draw(Canvas);
}

void KiteHUDDraw::Panel(UCanvas* Canvas, const FBox2D& Box, float Scale, const FLinearColor& Fill, const FLinearColor& Accent)
{
	using namespace KiteHUDStylePrivate;
	const float Radius = 12.0f * Scale;
	RoundedRect(Canvas, Box, Radius, Fill, 1.5f);
	// A hairline of light along the top edge reads as glass rather than a hole in the picture.
	Line(Canvas, FVector2D(Box.Min.X + Radius, Box.Min.Y + 0.75f), FVector2D(Box.Max.X - Radius, Box.Min.Y + 0.75f), 1.0f, FLinearColor(1.0f, 1.0f, 1.0f, 0.10f * FMath::Clamp(Fill.A / 0.4f, 0.0f, 1.0f)), false, 0.75f);
	if (Accent.A > 0.0f)
	{
		const float Inset = 0.45f * Radius;
		RoundedRect(Canvas, FBox2D(FVector2D(Box.Min.X + 5.0f * Scale, Box.Min.Y + Inset), FVector2D(Box.Min.X + 9.0f * Scale, Box.Max.Y - Inset)), 2.0f * Scale, Accent, 1.0f);
	}
}

void KiteHUDDraw::Circle(UCanvas* Canvas, const FVector2D& Centre, float Radius, const FLinearColor& Color, float Feather)
{
	using namespace KiteHUDStylePrivate;
	Pie(Canvas, Centre, Radius, 0.0f, 360.0f, Color, Color, Feather);
}

namespace KiteHUDStylePrivate
{
	/** A pie slice into B; bFeatherEdges feathers its straight edges too (off for a cap that abuts a stroke). */
	void PieInto(FTriBuilder& B, const FVector2D& Centre, float Radius, float StartDeg, float EndDeg, const FLinearColor& InnerColor, const FLinearColor& OuterColor, float Feather, bool bFeatherEdges)
	{
		if (Radius <= 0.0f)
		{
			return;
		}
		const float Sweep = EndDeg - StartDeg;
		const int32 N = SegmentsFor(Sweep, Radius);
		const bool bFull = FMath::Abs(Sweep) >= 359.9f;
		const FLinearColor Outer0 = Clear(OuterColor);
		for (int32 I = 0; I < N; ++I)
		{
			const float A0 = StartDeg + Sweep * I / N;
			const float A1 = StartDeg + Sweep * (I + 1) / N;
			const FVector2D P0 = KiteHUDDraw::OnDial(Centre, Radius, A0);
			const FVector2D P1 = KiteHUDDraw::OnDial(Centre, Radius, A1);
			B.Add(Centre, InnerColor, P0, OuterColor, P1, OuterColor);
			if (Feather > 0.0f)
			{
				B.Quad(P0, OuterColor, P1, OuterColor, KiteHUDDraw::OnDial(Centre, Radius + Feather, A1), Outer0, KiteHUDDraw::OnDial(Centre, Radius + Feather, A0), Outer0);
			}
		}
		if (!bFull && bFeatherEdges && Feather > 0.0f)
		{
			// The two straight edges of a slice, feathered away from its middle.
			const FVector2D Middle = KiteHUDDraw::OnDial(FVector2D::ZeroVector, 1.0f, StartDeg + Sweep * 0.5f);
			for (const float A : { StartDeg, EndDeg })
			{
				const FVector2D Rim = KiteHUDDraw::OnDial(Centre, Radius, A);
				const FVector2D Dir = (Rim - Centre).GetSafeNormal();
				FVector2D Normal(Dir.Y, -Dir.X);
				if (FVector2D::DotProduct(Normal, Middle) > 0.0f)
				{
					Normal = -Normal;
				}
				B.Quad(Centre, InnerColor, Rim, OuterColor, Rim + Normal * Feather, Outer0, Centre + Normal * Feather, Clear(InnerColor));
			}
		}
	}

	/** The dial angle (0 up, clockwise) of a screen direction. */
	float DialAngleOf(const FVector2D& Dir)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(Dir.X, -Dir.Y));
	}
}

void KiteHUDDraw::Pie(UCanvas* Canvas, const FVector2D& Centre, float Radius, float StartDeg, float EndDeg, const FLinearColor& InnerColor, const FLinearColor& OuterColor, float Feather)
{
	using namespace KiteHUDStylePrivate;
	FTriBuilder B;
	PieInto(B, Centre, Radius, StartDeg, EndDeg, InnerColor, OuterColor, Feather, true);
	B.Draw(Canvas);
}

void KiteHUDDraw::Arc(UCanvas* Canvas, const FVector2D& Centre, float Radius, float Thickness, float StartDeg, float EndDeg, const FLinearColor& StartColor, const FLinearColor& EndColor, bool bRoundCaps, float Feather)
{
	using namespace KiteHUDStylePrivate;
	const float Sweep = EndDeg - StartDeg;
	if (Thickness <= 0.0f || FMath::IsNearlyZero(Sweep))
	{
		return;
	}
	const float Half = Thickness * 0.5f;
	const float R0 = FMath::Max(Radius - Half, 0.0f);
	const float R1 = Radius + Half;
	const int32 N = SegmentsFor(Sweep, Radius);
	FTriBuilder B;
	for (int32 I = 0; I < N; ++I)
	{
		const float T0 = static_cast<float>(I) / N;
		const float T1 = static_cast<float>(I + 1) / N;
		const float A0 = StartDeg + Sweep * T0;
		const float A1 = StartDeg + Sweep * T1;
		const FLinearColor C0 = FMath::Lerp(StartColor, EndColor, T0);
		const FLinearColor C1 = FMath::Lerp(StartColor, EndColor, T1);
		B.Quad(OnDial(Centre, R0, A0), C0, OnDial(Centre, R1, A0), C0, OnDial(Centre, R1, A1), C1, OnDial(Centre, R0, A1), C1);
		if (Feather > 0.0f)
		{
			B.Quad(OnDial(Centre, R1, A0), C0, OnDial(Centre, R1 + Feather, A0), Clear(C0), OnDial(Centre, R1 + Feather, A1), Clear(C1), OnDial(Centre, R1, A1), C1);
			B.Quad(OnDial(Centre, FMath::Max(R0 - Feather, 0.0f), A0), Clear(C0), OnDial(Centre, R0, A0), C0, OnDial(Centre, R0, A1), C1, OnDial(Centre, FMath::Max(R0 - Feather, 0.0f), A1), Clear(C1));
		}
	}
	if (bRoundCaps)
	{
		// Half discs on the ends, facing away from the stroke, so a see-through stroke does not double up.
		const float Dir = Sweep > 0.0f ? 1.0f : -1.0f;
		const FVector2D StartPoint = OnDial(Centre, Radius, StartDeg);
		const FVector2D EndPoint = OnDial(Centre, Radius, EndDeg);
		const float StartFacing = DialAngleOf(OnDial(FVector2D::ZeroVector, 1.0f, StartDeg - 90.0f * Dir));
		const float EndFacing = DialAngleOf(OnDial(FVector2D::ZeroVector, 1.0f, EndDeg + 90.0f * Dir));
		PieInto(B, StartPoint, Half, StartFacing - 90.0f, StartFacing + 90.0f, StartColor, StartColor, Feather, false);
		PieInto(B, EndPoint, Half, EndFacing - 90.0f, EndFacing + 90.0f, EndColor, EndColor, Feather, false);
	}
	B.Draw(Canvas);
}

void KiteHUDDraw::Line(UCanvas* Canvas, const FVector2D& A, const FVector2D& B, float Thickness, const FLinearColor& Color, bool bRoundCaps, float Feather)
{
	using namespace KiteHUDStylePrivate;
	const FVector2D Dir = (B - A).GetSafeNormal();
	if (Dir.IsNearlyZero() || Thickness <= 0.0f)
	{
		return;
	}
	const FVector2D N(-Dir.Y, Dir.X);
	const float Half = Thickness * 0.5f;
	FTriBuilder T;
	T.Quad(A + N * Half, Color, B + N * Half, Color, B - N * Half, Color, A - N * Half, Color);
	if (Feather > 0.0f)
	{
		const FLinearColor C0 = Clear(Color);
		T.Quad(A + N * Half, Color, B + N * Half, Color, B + N * (Half + Feather), C0, A + N * (Half + Feather), C0);
		T.Quad(A - N * Half, Color, B - N * Half, Color, B - N * (Half + Feather), C0, A - N * (Half + Feather), C0);
	}
	if (bRoundCaps)
	{
		const float Facing = DialAngleOf(Dir);
		PieInto(T, B, Half, Facing - 90.0f, Facing + 90.0f, Color, Color, Feather, false);
		PieInto(T, A, Half, Facing + 90.0f, Facing + 270.0f, Color, Color, Feather, false);
	}
	T.Draw(Canvas);
}

FVector2D KiteHUDDraw::TextSize(const FString& Text, float SizePx, EKiteHUDFont Font)
{
	using namespace KiteHUDStylePrivate;
	if (Text.IsEmpty())
	{
		return FVector2D::ZeroVector;
	}
	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer() && GEngine && GEngine->GetMediumFont())
	{
		return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, HUDFont(SizePx, Font), 1.0f);
	}
	// No Slate (a -nullrhi test): Roboto's average advance and line height.
	return FVector2D(0.55f * SizePx * Text.Len(), 1.2f * SizePx);
}

FVector2D KiteHUDDraw::Text(UCanvas* Canvas, const FString& Text, const FVector2D& Position, float SizePx, EKiteHUDFont Font, const FLinearColor& Color, EKiteHUDAlign Align, bool bShadow)
{
	using namespace KiteHUDStylePrivate;
	const FVector2D Size = TextSize(Text, SizePx, Font);
	if (!Canvas || Text.IsEmpty() || Color.A <= 0.0f || !GEngine || !GEngine->GetMediumFont())
	{
		return Size;
	}
	FVector2D TopLeft = Position;
	if (Align == EKiteHUDAlign::Centre)
	{
		TopLeft.X -= Size.X * 0.5f;
	}
	else if (Align == EKiteHUDAlign::Right)
	{
		TopLeft.X -= Size.X;
	}
	// Whole pixels keep the glyphs sharp.
	TopLeft = FVector2D(FMath::RoundToFloat(TopLeft.X), FMath::RoundToFloat(TopLeft.Y));
	FCanvasTextItem Item(TopLeft, FText::FromString(Text), HUDFont(SizePx, Font), Color);
	Item.BlendMode = SE_BLEND_Translucent;
	if (bShadow)
	{
		const float Offset = FMath::Max(1.0f, SizePx / 18.0f);
		Item.EnableShadow(FLinearColor(0.0f, 0.02f, 0.05f, 0.55f * Color.A), FVector2D(Offset, Offset));
	}
	Canvas->DrawItem(Item);
	return Size;
}

FBox2D KiteHUDDraw::Chip(UCanvas* Canvas, const FString& Label, float CentreX, float Top, float SizePx, const FLinearColor& Ink, const FLinearColor& Fill, float Scale)
{
	using namespace KiteHUDStylePrivate;
	const FVector2D Size = TextSize(Label, SizePx, EKiteHUDFont::Bold);
	const float PadX = 0.65f * SizePx;
	const float PadY = 0.18f * SizePx;
	const FBox2D Box(FVector2D(CentreX - Size.X * 0.5f - PadX, Top), FVector2D(CentreX + Size.X * 0.5f + PadX, Top + Size.Y + 2.0f * PadY));
	RoundedRect(Canvas, Box, Box.GetSize().Y * 0.5f, Fill, 1.0f);
	Text(Canvas, Label, FVector2D(CentreX, Top + PadY), SizePx, EKiteHUDFont::Bold, Ink, EKiteHUDAlign::Centre, false);
	return Box;
}

void KiteHUDDraw::PillButton(UCanvas* Canvas, const FBox2D& InBox, const FString& Label, float SizePx, bool bPrimary, bool bDown, float Scale)
{
	const FBox2D Box = bDown ? InBox.ExpandBy(-0.04 * InBox.GetSize().Y) : InBox;
	const float Radius = static_cast<float>(Box.GetSize().Y) * 0.5f;
	if (!bPrimary)
	{
		RoundedRect(Canvas, Box.ExpandBy(1.5 * Scale), Radius + 1.5f * Scale, FLinearColor(1.0f, 1.0f, 1.0f, 0.28f));
		RoundedRect(Canvas, Box, Radius, FLinearColor(0.02f, 0.06f, 0.11f, 0.9f));
	}
	const FLinearColor Fill = bPrimary
		? (bDown ? FLinearColor(0.85f, 0.68f, 0.18f, 1.0f) : KiteHUDPalette::Gold)
		: (bDown ? FLinearColor(1.0f, 1.0f, 1.0f, 0.34f) : FLinearColor(1.0f, 1.0f, 1.0f, 0.16f));
	RoundedRect(Canvas, Box, Radius, Fill);
	const FVector2D Size = TextSize(Label, SizePx, EKiteHUDFont::Bold);
	const FVector2D C = Box.GetCenter();
	Text(Canvas, Label, FVector2D(C.X, C.Y - 0.5 * Size.Y), SizePx, EKiteHUDFont::Bold,
		bPrimary ? FLinearColor(0.06f, 0.05f, 0.02f, 1.0f) : KiteHUDPalette::Ink, EKiteHUDAlign::Centre, !bPrimary);
}
