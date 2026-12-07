#include "Career/CareerHUD.h"

#include "BoardMovementComponent.h"
#include "Career/CareerCards.h"
#include "Career/CareerCatalog.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Texture.h"
#include "Career/CareerRules.h"
#include "Career/CareerSubsystem.h"
#include "Career/CareerTracker.h"
#include "KiteRiderPawn.h"
#include "KiteSurfUnits.h"
#include "Tricks/SessionScoring.h"
#include "UI/KiteSurfHUDStyle.h"
#include "UI/KiteSurfJumpGuide.h"

namespace CareerHUDPrivate
{
	/** A goal counted in whole steps at landings or loops: its progress is worth a line when it moves. */
	bool Counts(const FCareerGoal& Goal, float Target)
	{
		if (Target < 1.5f)
		{
			return false;
		}
		switch (Goal.Type)
		{
		case ECareerGoalType::Objective:
			return CareerGoals::IsJumpDriven(Goal);
		case ECareerGoalType::JumpCount:
		case ECareerGoalType::DistinctTricks:
		case ECareerGoalType::DistinctGrabs:
		case ECareerGoalType::LineLength:
		case ECareerGoalType::WaterLoops:
		case ECareerGoalType::AirLoops:
		case ECareerGoalType::CourseMarks:
		case ECareerGoalType::JumpOvers:
			return true;
		default:
			return false;
		}
	}

	FLinearColor TierInk(ECareerTier Tier)
	{
		switch (Tier)
		{
		case ECareerTier::Solid: return KiteHUDPalette::Accent;
		case ECareerTier::Sick:  return KiteHUDPalette::Gold;
		default:                 return KiteHUDPalette::Ink;
		}
	}

	/** The dark of a pill or a hollow pip over the glass. */
	const FLinearColor Hollow(0.02f, 0.06f, 0.11f, 0.9f);

	/** The pips' centres in one row from Left, a wider gap between tiers; returns the row's width. */
	float LayPips(const TArray<FCareerPip>& Pips, float Left, float CentreY, float Radius, float Step, float TierGap, TArray<FVector2D>* Out)
	{
		float X = Left + Radius;
		for (int32 I = 0; I < Pips.Num(); ++I)
		{
			if (I > 0)
			{
				X += Step + (Pips[I].Tier != Pips[I - 1].Tier ? TierGap : 0.0f);
			}
			if (Out)
			{
				Out->Add(FVector2D(X, CentreY));
			}
		}
		return Pips.Num() > 0 ? X + Radius - Left : 0.0f;
	}

	void DrawPip(UCanvas* Canvas, const FVector2D& Centre, float Radius, const FCareerPip& Pip, float Scale)
	{
		const FLinearColor Ink = TierInk(Pip.Tier);
		if (Pip.bFilled)
		{
			KiteHUDDraw::Circle(Canvas, Centre, Radius, Ink);
		}
		else
		{
			KiteHUDDraw::Circle(Canvas, Centre, Radius, KiteHUDPalette::Fade(Ink, 0.55f));
			KiteHUDDraw::Circle(Canvas, Centre, FMath::Max(Radius - 1.6f * Scale, 0.5f), Hollow);
		}
	}

	/** A line of the card: its text at a size that fits MaxWidth. */
	struct FCardLine
	{
		FString Text;
		float Size = 0.0f;
		EKiteHUDFont Font = EKiteHUDFont::Regular;
		FLinearColor Ink = FLinearColor::White;
		FVector2D Extent = FVector2D::ZeroVector;
		float Y = 0.0f;
		/** Space under it. */
		float Gap = 0.0f;
		/** 0 the left (or only) column, 1 the right one of a two-column card. */
		int32 Column = 0;
		/** Its column's centre. */
		float X = 0.0f;
	};

	struct FCardPlan
	{
		FCareerCardGeometry Geometry;
		TArray<FCardLine> Lines;
		float CentreX = 0.0f;
		float Scale = 1.0f;
		float LabelSize = 0.0f;
		/** The pips' row on the card. */
		TArray<FVector2D> PipCentres;
		float PipRadius = 0.0f;
		/** The rival bar's two labels' top. */
		float RivalLabelY = 0.0f;
		float RivalLabelSize = 0.0f;
	};

	/** The lowest the card may reach: the top of the jump guide's pill, the lowest thing in the bottom-centre stack. */
	float CardBottomLimit(const FKiteHUDLayout& L)
	{
		const FVector2D Hint = KiteHUDDraw::TextSize(TEXT("SEND"), L.Type(KiteHUDType::Title), EKiteHUDFont::Bold);
		const FBox2D Guide = KiteJumpGuide::Place(L, KiteJumpGuide::ContentSize(L, Hint));
		return (Guide.bIsValid ? static_cast<float>(Guide.Min.Y) : L.AlertBottomY) - L.Px(6.0f);
	}

