#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "Misc/AutomationTest.h"
#include "JumpGuideSweep.h"
#include "UI/KiteSurfJumpGuide.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace JumpGuideSweepTest
{
	using KiteJumpSweep::FFeelRide;
	using KiteJumpSweep::FBuild;
	using KiteJumpSweep::FPop;
	using KiteJumpSweep::FlyJump;

	const TCHAR* StageName(EJumpGuideStage Stage)
	{
		switch (Stage)
		{
		case EJumpGuideStage::Build: return TEXT("BUILD");
		case EJumpGuideStage::Send: return TEXT("SEND");
		case EJumpGuideStage::Pop: return TEXT("POP");
		case EJumpGuideStage::Late: return TEXT("LATE");
		default: return TEXT("hidden");
		}
	}

	/** What the guide shows for a ride, switched on and outside a lesson. */
	FJumpGuideView Guide(const FFeelRide& Ride)
	{
		FJumpGuideInput Input = KiteJumpGuide::ReadRide(Ride.Pawn);
		Input.bEnabled = true;
		return KiteJumpGuide::Evaluate(Input);
	}

	struct FSweepPop
	{
		float PopSeconds = 0.0f;
		EJumpGuideStage Stage = EJumpGuideStage::Hidden;
		FPop Pop;
	};
}