	/**
	 * BandTop..BandBottom: the heights the card is taken to span when asking how wide it may be. bTwoColumns is
	 * the landscape phone's card: the score, best and goals on the left, the jumps, followers, tier, the crew
	 * line and Brock's bar on the right, the pills across the bottom; a line too long for its column wraps to
	 * two rows before it shrinks.
	 */
	bool PlanCard(const FCareerHUDView& View, const FKiteHUDLayout& L, float MinButtonHeight, float TextScale, float BandTop, float BandBottom, bool bTwoColumns, FCardPlan& Plan)
	{
		if (!View.bCard)
		{
			return false;
		}
		const float ScreenW = static_cast<float>(L.Screen.X);
		const float ScreenH = static_cast<float>(L.Screen.Y);
		const float S = L.Scale * TextScale;
		Plan.Scale = L.Scale;
		const float Pad = L.Px(22.0f);

		// The band the touch controls leave free over the middle of the screen: the card is never wider.
		const FVector2D Band = L.CentreBand(BandTop, BandBottom);
		const float BandW = FMath::Max(static_cast<float>(Band.Y - Band.X), L.Px(240.0f));
		const float MaxInner = FMath::Max(BandW - 2.0f * Pad, 1.0f);
		const float ColumnGap = bTwoColumns ? L.Px(28.0f) : 0.0f;
		const float ColumnMax = bTwoColumns ? FMath::Max(0.5f * (MaxInner - ColumnGap), 1.0f) : MaxInner;

		// The pills, in one row, squeezed when the band is narrow.
		const float ButtonH = FMath::Max(MinButtonHeight, L.Px(46.0f));
		Plan.LabelSize = FMath::RoundToFloat(FMath::Clamp(ButtonH * 0.34f, L.Type(KiteHUDType::Caption), L.Type(KiteHUDType::Body)));
		const float ButtonGap = 0.22f * ButtonH;
		TArray<float> ButtonW;
		float RowW = 0.0f;
		for (const FCareerCardButton& B : View.CardButtons)
		{
			const float W = FMath::Max(static_cast<float>(KiteHUDDraw::TextSize(B.Label, Plan.LabelSize, EKiteHUDFont::Bold).X) + 1.2f * ButtonH, 2.2f * ButtonH);
			ButtonW.Add(W);
			RowW += W + (ButtonW.Num() > 1 ? ButtonGap : 0.0f);
		}
		const float Squeeze = RowW > MaxInner ? MaxInner / RowW : 1.0f;

		Plan.Lines.Reset();
		int32 Column = 0;
		auto AddRow = [&](const FString& Text, float Size, EKiteHUDFont Font, const FLinearColor& Ink, float DesignGap)
		{
			FCardLine& Line = Plan.Lines.AddDefaulted_GetRef();
			Line.Text = Text;
			Line.Font = Font;
			Line.Ink = Ink;
			Line.Column = Column;
			Line.Size = Size;
			Line.Extent = KiteHUDDraw::TextSize(Text, Line.Size, Font);
			if (Line.Extent.X > ColumnMax)
			{
				Line.Size = FMath::Max(FMath::FloorToFloat(Line.Size * ColumnMax / static_cast<float>(Line.Extent.X)), 6.0f);
				Line.Extent = KiteHUDDraw::TextSize(Text, Line.Size, Font);
			}
			Line.Gap = DesignGap * S;
		};
		auto Add = [&](const FString& Text, float DesignSize, EKiteHUDFont Font, const FLinearColor& Ink, float DesignGap)
		{
			if (Text.IsEmpty())
			{
				return;
			}
			const float Size = FMath::Max(FMath::RoundToFloat(L.TypeDesign(DesignSize) * S), 6.0f);
			if (bTwoColumns && KiteHUDDraw::TextSize(Text, Size, Font).X > ColumnMax)
			{
				// Up to three rows at the size rather than one shrunk; the rows close up, the gap goes under the last.
				const TArray<FString> Rows = CareerHUD::WrapText(Text, Size * (Font == EKiteHUDFont::Bold ? 1.06f : 1.0f), ColumnMax, 3);
				for (int32 R = 0; R < Rows.Num(); ++R)
				{
					AddRow(Rows[R], Size, Font, Ink, R + 1 == Rows.Num() ? DesignGap : 0.0f);
				}
				return;
			}
			AddRow(Text, Size, Font, Ink, DesignGap);
		};
		using namespace KiteHUDPalette;
		Add(View.CardCaption, KiteHUDType::Caption, EKiteHUDFont::Bold, InkDim, 4.0f);
		Add(View.CardScore, 40.0f, EKiteHUDFont::Bold, Ink, 0.0f);
		Add(View.CardBest, KiteHUDType::Caption, EKiteHUDFont::Bold, View.bNewBest ? Gold : InkDim, 8.0f);
		auto AddJumps = [&]()
		{
			for (int32 I = 0; I < View.CardJumps.Num(); ++I)
			{
				Add(View.CardJumps[I], KiteHUDType::Caption, EKiteHUDFont::Regular, InkDim, I + 1 == View.CardJumps.Num() ? 10.0f : 2.0f);
			}
		};
		if (!bTwoColumns)
		{
			AddJumps();
		}
		const int32 GoalLine = Plan.Lines.Num();
		Add(View.CardGoalCount, KiteHUDType::Caption, EKiteHUDFont::Bold, Ink, 2.0f);
		Add(View.CardGoals, KiteHUDType::Caption, EKiteHUDFont::Regular, Good, 2.0f);
		if (Plan.Lines.Num() > GoalLine)
		{
			Plan.Lines.Last().Gap = 10.0f * S;
		}
		if (bTwoColumns)
		{
			Column = 1;
			AddJumps();
		}
		Add(View.CardFollowers, KiteHUDType::Body, EKiteHUDFont::Bold, Ink, 2.0f);
		Add(View.CardTier, KiteHUDType::Caption, EKiteHUDFont::Bold, Gold, 2.0f);
		// The character line (CR5): who, then what, wrapped to two rows (three in a column) rather than shrunk.
		if (!View.CardCharacterLine.IsEmpty())
		{
			if (bTwoColumns)
			{
				// Under the shorter column (Brock's bar goes under the right one), so the card stays low.
				float Heights[2] = { 0.0f, View.bRival ? (1.2f * L.TypeDesign(KiteHUDType::Caption) + 19.0f) * S : 0.0f };
				for (const FCardLine& Line : Plan.Lines)
				{
					Heights[Line.Column] += static_cast<float>(Line.Extent.Y) + Line.Gap;
				}
				Column = Heights[0] <= Heights[1] ? 0 : 1;
			}
			if (Plan.Lines.Num() > 0 && Plan.Lines.Last().Column == Column)
			{
				Plan.Lines.Last().Gap = 8.0f * S;
			}
			Add(View.CardCharacterName, KiteHUDType::Caption, EKiteHUDFont::Bold, Accent, 1.0f);
			const float LineSize = FMath::Max(FMath::RoundToFloat(L.TypeDesign(KiteHUDType::Caption) * S), 6.0f);
			for (const FString& Row : CareerHUD::WrapText(View.CardCharacterLine, LineSize, ColumnMax, bTwoColumns ? 3 : 2))
			{
				AddRow(Row, LineSize, EKiteHUDFont::Regular, Ink, 1.0f);
			}
		}

		// Per column (one column: all in [0]); the last line's gap is kept as space above what follows.
		float ColumnW[2] = { 0.0f, 0.0f };
		float ColumnH[2] = { 0.0f, 0.0f };
		for (const FCardLine& Line : Plan.Lines)
		{
			ColumnW[Line.Column] = FMath::Max(ColumnW[Line.Column], static_cast<float>(Line.Extent.X));
			ColumnH[Line.Column] += static_cast<float>(Line.Extent.Y) + Line.Gap;
		}
		float TextW = ColumnW[0];
		float& RightW = bTwoColumns ? ColumnW[1] : ColumnW[0];
		// The pips sit beside "GOALS 2 / 4", on its line.
		Plan.PipRadius = 5.0f * S;
		const float PipStep = 15.0f * S;
		const float PipTierGap = 7.0f * S;
		const float PipsW = LayPips(View.Pips, 0.0f, 0.0f, Plan.PipRadius, PipStep, PipTierGap, nullptr);
		const float PipsGap = PipsW > 0.0f ? 10.0f * S : 0.0f;
		if (Plan.Lines.IsValidIndex(GoalLine) && !View.CardGoalCount.IsEmpty())
		{
			TextW = FMath::Max(TextW, static_cast<float>(Plan.Lines[GoalLine].Extent.X) + PipsGap + PipsW);
			ColumnW[0] = FMath::Max(ColumnW[0], TextW);
		}
		// The rival bar: two labels over a track.
		Plan.RivalLabelSize = FMath::Max(FMath::RoundToFloat(L.TypeDesign(KiteHUDType::Caption) * S), 6.0f);
		const float RivalLabelH = View.bRival ? static_cast<float>(KiteHUDDraw::TextSize(View.RivalBrock, Plan.RivalLabelSize, EKiteHUDFont::Bold).Y) : 0.0f;
		const float RivalBarH = 7.0f * S;
		const float RivalH = View.bRival ? 8.0f * S + RivalLabelH + 4.0f * S + RivalBarH : 0.0f;
		if (View.bRival)
		{
			const float LabelsW = static_cast<float>(KiteHUDDraw::TextSize(View.RivalYou, Plan.RivalLabelSize, EKiteHUDFont::Bold).X
				+ KiteHUDDraw::TextSize(View.RivalBrock, Plan.RivalLabelSize, EKiteHUDFont::Bold).X) + 24.0f * S;
			RightW = FMath::Max(RightW, LabelsW);
		}

		const float TextH = bTwoColumns ? FMath::Max(ColumnH[0], ColumnH[1] + RivalH) : ColumnH[0] + RivalH;
		const float ButtonsTop = TextH + 14.0f * S;
		const float WantW = bTwoColumns ? 2.0f * FMath::Max(ColumnW[0], ColumnW[1]) + ColumnGap : ColumnW[0];
		const float InnerW = FMath::Min(FMath::Max3(WantW, RowW * Squeeze, L.Px(300.0f)), MaxInner);
		const float ColumnWidth = bTwoColumns ? 0.5f * (InnerW - ColumnGap) : InnerW;
		const float CardW = InnerW + 2.0f * Pad;
		const float CardH = ButtonsTop + ButtonH + 2.0f * Pad;

		// In the middle of the screen, a little above centre, inside the safe area and above the bottom-centre
		// stack's first line (the jump guide's place: a notice or a kite alert still shows under the card).
		const float Bottom = CardBottomLimit(L);
		float CardTop = FMath::Max(FMath::Min(0.46f * ScreenH - 0.5f * CardH, Bottom - CardH), static_cast<float>(L.Safe.Min.Y));
		if (bTwoColumns)
		{
			// The landscape phone: raised, as little as it takes, to the widest band above the controls (the
			// KITE stick's thumb zone reaches up the right side).
			const float High = static_cast<float>(L.Safe.Min.Y);
			auto Width = [&](float Top) { const FVector2D B = L.CentreBand(Top, Top + CardH); return static_cast<float>(B.Y - B.X); };
			const float Widest = Width(High);
			for (float Top = CardTop; Top > High && Width(Top) < Widest - 0.5f; )
			{
				Top = FMath::Max(Top - L.Px(8.0f), High);
				CardTop = Top;
			}
		}
		const FVector2D CardBand = L.CentreBand(CardTop, CardTop + CardH);
		const float CardBandW = FMath::Max(static_cast<float>(CardBand.Y - CardBand.X), CardW);
		const float CardX = FMath::Clamp(ScreenW * 0.5f - CardW * 0.5f, static_cast<float>(CardBand.X), static_cast<float>(CardBand.X) + CardBandW - CardW);
		Plan.CentreX = CardX + 0.5f * CardW;
		Plan.Geometry.Card = FBox2D(FVector2D(CardX, CardTop), FVector2D(CardX + CardW, CardTop + CardH));
		Plan.Geometry.SmallestText = View.bRival ? Plan.RivalLabelSize : 0.0f;
		for (const FCardLine& Line : Plan.Lines)
		{
			Plan.Geometry.SmallestText = Plan.Geometry.SmallestText > 0.0f ? FMath::Min(Plan.Geometry.SmallestText, Line.Size) : Line.Size;
		}

		const float ColumnX[2] = { bTwoColumns ? CardX + Pad + 0.5f * ColumnWidth : Plan.CentreX, CardX + Pad + InnerW - 0.5f * ColumnWidth };
		float ColumnY[2] = { CardTop + Pad, CardTop + Pad };
		Plan.PipCentres.Reset();
		Plan.Geometry.TextBoxes.Reset();
		for (int32 I = 0; I < Plan.Lines.Num(); ++I)
		{
			FCardLine& Line = Plan.Lines[I];
			float& Y = ColumnY[Line.Column];
			Line.Y = Y;
			Line.X = ColumnX[Line.Column];
			float Left = Line.X - 0.5f * static_cast<float>(Line.Extent.X);
			if (I == GoalLine && !View.CardGoalCount.IsEmpty() && PipsW > 0.0f)
			{
				// "GOALS 2 / 4" and the pips share the line, centred together.
				const float W = static_cast<float>(Line.Extent.X) + PipsGap + PipsW;
				Left = Line.X - 0.5f * W;
				LayPips(View.Pips, Line.X - 0.5f * W + static_cast<float>(Line.Extent.X) + PipsGap, Y + 0.5f * static_cast<float>(Line.Extent.Y), Plan.PipRadius, PipStep, PipTierGap, &Plan.PipCentres);
			}
			Plan.Geometry.TextBoxes.Add(FBox2D(FVector2D(Left, Y), FVector2D(Left + Line.Extent.X, Y + Line.Extent.Y)));
			Y += static_cast<float>(Line.Extent.Y) + Line.Gap;
		}
		Plan.Geometry.RivalBar = FBox2D(ForceInit);
		if (View.bRival)
		{
			const int32 RivalColumn = bTwoColumns ? 1 : 0;
			Plan.RivalLabelY = ColumnY[RivalColumn] + 8.0f * S;
			const float BarTop = Plan.RivalLabelY + RivalLabelH + 4.0f * S;
			const float BarX = ColumnX[RivalColumn];
			Plan.Geometry.RivalBar = FBox2D(FVector2D(BarX - 0.5f * ColumnWidth, BarTop), FVector2D(BarX + 0.5f * ColumnWidth, BarTop + RivalBarH));
		}
		Plan.Geometry.bTwoColumns = bTwoColumns;
		Plan.Geometry.Buttons.Reset();
		float X = Plan.CentreX - 0.5f * RowW * Squeeze;
		const float RowY = CardTop + Pad + ButtonsTop;
		for (const float W : ButtonW)
		{
			Plan.Geometry.Buttons.Add(FBox2D(FVector2D(X, RowY), FVector2D(X + W * Squeeze, RowY + ButtonH)));
			X += (W + ButtonGap) * Squeeze;
		}
		return true;
	}

	/**
	 * The plan at the text scale that fits the screen's height (the pills keep their height), no wider than
	 * the band the touch controls leave free over the heights it ends up spanning.
	 */
	bool PlanCardToFitColumns(const FCareerHUDView& View, const FKiteHUDLayout& L, float MinButtonHeight, bool bTwoColumns, FCardPlan& Plan)
	{
		const float ScreenH = static_cast<float>(L.Screen.Y);
		float TextScale = 1.0f;
		// Two columns are planned for the heights they end up on (raised clear of the controls), one column for
		// the middle of the screen and whatever more it grows to.
		float BandTop = 0.3f * ScreenH;
		float BandBottom = 0.7f * ScreenH;
		float Room = CardBottomLimit(L) - static_cast<float>(L.Safe.Min.Y);
		if (bTwoColumns)
		{
			// From the safe area's top down as far as the band stays nearly as wide as it is there: the card fits
			// its height to that rather than narrowing between the controls (the KITE stick's zone on the right).
			auto Width = [&](float Top, float Bottom) { const FVector2D B = L.CentreBand(Top, Bottom); return static_cast<float>(B.Y - B.X); };
			BandTop = static_cast<float>(L.Safe.Min.Y);
			const float Step = L.Px(8.0f);
			const float Widest = Width(BandTop, BandTop + Step);
			BandBottom = BandTop + Step;
			while (BandBottom + Step <= BandTop + Room && Width(BandTop, BandBottom + Step) >= 0.85f * Widest)
			{
				BandBottom += Step;
			}
			Room = FMath::Min(Room, BandBottom - BandTop);
		}
		for (int32 Pass = 0; Pass < 6; ++Pass)
		{
			if (!PlanCard(View, L, MinButtonHeight, TextScale, BandTop, BandBottom, bTwoColumns, Plan))
			{
				return false;
			}
			const FBox2D& Card = Plan.Geometry.Card;
			const float H = static_cast<float>(Card.GetSize().Y);
			if (H > Room + 0.5f && TextScale > 0.5f)
			{
				TextScale = FMath::Max(TextScale * FMath::Max(Room / H, 0.5f) * 0.97f, 0.5f);
				continue;
			}
			if (bTwoColumns)
			{
				// Planned for its band and placed inside it (PlanCard raises it to the widest place).
				break;
			}
			// Taller than the band it was planned for: the controls beside its top or bottom may be nearer.
			const float Top = FMath::Min(BandTop, static_cast<float>(Card.Min.Y));
			const float Bottom = FMath::Max(BandBottom, static_cast<float>(Card.Max.Y));
			if (Top < BandTop - 0.5f || Bottom > BandBottom + 0.5f)
			{
				BandTop = Top;
				BandBottom = Bottom;
				continue;
			}
			break;
		}
		return true;
	}