// The guide's POP window against the sim (docs/jumping.md, "Jump guide"): the 9 m^2 in 20 and 30 kn,
// ridden as the guide says (JUMP held until it says SEND, the kite sent hard), with the button let go
// every 1/30 s of the send. Logs a GUIDESWEEP line per pop.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfJumpGuideWindowFindsMaxPop, "KiteSurf.Jump.GuideWindowFindsMaxPop", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfJumpGuideWindowFindsMaxPop::RunTest(const FString& Parameters)
{
	using namespace JumpGuideSweepTest;
	for (const float Wind : { 20.0f, 30.0f })
	{
		const FString W = FString::Printf(TEXT("%.0f kn, 9 m2: "), Wind);
		FBuild Build;
		{
			FFeelRide Probe(Wind, 9.0f);
			if (!TestTrue(W + TEXT("the ride is set up"), Probe.IsValid()))
			{
				return false;
			}
			// JUMP held for as long as the guide's meter asks: the board's own LoadTearOffSeconds.
			Build.LoadBeforeSendSeconds = Probe.Board->LoadTearOffSeconds;
		}

		TArray<FSweepPop> Pops;
		EJumpGuideStage StageAtSend = EJumpGuideStage::Hidden;
		EJumpGuideStage StageBeforeHold = EJumpGuideStage::Hidden;
		for (float PopT = 0.3f; PopT <= 2.0f; PopT += 1.0f / 30.0f)
		{
			FFeelRide Ride(Wind, 9.0f);
			FSweepPop Entry;
			Entry.PopSeconds = PopT;
			Entry.Pop = FlyJump(Ride, Build,
				[&](const FFeelRide& R, float, float T) { Entry.Stage = Guide(R).Stage; return T >= PopT; },
				[&](const FFeelRide& R) { StageAtSend = Guide(R).Stage; });
			Pops.Add(Entry);
			UE_LOG(LogKiteSurf, Display, TEXT("GUIDESWEEP wind=%.0f t=%.2f s stage=%s torn=%d clock=%.1f elev=%.1f load=%.2f BW board=%.1f kn | apex=%.2f m air=%.1f s landing=%.1f g crash=%d"),
				Wind, Entry.Pop.SendSeconds, StageName(Entry.Stage), Entry.Pop.bTornOff ? 1 : 0, Entry.Pop.ClockDeg, Entry.Pop.ElevationDeg, Entry.Pop.EdgeLoadBW, Entry.Pop.SpeedKnots,
				0.01f * Entry.Pop.ApexCm, Entry.Pop.AirtimeSeconds, Entry.Pop.LandingG, Entry.Pop.bCrashed ? 1 : 0);
		}
		{
			FFeelRide Ride(Wind, 9.0f);
			Ride.Simulate(5.0f);
			StageBeforeHold = Guide(Ride).Stage;
		}
		TestEqual(W + TEXT("riding along, the guide is building"), StageBeforeHold, EJumpGuideStage::Build);
		TestEqual(W + TEXT("with JUMP held as long as the meter asks, it says SEND"), StageAtSend, EJumpGuideStage::Send);

		const FSweepPop* Best = nullptr;
		const FSweepPop* First = nullptr;
		const FSweepPop* Last = nullptr;
		float WorstInWindowCm = TNumericLimits<float>::Max();
		int32 InWindow = 0;
		for (const FSweepPop& Entry : Pops)
		{
			if (!Best || Entry.Pop.ApexCm > Best->Pop.ApexCm)
			{
				Best = &Entry;
			}
			if (Entry.Stage == EJumpGuideStage::Pop && !Entry.Pop.bTornOff)
			{
				First = First ? First : &Entry;
				Last = &Entry;
				WorstInWindowCm = FMath::Min(WorstInWindowCm, Entry.Pop.ApexCm);
				++InWindow;
			}
		}
		if (!TestNotNull(W + TEXT("the guide says POP somewhere in the send"), First) || !Best)
		{
			return false;
		}
		const float WindowSeconds = Last->PopSeconds - First->PopSeconds + 1.0f / 30.0f;
		UE_LOG(LogKiteSurf, Display, TEXT("GUIDEWINDOW wind=%.0f best=%.2f m at t=%.2f s clock=%.1f elev=%.1f load=%.2f BW | window t=%.2f..%.2f s (%.2f s) clock=%.1f..%.1f elev=%.1f..%.1f load=%.2f..%.2f BW apex=%.2f..%.2f m worst=%.2f m (%.0f%% of best)"),
			Wind, 0.01f * Best->Pop.ApexCm, Best->Pop.SendSeconds, Best->Pop.ClockDeg, Best->Pop.ElevationDeg, Best->Pop.EdgeLoadBW,
			First->Pop.SendSeconds, Last->Pop.SendSeconds, WindowSeconds, First->Pop.ClockDeg, Last->Pop.ClockDeg, First->Pop.ElevationDeg, Last->Pop.ElevationDeg, First->Pop.EdgeLoadBW, Last->Pop.EdgeLoadBW,
			0.01f * First->Pop.ApexCm, 0.01f * Last->Pop.ApexCm, 0.01f * WorstInWindowCm, 100.0f * WorstInWindowCm / Best->Pop.ApexCm);

		TestEqual(W + TEXT("the highest jump of the sweep is popped while the guide says POP"), Best->Stage, EJumpGuideStage::Pop);
		TestTrue(W + FString::Printf(TEXT("every pop in the window is within a fifth of the best (worst %.2f m, best %.2f m)"), 0.01f * WorstInWindowCm, 0.01f * Best->Pop.ApexCm),
			WorstInWindowCm >= 0.8f * Best->Pop.ApexCm);
		TestTrue(W + FString::Printf(TEXT("the window is open long enough for a thumb (%.2f s, 0.2 s or more)"), WindowSeconds), WindowSeconds >= 0.19f);
		TestTrue(W + TEXT("the window is one stretch of the send"), InWindow == FMath::RoundToInt((Last->PopSeconds - First->PopSeconds) * 30.0f) + 1);

		// A thumb that lets go 0.15 s after POP comes up: the jump the guide is for.
		float PopShownSeconds = -1.0f;
		FFeelRide Guided(Wind, 9.0f);
		const FPop GuidedPop = FlyJump(Guided, Build, [&](const FFeelRide& R, float, float T)
		{
			if (PopShownSeconds < 0.0f && Guide(R).Stage == EJumpGuideStage::Pop)
			{
				PopShownSeconds = T;
			}
			return PopShownSeconds >= 0.0f && T >= PopShownSeconds + 0.15f;
		});
		// And what the same send gives a rider who taps JUMP late instead of holding it: no time to load.
		FBuild Unguided;
		FFeelRide Short(Wind, 9.0f);
		const FPop ShortPop = FlyJump(Short, Unguided, [](const FFeelRide&, float, float) { return false; });
		UE_LOG(LogKiteSurf, Display, TEXT("GUIDEJUMP wind=%.0f following the guide: %.2f m (%.0f%% of best) popped at clock=%.1f load=%.2f BW, %.1f g, crash=%d | JUMP held only from the send and never let go: %.2f m torn=%d"),
			Wind, 0.01f * GuidedPop.ApexCm, 100.0f * GuidedPop.ApexCm / Best->Pop.ApexCm, GuidedPop.ClockDeg, GuidedPop.EdgeLoadBW, GuidedPop.LandingG, GuidedPop.bCrashed ? 1 : 0, 0.01f * ShortPop.ApexCm, ShortPop.bTornOff ? 1 : 0);
		TestTrue(W + FString::Printf(TEXT("letting go 0.15 s after POP comes up is within a tenth of the best (%.2f m of %.2f m)"), 0.01f * GuidedPop.ApexCm, 0.01f * Best->Pop.ApexCm),
			GuidedPop.ApexCm >= 0.9f * Best->Pop.ApexCm);
		TestFalse(W + TEXT("and that jump is landed"), GuidedPop.bCrashed);
		TestTrue(W + FString::Printf(TEXT("and it beats holding on through the send (%.2f m)"), 0.01f * ShortPop.ApexCm), GuidedPop.ApexCm > ShortPop.ApexCm);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