	/**
	 * One column, or on a landscape phone (the layout lifts its type, KiteHUDType::PhoneLift) two when that keeps
	 * the text bigger: one column is fitted to the height there by shrinking it below the caption floor.
	 */
	bool PlanCardToFit(const FCareerHUDView& View, const FKiteHUDLayout& L, float MinButtonHeight, FCardPlan& Plan)
	{
		if (!PlanCardToFitColumns(View, L, MinButtonHeight, false, Plan))
		{
			return false;
		}
		if (L.TypeLift <= 0.0f || L.Screen.X < 1.4 * L.Screen.Y)
		{
			return true;
		}
		FCardPlan TwoColumns;
		if (PlanCardToFitColumns(View, L, MinButtonHeight, true, TwoColumns) && TwoColumns.Geometry.SmallestText > Plan.Geometry.SmallestText + 0.5f)
		{
			Plan = MoveTemp(TwoColumns);
		}
		return true;
	}
}

FString CareerHUD::FormatClock(float Seconds)
{
	const int32 Whole = FMath::Max(FMath::CeilToInt(Seconds - 0.001f), 0);
	return FString::Printf(TEXT("%d:%02d"), Whole / 60, Whole % 60);
}

FString CareerHUD::FormatCount(int32 Value)
{
	FString Digits = FString::FromInt(FMath::Abs(Value));
	for (int32 I = Digits.Len() - 3; I > 0; I -= 3)
	{
		Digits.InsertAt(I, TEXT(","));
	}
	return Value < 0 ? TEXT("-") + Digits : Digits;
}

FString CareerHUD::FormatValue(float Value)
{
	return FMath::IsNearlyEqual(Value, FMath::RoundToFloat(Value), 0.05f)
		? FString::FromInt(FMath::RoundToInt(Value))
		: FString::Printf(TEXT("%.1f"), Value);
}

int32 CareerHUD::CountUp(int32 Gained, float AgeSeconds)
{
	const float T = FMath::Clamp(AgeSeconds / FollowerCountSeconds, 0.0f, 1.0f);
	// Ease out: fast at first, settling on the number.
	const float Eased = 1.0f - FMath::Square(1.0f - T);
	return T >= 1.0f ? Gained : FMath::FloorToInt(Gained * Eased);
}

FString CareerHUD::ProgressLine(const FCareerHUDGoal& Goal, float PreviousValue)
{
	if (!Goal.bCounts || Goal.bBanked || Goal.Target < 1.5f || Goal.Value >= Goal.Target - 0.01f)
	{
		return FString();
	}
	const int32 Now = FMath::FloorToInt(Goal.Value + 0.01f);
	if (Now <= FMath::FloorToInt(PreviousValue + 0.01f))
	{
		return FString();
	}
	return FString::Printf(TEXT("%s  %d / %d"), *Goal.Title, Now, FMath::RoundToInt(Goal.Target));
}

FCareerHUDInput CareerHUD::Gather(const ACareerSessionDirector* Director)
{
	FCareerHUDInput In;
	const FCareerSessionDef* Session = Director ? Director->GetSession() : nullptr;
	const FCareerStopDef* Stop = Director ? Director->GetStop() : nullptr;
	if (!Session || !Stop)
	{
		return In;
	}
	const FCareerData& Data = CareerCatalog::Get();
	const UCareerSubsystem* Career = Director->GetCareerSubsystem();
	In.Phase = Director->GetPhase();
	In.StopTitle = Stop->Title.ToString();
	In.SessionTitle = Session->Title.ToString();
	In.BatteryLeft = Director->GetBatterySecondsLeft();
	In.BatterySeconds = Director->GetBatterySeconds();
	In.Score = Director->GetScore();
	In.CourseLine = Director->GetCourseLine();
	In.FaultLine = Director->GetFaultLine();
	for (const FCareerGoal& Goal : Session->Goals)
	{
		FCareerHUDGoal& Out = In.Goals.AddDefaulted_GetRef();
		Out.Id = Goal.Id;
		Out.Title = Goal.Title.ToString();
		Out.Tier = Goal.Tier;
		Out.bBankedThisRun = Director->GetBankedThisRun().Contains(Goal.Id);
		Out.bBanked = Out.bBankedThisRun || (Career && Career->IsGoalBanked(Goal.Id));
		if (const FCareerGoalState* State = Director->GetTracker().FindState(Goal.Id))
		{
			Out.Value = State->Value;
			Out.Target = State->Target;
		}
		Out.bCounts = CareerHUDPrivate::Counts(Goal, Out.Target);
	}
	for (const FJumpRecord& Jump : Director->GetBestThree().GetCounting())
	{
		In.CountingJumps.Add(FString::Printf(TEXT("%s  %.1f m  %.1f"), Jump.TrickName.IsEmpty() ? TEXT("Jump") : *Jump.TrickName,
			KiteUnits::CmToM(Jump.ApexHeightCm), FBestThreeSession::Paid(Jump)));
	}
	In.bNewBest = Director->IsNewBest();
	In.bHadPreviousBest = Director->HadPreviousBest();
	In.PreviousBest = Director->GetPreviousBest();
	In.FollowersBefore = Director->GetFollowersAtStart();
	In.FollowersNow = Career ? Career->GetFollowers() : In.FollowersBefore;
	if (const FCareerTier* Tier = CareerRules::TierFor(In.FollowersBefore, Data))
	{
		In.TierBefore = Tier->Title.ToString();
	}
	if (const FCareerTier* Tier = CareerRules::TierFor(In.FollowersNow, Data))
	{
		In.TierNow = Tier->Title.ToString();
	}
	// Brock's clip for this session; at a stop whose signature is the best-three total, that record.
	const FName SessionId = Session->Id;
	const FCareerRivalRecord* Record = Data.RivalRecords.FindByPredicate([SessionId](const FCareerRivalRecord& R) { return R.SessionId == SessionId; });
	if (!Record && Stop->Challenge.Type == ECareerChallengeType::BestThree)
	{
		Record = Data.FindStopRecord(Stop->Id);
	}
	if (Record && !Record->bLowerIsBetter && Record->Value > 0.0f)
	{
		In.bHasRival = true;
		In.RivalValue = Record->Value;
		In.RivalUnit = Record->Unit.ToString();
	}
	In.bHasNext = Career && !CareerRules::NextSession(Career->GetSave(), Stop->Id, Session->Id, Data).IsNone();
	const AKiteRiderPawn* Rider = Director->GetRider();
	const UBoardMovementComponent* Board = Rider ? Rider->GetBoardMovement() : nullptr;
	In.bAirborne = Board && Board->GetBoardState() == EBoardState::Airborne;
	return In;
}

FCareerHUDView CareerHUD::BuildView(const FCareerHUDInput& In, float ResultsAge)
{
	FCareerHUDView View;
	if (In.Phase == ECareerSessionPhase::Idle)
	{
		return View;
	}
	const bool bRunning = In.Phase == ECareerSessionPhase::Running || In.Phase == ECareerSessionPhase::Overtime;
	int32 Banked = 0;
	TArray<FString> NewTitles;
	for (const FCareerHUDGoal& Goal : In.Goals)
	{
		FCareerPip& Pip = View.Pips.AddDefaulted_GetRef();
		Pip.Tier = Goal.Tier;
		Pip.bFilled = Goal.bBanked;
		Pip.bThisRun = Goal.bBankedThisRun;
		Banked += Goal.bBanked ? 1 : 0;
		if (Goal.bBankedThisRun)
		{
			NewTitles.Add(Goal.Title);
		}

		FCareerGoalLine& Line = View.PauseGoals.AddDefaulted_GetRef();
		Line.Tier = ACareerSessionDirector::TierLabel(Goal.Tier);
		Line.Title = Goal.Title;
		Line.bBanked = Goal.bBanked;
		if (Goal.bBanked)
		{
			Line.Status = TEXT("BANKED");
		}
		else if (Goal.Target > 0.0f && Goal.Value > 0.0f)
		{
			// A near miss must not read as done: "2.99 / 3", not "3 / 3".
			const FString Target = FormatValue(Goal.Target);
			FString Value = FormatValue(Goal.Value);
			if (Value == Target && Goal.Value < Goal.Target)
			{
				Value = FString::Printf(TEXT("%.2f"), FMath::Min(Goal.Value, Goal.Target - 0.01f));
			}
			Line.Status = FString::Printf(TEXT("%s / %s"), *Value, *Target);
		}
	}
	View.PauseTitle = FString::Printf(TEXT("%s  ·  %s"), *In.StopTitle.ToUpper(), *In.SessionTitle);

	View.bRow = bRunning;
	View.Clock = FormatClock(In.BatteryLeft);
	View.BatteryFraction = In.BatterySeconds > 0.0f ? FMath::Clamp(In.BatteryLeft / In.BatterySeconds, 0.0f, 1.0f) : 0.0f;
	View.bHurry = bRunning && (In.Phase == ECareerSessionPhase::Overtime || In.BatteryLeft <= 10.0f);
	View.Score = In.CourseLine.IsEmpty() ? FString::Printf(TEXT("%.1f pts"), In.Score)
		: FString::Printf(TEXT("%s  ·  %.1f pts"), *In.CourseLine, In.Score);

	// The card: the battery is dead, and the rider is down (nothing new shows in the air).
	View.bCard = In.Phase == ECareerSessionPhase::Finished && !In.bAirborne;
	if (!View.bCard)
	{
		return View;
	}
	View.CardCharacterName = In.CharacterLine.IsEmpty() ? FString() : In.CharacterName.ToUpper();
	View.CardCharacterLine = In.CharacterLine;
	View.CardCaption = FString::Printf(TEXT("%s  ·  %s"), In.FaultLine.IsEmpty() ? TEXT("BATTERY DEAD") : TEXT("RUN OVER"), *In.StopTitle.ToUpper());
	if (!In.FaultLine.IsEmpty() && In.CharacterLine.IsEmpty())
	{
		// No crew line waiting: the fault is the card's line.
		View.CardCharacterLine = In.FaultLine;
	}
	View.CardScore = FString::Printf(TEXT("CLIP  %.1f"), In.Score);
	View.bNewBest = In.bNewBest;
	View.CardBest = In.bNewBest ? FString(TEXT("NEW BEST"))
		: (In.bHadPreviousBest ? FString::Printf(TEXT("Best %.1f"), In.PreviousBest) : FString(TEXT("First clip here")));
	for (int32 I = 0; I < In.CountingJumps.Num() && I < 3; ++I)
	{
		View.CardJumps.Add(FString::Printf(TEXT("%d  %s"), I + 1, *In.CountingJumps[I]));
	}
	if (View.CardJumps.Num() == 0)
	{
		View.CardJumps.Add(TEXT("No jumps counted"));
	}
	View.CardGoalCount = FString::Printf(TEXT("GOALS %d / %d"), Banked, In.Goals.Num());
	if (NewTitles.Num() > 0)
	{
		View.CardGoals = TEXT("BANKED  ") + FString::Join(NewTitles, TEXT(", "));
	}
	const int32 Gained = FMath::Max(In.FollowersNow - In.FollowersBefore, 0);
	const int32 Shown = CountUp(Gained, ResultsAge);
	View.CardFollowers = FString::Printf(TEXT("+%s followers  ·  %s total"), *FormatCount(Shown), *FormatCount(In.FollowersBefore + Shown));
	if (!In.TierNow.IsEmpty() && In.TierNow != In.TierBefore)
	{
		View.CardTier = FString::Printf(TEXT("NEW SPONSOR TIER: %s"), *In.TierNow);
	}
	if (In.bHasRival && In.RivalValue > 0.0f)
	{
		View.bRival = true;
		View.bRivalBeaten = In.Score > In.RivalValue;
		const float Full = FMath::Max(In.RivalValue, In.Score);
		View.RivalScoreFraction = FMath::Clamp(In.Score / Full, 0.0f, 1.0f);
		View.RivalMarkFraction = FMath::Clamp(In.RivalValue / Full, 0.0f, 1.0f);
		View.RivalYou = FString::Printf(TEXT("YOU %.1f"), In.Score);
		View.RivalBrock = FString::Printf(TEXT("BROCK %.1f%s%s"), In.RivalValue, In.RivalUnit.IsEmpty() ? TEXT("") : TEXT(" "), *In.RivalUnit);
	}
	// NEXT leads when there is somewhere to go and this run banked something; else RETRY does.
	const bool bNextLeads = In.bHasNext && NewTitles.Num() > 0;
	View.CardButtons.Add({ ECareerCardAction::Retry, TEXT("RETRY"), !bNextLeads });
	if (In.bHasNext)
	{
		View.CardButtons.Add({ ECareerCardAction::Next, TEXT("NEXT"), bNextLeads });
	}
	View.CardButtons.Add({ ECareerCardAction::Map, TEXT("MAP"), false });
	return View;
}

TArray<FString> FCareerHUDView::CardLines() const
{
	TArray<FString> Lines;
	if (!bCard)
	{
		return Lines;
	}
	auto Add = [&Lines](const FString& Text)
	{
		if (!Text.IsEmpty())
		{
			Lines.Add(Text);
		}
	};
	Add(CardCaption);
	Add(CardScore);
	Add(CardBest);
	Lines.Append(CardJumps);
	Add(CardGoalCount);
	Add(CardGoals);
	Add(CardFollowers);
	Add(CardTier);
	Add(CardCharacterName);
	Add(CardCharacterLine);
	if (bRival)
	{
		Add(RivalYou);
		Add(RivalBrock);
	}
	return Lines;
}

FCareerRowGeometry CareerHUD::ComputeRow(const FCareerHUDView& View, const FKiteHUDLayout& L)
{
	FCareerRowGeometry G;
	if (!View.bRow)
	{
		return G;
	}
	const float TextPx = L.Type(KiteHUDType::Body);
	const FVector2D Clock = KiteHUDDraw::TextSize(TEXT("0:00"), TextPx, EKiteHUDFont::Bold);
	const FVector2D Score = KiteHUDDraw::TextSize(View.Score, TextPx, EKiteHUDFont::Regular);
	const float BatteryW = L.Px(34.0f);
	const float BatteryH = L.Px(15.0f);
	const float Gap = L.Px(10.0f);
	const float PadX = L.Px(16.0f);
	const float PadY = L.Px(7.0f);
	G.PipRadius = L.Px(4.5f);
	const float PipStep = L.Px(14.0f);
	const float PipTierGap = L.Px(7.0f);
	const float PipsW = CareerHUDPrivate::LayPips(View.Pips, 0.0f, 0.0f, G.PipRadius, PipStep, PipTierGap, nullptr);
	const float LineW = BatteryW + L.Px(3.0f) + Gap + static_cast<float>(Clock.X) + Gap * 1.4f + static_cast<float>(Score.X);
	const float LineH = FMath::Max(static_cast<float>(Clock.Y), BatteryH);
	const float W = FMath::Max(LineW, PipsW) + 2.0f * PadX;
	const float H = PadY + LineH + (PipsW > 0.0f ? L.Px(5.0f) + 2.0f * G.PipRadius : 0.0f) + PadY;
	G.Box = L.PlaceCentred(L.TopY, W, H, W);
	const float CX = static_cast<float>(G.Box.GetCenter().X);
	const float Left = CX - 0.5f * LineW;
	const float LineY = static_cast<float>(G.Box.Min.Y) + PadY;
	G.Battery = FBox2D(FVector2D(Left, LineY + 0.5f * (LineH - BatteryH)), FVector2D(Left + BatteryW, LineY + 0.5f * (LineH + BatteryH)));
	CareerHUDPrivate::LayPips(View.Pips, CX - 0.5f * PipsW, LineY + LineH + L.Px(5.0f) + G.PipRadius, G.PipRadius, PipStep, PipTierGap, &G.PipCentres);
	return G;
}

FCareerRowGeometry CareerHUD::DrawRow(UCanvas* Canvas, const FCareerHUDView& View, const FKiteHUDLayout& L, float PipPop)
{
	using namespace KiteHUDPalette;
	const FCareerRowGeometry G = ComputeRow(View, L);
	if (!G.IsValid() || !Canvas)
	{
		return G;
	}
	KiteHUDDraw::RoundedRect(Canvas, G.Box, L.Px(16.0f), Glass, 1.5f);

	// Buzz's battery: an outline with a nub, filled from the left with what is left.
	const FLinearColor Level = View.bHurry ? Warn : Ink;
	const float Stroke = FMath::Max(L.Px(1.6f), 1.0f);
	const float Corner = L.Px(3.5f);
	KiteHUDDraw::RoundedRect(Canvas, G.Battery, Corner, Fade(Ink, 0.8f));
	const FBox2D Inside = G.Battery.ExpandBy(-Stroke);
	KiteHUDDraw::RoundedRect(Canvas, Inside, FMath::Max(Corner - Stroke, 0.5f), CareerHUDPrivate::Hollow);
	const FVector2D NubMin(G.Battery.Max.X, G.Battery.GetCenter().Y - 0.22 * G.Battery.GetSize().Y);
	KiteHUDDraw::RoundedRect(Canvas, FBox2D(NubMin, NubMin + FVector2D(L.Px(3.0f), 0.44 * G.Battery.GetSize().Y)), L.Px(1.0f), Fade(Ink, 0.8f));
	const FBox2D Cell = Inside.ExpandBy(-Stroke);
	const float CellW = static_cast<float>(Cell.GetSize().X) * View.BatteryFraction;
	if (CellW > 0.5f)
	{
		KiteHUDDraw::RoundedRect(Canvas, FBox2D(Cell.Min, FVector2D(Cell.Min.X + CellW, Cell.Max.Y)), L.Px(1.5f), Level);
	}

	const float TextPx = L.Type(KiteHUDType::Body);
	const FVector2D ClockSize = KiteHUDDraw::TextSize(TEXT("0:00"), TextPx, EKiteHUDFont::Bold);
	const float TextY = static_cast<float>(G.Battery.GetCenter().Y - 0.5 * ClockSize.Y);
	float X = static_cast<float>(G.Battery.Max.X) + L.Px(3.0f) + L.Px(10.0f);
	KiteHUDDraw::Text(Canvas, View.Clock, FVector2D(X, TextY), TextPx, EKiteHUDFont::Bold, View.bHurry ? Warn : Ink);
	X += static_cast<float>(ClockSize.X) + L.Px(14.0f);
	KiteHUDDraw::Text(Canvas, View.Score, FVector2D(X, TextY), TextPx, EKiteHUDFont::Regular, InkDim);

	for (int32 I = 0; I < G.PipCentres.Num() && I < View.Pips.Num(); ++I)
	{
		const float Swell = View.Pips[I].bThisRun ? 1.0f + 0.6f * FMath::Clamp(PipPop, 0.0f, 1.0f) : 1.0f;
		CareerHUDPrivate::DrawPip(Canvas, G.PipCentres[I], G.PipRadius * Swell, View.Pips[I], L.Scale);
	}
	return G;
}

FCareerCardGeometry CareerHUD::ComputeCard(const FCareerHUDView& View, const FKiteHUDLayout& Layout, float MinButtonHeight)
{
	CareerHUDPrivate::FCardPlan Plan;
	return CareerHUDPrivate::PlanCardToFit(View, Layout, MinButtonHeight, Plan) ? Plan.Geometry : FCareerCardGeometry();
}

FCareerCardGeometry CareerHUD::DrawCard(UCanvas* Canvas, const FCareerHUDView& View, const FKiteHUDLayout& L, float MinButtonHeight, TConstArrayView<bool> Pressed)
{
	using namespace CareerHUDPrivate;
	using namespace KiteHUDPalette;
	FCardPlan Plan;
	if (!PlanCardToFit(View, L, MinButtonHeight, Plan))
	{
		return FCareerCardGeometry();
	}
	if (!Canvas)
	{
		return Plan.Geometry;
	}
	KiteHUDDraw::Panel(Canvas, Plan.Geometry.Card, L.Scale, FLinearColor(0.01f, 0.03f, 0.07f, 0.8f));
	for (const FCardLine& Line : Plan.Lines)
	{
		float X = Line.X;
		EKiteHUDAlign Align = EKiteHUDAlign::Centre;
		if (Line.Text == View.CardGoalCount && Plan.PipCentres.Num() > 0)
		{
			// Left of its pips.
			X = static_cast<float>(Plan.PipCentres[0].X) - Plan.PipRadius - 10.0f * (Plan.PipRadius / 5.0f);
			Align = EKiteHUDAlign::Right;
		}
		KiteHUDDraw::Text(Canvas, Line.Text, FVector2D(X, Line.Y), Line.Size, Line.Font, Line.Ink, Align);
	}
	for (int32 I = 0; I < Plan.PipCentres.Num() && I < View.Pips.Num(); ++I)
	{
		DrawPip(Canvas, Plan.PipCentres[I], Plan.PipRadius, View.Pips[I], L.Scale);
	}

	// The bar against Brock's record: the run's score from the left, his record a tick on the track.
	if (View.bRival && Plan.Geometry.RivalBar.bIsValid)
	{
		const FBox2D& Bar = Plan.Geometry.RivalBar;
		const float BarW = static_cast<float>(Bar.GetSize().X);
		const float R = 0.5f * static_cast<float>(Bar.GetSize().Y);
		const FLinearColor Mine = View.bRivalBeaten ? Gold : Accent;
		KiteHUDDraw::Text(Canvas, View.RivalYou, FVector2D(Bar.Min.X, Plan.RivalLabelY), Plan.RivalLabelSize, EKiteHUDFont::Bold, Mine);
		KiteHUDDraw::Text(Canvas, View.RivalBrock, FVector2D(Bar.Max.X, Plan.RivalLabelY), Plan.RivalLabelSize, EKiteHUDFont::Bold, View.bRivalBeaten ? InkDim : Ink, EKiteHUDAlign::Right);
		KiteHUDDraw::RoundedRect(Canvas, Bar, R, Track);
		const float FillW = BarW * View.RivalScoreFraction;
		if (FillW > 2.0f * R)
		{
			KiteHUDDraw::RoundedRect(Canvas, FBox2D(Bar.Min, FVector2D(Bar.Min.X + FillW, Bar.Max.Y)), R, Mine);
		}
		const float MarkX = static_cast<float>(Bar.Min.X) + FMath::Clamp(BarW * View.RivalMarkFraction, R, BarW - R);
		KiteHUDDraw::Line(Canvas, FVector2D(MarkX, Bar.Min.Y - R), FVector2D(MarkX, Bar.Max.Y + R), FMath::Max(L.Px(2.5f), 1.5f), Ink, true);
	}

	// The pills, in the lesson card's look: the primary gold, the rest glass; a pressed one sinks a little.
	for (int32 I = 0; I < View.CardButtons.Num() && I < Plan.Geometry.Buttons.Num(); ++I)
	{
		const bool bDown = Pressed.IsValidIndex(I) && Pressed[I];
		KiteHUDDraw::PillButton(Canvas, Plan.Geometry.Buttons[I], View.CardButtons[I].Label, Plan.LabelSize, View.CardButtons[I].bPrimary, bDown, L.Scale);
	}
	return Plan.Geometry;
}

// ---------------------------------------------------------------------------------------------
// The character card (CR5)
// ---------------------------------------------------------------------------------------------

TArray<FString> CareerHUD::WrapText(const FString& Text, float SizePx, float MaxWidth, int32 MaxRows)
{
	TArray<FString> Rows;
	TArray<FString> Words;
	Text.ParseIntoArray(Words, TEXT(" "));
	FString Row;
	for (const FString& Word : Words)
	{
		const FString Longer = Row.IsEmpty() ? Word : Row + TEXT(" ") + Word;
		if (!Row.IsEmpty() && Rows.Num() + 1 < MaxRows && KiteHUDDraw::TextSize(Longer, SizePx, EKiteHUDFont::Regular).X > MaxWidth)
		{
			Rows.Add(Row);
			Row = Word;
		}
		else
		{
			Row = Longer;
		}
	}
	if (!Row.IsEmpty())
	{
		Rows.Add(Row);
	}
	return Rows;
}

FCareerCharacterCardView CareerHUD::BuildCharacterCard(const FCareerCard* Card, float Age, float Life)
{
	FCareerCharacterCardView View;
	if (!Card)
	{
		return View;
	}
	const FCareerCharacter* Who = CareerCards::FindCharacter(Card->Character);
	View.bVisible = true;
	View.CardId = Card->Id;
	View.Character = Card->Character;
	View.Name = Who ? Who->Name.ToString() : FString();
	View.Line = Card->Line.ToString();
	View.Colour = Who ? Who->Colour : FLinearColor::White;
	View.Alpha = FMath::Clamp(FMath::Min(Age / 0.25f, (Life - Age) / 0.4f), 0.0f, 1.0f);
	return View;
}

FCareerCharacterCardGeometry CareerHUD::ComputeCharacterCard(const FCareerCharacterCardView& View, const FKiteHUDLayout& L)
{
	FCareerCharacterCardGeometry G;
	if (!View.bVisible)
	{
		return G;
	}
	const float Pad = L.Px(10.0f);
	const float Diameter = L.Px(52.0f);
	const float Bottom = L.AlertBottomY - L.Px(CharacterCardLift);
	const float ScreenCX = 0.5f * static_cast<float>(L.Screen.X);
	// The line is read on the water, mid-ride: body size (about 10 pt on an iPhone), the name a caption.
	// At caption size it was the smallest text on screen (about 7 pt; seen on an iPhone-size window, 2026-12-07).
	G.NameSize = FMath::RoundToFloat(L.Type(KiteHUDType::Caption));
	G.RowSize = FMath::RoundToFloat(L.Type(KiteHUDType::Body));
	// Two rows; on a phone, whose small type is lifted (FKiteHUDLayout::TypeLift), three before it shrinks.
	const int32 MaxRows = L.TypeLift > 0.0f ? 3 : 2;
	// Its tallest, to find what stands beside it.
	const float TallH = FMath::Max(Diameter, G.NameSize * 1.25f + MaxRows * G.RowSize * 1.25f) + 2.0f * Pad;
	// From the rider's column leftwards, above the jump guide's row. The left end is the safe area's, or the
	// right edge of a touch control or gauge standing at this height.
	const float Right = ScreenCX - L.Px(CharacterCardRiderGap);
	float Left = static_cast<float>(L.Safe.Min.X);
	TArray<FBox2D> Beside = L.Reserved;
	Beside.Append(L.GetGaugeBoxes());
	for (const FBox2D& Box : Beside)
	{
		if (Box.bIsValid && Box.Max.Y > Bottom - TallH && Box.Min.Y < Bottom && Box.Min.X < Right)
		{
			Left = FMath::Max(Left, static_cast<float>(Box.Max.X) + L.Px(8.0f));
		}
	}
	const float MaxW = FMath::Min(FMath::Max(Right - Left, 1.0f), L.Px(470.0f));
	const float TextLeft = Diameter + 2.0f * Pad;
	const float MaxTextW = FMath::Max(MaxW - TextLeft - 1.5f * Pad, 1.0f);
	// MaxRows at most; a line that still does not fit shrinks, down to the caption size.
	const float MinRowSize = FMath::Max(FMath::RoundToFloat(L.Type(KiteHUDType::Caption)) - 1.0f, 8.0f);
	for (int32 Pass = 0; Pass < 8; ++Pass)
	{
		G.Rows = WrapText(View.Line, G.RowSize, MaxTextW, MaxRows);
		float Widest = 0.0f;
		for (const FString& Row : G.Rows)
		{
			Widest = FMath::Max(Widest, static_cast<float>(KiteHUDDraw::TextSize(Row, G.RowSize, EKiteHUDFont::Regular).X));
		}
		if (Widest <= MaxTextW || G.RowSize <= MinRowSize)
		{
			break;
		}
		G.RowSize = FMath::Max(FMath::FloorToFloat(G.RowSize * FMath::Max(MaxTextW / Widest, 0.85f)), MinRowSize);
	}
	float TextW = static_cast<float>(KiteHUDDraw::TextSize(View.Name.ToUpper(), G.NameSize, EKiteHUDFont::Bold).X);
	for (const FString& Row : G.Rows)
	{
		TextW = FMath::Max(TextW, static_cast<float>(KiteHUDDraw::TextSize(Row, G.RowSize, EKiteHUDFont::Regular).X));
	}
	TextW = FMath::Min(TextW, MaxTextW);
	G.RowHeight = G.RowSize * 1.25f;
	const float NameH = G.NameSize * 1.25f;
	const float TextH = NameH + G.RowHeight * static_cast<float>(G.Rows.Num());
	const float Width = FMath::Min(TextLeft + TextW + 1.5f * Pad, MaxW);
	const float Height = FMath::Max(Diameter, TextH) + 2.0f * Pad;
	// Against the rider's column, so the eye has a short way to go.
	G.Box = FBox2D(FVector2D(Right - Width, Bottom - Height), FVector2D(Right, Bottom));
	G.PortraitRadius = 0.5f * Diameter;
	G.PortraitCentre = FVector2D(G.Box.Min.X + Pad + G.PortraitRadius, 0.5f * (G.Box.Min.Y + G.Box.Max.Y));
	G.NameAt = FVector2D(G.Box.Min.X + TextLeft, 0.5f * (G.Box.Min.Y + G.Box.Max.Y) - 0.5f * TextH);
	return G;
}

FCareerCharacterCardGeometry CareerHUD::DrawCharacterCard(UCanvas* Canvas, const FCareerCharacterCardView& View, const FKiteHUDLayout& L, UTexture* Portrait)
{
	using namespace KiteHUDPalette;
	const FCareerCharacterCardGeometry G = ComputeCharacterCard(View, L);
	if (!G.IsValid() || !Canvas || View.Alpha <= 0.0f)
	{
		return G;
	}
	auto Faded = [&View](FLinearColor Colour, float Alpha = 1.0f)
	{
		Colour.A *= View.Alpha * Alpha;
		return Colour;
	};
	KiteHUDDraw::RoundedRect(Canvas, G.Box, FMath::Min(0.5f * static_cast<float>(G.Box.GetSize().Y), L.Px(18.0f)), Faded(GlassStrong, 0.92f));
	// The portrait in a ring of the character's colour.
	KiteHUDDraw::Circle(Canvas, G.PortraitCentre, G.PortraitRadius, Faded(View.Colour, 0.9f));
	const float Inner = G.PortraitRadius - FMath::Max(L.Px(2.0f), 1.0f);
	if (Portrait && Portrait->GetResource())
	{
		FCanvasTileItem Tile(G.PortraitCentre - FVector2D(Inner, Inner), Portrait->GetResource(), FVector2D(2.0f * Inner, 2.0f * Inner), Faded(FLinearColor::White));
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Tile);
	}
	else
	{
		KiteHUDDraw::Circle(Canvas, G.PortraitCentre, Inner, Faded(FLinearColor(0.02f, 0.06f, 0.12f, 1.0f)));
		KiteHUDDraw::Text(Canvas, View.Name.Left(1).ToUpper(), G.PortraitCentre - FVector2D(0.0f, 0.6f * G.PortraitRadius), G.PortraitRadius, EKiteHUDFont::Bold, Faded(View.Colour), EKiteHUDAlign::Centre);
	}
	KiteHUDDraw::Text(Canvas, View.Name.ToUpper(), G.NameAt, G.NameSize, EKiteHUDFont::Bold, Faded(View.Colour));
	float Y = static_cast<float>(G.NameAt.Y) + G.NameSize * 1.25f;
	for (const FString& Row : G.Rows)
	{
		KiteHUDDraw::Text(Canvas, Row, FVector2D(G.NameAt.X, Y), G.RowSize, EKiteHUDFont::Regular, Faded(Ink));
		Y += G.RowHeight;
	}
	return G;
}
