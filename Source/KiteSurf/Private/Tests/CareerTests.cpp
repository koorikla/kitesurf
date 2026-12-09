#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Career/CareerCatalog.h"
#include "Career/CareerRules.h"
#include "Career/CareerSave.h"
#include "Career/CareerSubsystem.h"
#include "Career/CareerTracker.h"
#include "School/LessonEvaluator.h"
#include "School/LessonTelemetry.h"
#include "Tricks/JumpRecord.h"
#include "Tricks/TrickNaming.h"
#include "Tricks/TrickRecognition.h"
#include "UI/KiteSurfGameInstance.h"
#include "UI/KiteSurfSaveGame.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"

#if WITH_DEV_AUTOMATION_TESTS

// Tests on the career's data model and goal tracker (docs/story.md, CR1): the catalogue, the
// per-run aggregates and every goal type on synthetic jump records, followers, tiers, the road and
// unlocks as functions of a save, the save round trip, old saves and unknown ids. Nothing here
// writes the player's own "Settings" slot: saves go through memory or the
// "CareerAutomationTest" slot (deleted afterwards), and the subsystem's disk writes are off.

// Named, not anonymous, so a unity build cannot merge these with another file's helpers.
namespace CareerTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;

	/** A landed jump: HeightM high, taking off at TakeoffSeconds for AirSeconds, named Name (also its family key), scoring Score. */
	FJumpRecord Jump(int32 Index, float HeightM, float TakeoffSeconds, const TCHAR* Name = TEXT("jump"), float Score = 10.0f, float AirSeconds = 2.0f)
	{
		FJumpRecord R;
		R.Index = Index;
		R.Outcome = EJumpOutcome::Landed;
		R.ApexHeightCm = HeightM * 100.0f;
		R.TakeoffTimeSeconds = TakeoffSeconds;
		R.AirtimeSeconds = AirSeconds;
		R.ApexTimeSeconds = TakeoffSeconds + 0.5f * AirSeconds;
		R.LandingTimeSeconds = TakeoffSeconds + AirSeconds;
		R.DistanceCm = HeightM * 400.0f;
		R.TrickName = Name;
		R.FamilyKey = Name;
		R.Grade = ELandingGrade::Clean;
		R.Score.Total = Score;
		return R;
	}

	FJumpRecord Crash(int32 Index, float HeightM, float TakeoffSeconds)
	{
		FJumpRecord R = Jump(Index, HeightM, TakeoffSeconds, TEXT("crash"), 0.0f);
		R.Outcome = EJumpOutcome::Crashed;
		R.Grade = ELandingGrade::Crash;
		return R;
	}

	FTrickGrab Grab(ETrickHand Hand, ETrickGrabZone Zone, float HoldSeconds)
	{
		FTrickGrab G;
		G.Hand = Hand;
		G.Zone = Zone;
		G.HoldSeconds = HoldSeconds;
		return G;
	}

	/** A completed loop in a jump; bMega makes it one TrickRecognition::ClassifyLoops calls a megaloop (started high, kite low, hard pull). */
	FJumpLoop AirLoop(bool bMega)
	{
		FJumpLoop L;
		L.Loop.bCompleted = true;
		L.Loop.Direction = 1;
		L.Loop.TurnDeg = 360.0f;
		L.Loop.DurationSeconds = 1.5f;
		L.StartSinceTakeoffSeconds = 0.5f;
		L.StartSinceApexSeconds = -0.5f;
		L.RiderHeightAtStartCm = bMega ? 1200.0f : 200.0f;
		L.Loop.MinElevationDeg = bMega ? 5.0f : 50.0f;
		L.Loop.StartElevationDeg = 60.0f;
		L.Loop.PeakTensionN = bMega ? 5000.0f : 800.0f;
		return L;
	}

	FLessonSample Sample(float TimeSeconds, float SpeedMS, float UpwindM = 0.0f)
	{
		FLessonSample S;
		S.TimeSeconds = TimeSeconds;
		S.SpeedMS = SpeedMS;
		S.UpwindM = UpwindM;
		S.BoardState = EBoardState::Planing;
		S.Tack = 1;
		return S;
	}

	FCareerSessionDef OneSession(TArray<FCareerGoal> Goals)
	{
		FCareerSessionDef S;
		S.Id = TEXT("T1");
		S.Title = FText::FromString(TEXT("Test"));
		S.Goals = MoveTemp(Goals);
		return S;
	}

	FText Txt(const TCHAR* Text)
	{
		return FText::FromString(Text);
	}

	/**
	 * A small season: stops A, B and C, each with two sessions of three goals (Warm-up, Solid, Sick:
	 * "A1.G0" to "A2.G2"), a challenge and a rival record, then the finale F. A and B are best-three
	 * challenges (stamp at 50, Brock 80, rematch 100); C is a course time (stamp at 120 s, Brock 90 s,
	 * rematch 80 s).
	 */
	FCareerData MakeSeason()
	{
		FCareerData D;
		for (const TCHAR* Name : { TEXT("A"), TEXT("B"), TEXT("C") })
		{
			FCareerStopDef Stop;
			Stop.Id = Name;
			Stop.Title = Txt(Name);
			Stop.Map = FName(*FString::Printf(TEXT("L_%s"), Name));
			Stop.bMapExists = true;
			for (int32 S = 1; S <= 2; ++S)
			{
				FCareerSessionDef Session;
				Session.Id = FName(*FString::Printf(TEXT("%s%d"), Name, S));
				Session.Title = Txt(TEXT("Session"));
				for (int32 G = 0; G < 3; ++G)
				{
					Session.Goals.Add(CareerGoals::Jump(FName(*FString::Printf(TEXT("%s%d.G%d"), Name, S, G)), Txt(TEXT("Jump")),
						static_cast<ECareerTier>(G), ELessonMetric::JumpHeight, 2.0f + G));
				}
				Stop.Sessions.Add(Session);
			}
			const bool bTimed = FCString::Strcmp(Name, TEXT("C")) == 0;
			Stop.Challenge.Id = FName(*FString::Printf(TEXT("%s.Challenge"), Name));
			Stop.Challenge.Title = Txt(TEXT("Challenge"));
			Stop.Challenge.Type = bTimed ? ECareerChallengeType::CourseTime : ECareerChallengeType::BestThree;
			Stop.Challenge.Target = bTimed ? 120.0f : 50.0f;
			Stop.Challenge.bLowerIsBetter = bTimed;
			D.Stops.Add(Stop);

			FCareerRivalRecord Rival;
			Rival.Id = FName(*FString::Printf(TEXT("Brock.%s"), Name));
			Rival.StopId = Name;
			Rival.Value = bTimed ? 90.0f : 80.0f;
			Rival.RematchValue = bTimed ? 80.0f : 100.0f;
			Rival.bLowerIsBetter = bTimed;
			D.RivalRecords.Add(Rival);
		}
		FCareerStopDef Finale;
		Finale.Id = TEXT("F");
		Finale.Title = Txt(TEXT("F"));
		Finale.Map = TEXT("L_F");
		Finale.bMapExists = true;
		Finale.bFinale = true;
		Finale.Challenge.Id = TEXT("F.Challenge");
		Finale.Challenge.Title = Txt(TEXT("Final"));
		Finale.Challenge.Type = ECareerChallengeType::Finale;
		D.Stops.Add(Finale);

		auto AddTier = [&D](const TCHAR* Id, int32 Followers)
		{
			FCareerTier T;
			T.Id = Id;
			T.Title = Txt(Id);
			T.Followers = Followers;
			D.Tiers.Add(T);
		};
		AddTier(TEXT("Nobody"), 0);
		AddTier(TEXT("Hero"), 500);
		AddTier(TEXT("Pro"), 5000);

		auto AddUnlock = [&D](const TCHAR* Id, ECareerUnlockKind Kind, ECareerUnlockSource Source, FName SourceId = NAME_None) -> FCareerUnlock&
		{
			FCareerUnlock& U = D.Unlocks.AddDefaulted_GetRef();
			U.Id = Id;
			U.Title = Txt(Id);
			U.Kind = Kind;
			U.Source = Source;
			U.SourceId = SourceId;
			return U;
		};
		AddUnlock(TEXT("Start.Loop"), ECareerUnlockKind::KiteModel, ECareerUnlockSource::Start).KiteModel = EKiteModel::Loop;
		{
			FCareerUnlock& U = AddUnlock(TEXT("Start.Sizes"), ECareerUnlockKind::KiteSize, ECareerUnlockSource::Start);
			U.MinSizeM2 = 7.0f;
			U.MaxSizeM2 = 12.0f;
		}
		AddUnlock(TEXT("Start.Board"), ECareerUnlockKind::Board, ECareerUnlockSource::Start).Board = EBoardSize::Medium;
		{
			FCareerUnlock& U = AddUnlock(TEXT("Start.Wind"), ECareerUnlockKind::WindRange, ECareerUnlockSource::Start);
			U.MinWindKnots = 12.0f;
			U.MaxWindKnots = 25.0f;
		}
		AddUnlock(TEXT("A.Board"), ECareerUnlockKind::Board, ECareerUnlockSource::Stamp, TEXT("A")).Board = EBoardSize::Large;
		AddUnlock(TEXT("B.Map"), ECareerUnlockKind::FreeRideMap, ECareerUnlockSource::Visit, TEXT("B")).Map = TEXT("L_B");
		AddUnlock(TEXT("Hero.Look"), ECareerUnlockKind::Cosmetic, ECareerUnlockSource::Tier, TEXT("Hero"));
		{
			FCareerUnlock& U = AddUnlock(TEXT("Crown.Wind"), ECareerUnlockKind::WindRange, ECareerUnlockSource::Crown);
			U.MinWindKnots = 12.0f;
			U.MaxWindKnots = 90.0f;
		}
		return D;
	}

	/** Archive that writes like UGameplayStatics::SaveGameToMemory but leaves one property out: how a save from an older build looks. */
	class FSkipPropertyArchive : public FObjectAndNameAsStringProxyArchive
	{
	public:
		FSkipPropertyArchive(FArchive& InInner, FName InSkipped)
			: FObjectAndNameAsStringProxyArchive(InInner, false)
			, Skipped(InSkipped)
		{
		}

		virtual bool ShouldSkipProperty(const FProperty* InProperty) const override
		{
			return (InProperty && InProperty->GetFName() == Skipped) || FObjectAndNameAsStringProxyArchive::ShouldSkipProperty(InProperty);
		}

	private:
		FName Skipped;
	};

	/** The save as a build from before the career wrote it: SaveGameToMemory's bytes with the Career property left out. Empty on failure. */
	TArray<uint8> BytesWithoutCareer(UKiteSurfSaveGame& Save)
	{
		TArray<uint8> Full;
		UGameplayStatics::SaveGameToMemory(&Save, Full);
		TArray<uint8> ObjectFull;
		{
			FMemoryWriter Writer(ObjectFull, true);
			FObjectAndNameAsStringProxyArchive Ar(Writer, false);
			Save.Serialize(Ar);
		}
		TArray<uint8> ObjectOld;
		{
			FMemoryWriter Writer(ObjectOld, true);
			FSkipPropertyArchive Ar(Writer, GET_MEMBER_NAME_CHECKED(UKiteSurfSaveGame, Career));
			Save.Serialize(Ar);
		}
		const int32 HeaderBytes = Full.Num() - ObjectFull.Num();
		if (HeaderBytes <= 0 || ObjectOld.Num() >= ObjectFull.Num()
			|| FMemory::Memcmp(Full.GetData() + HeaderBytes, ObjectFull.GetData(), ObjectFull.Num()) != 0)
		{
			return TArray<uint8>();
		}
		TArray<uint8> Old(Full.GetData(), HeaderBytes);
		Old.Append(ObjectOld);
		return Old;
	}

	UKiteSurfSaveGame* RoundTrip(UKiteSurfSaveGame* Save)
	{
		TArray<uint8> Bytes;
		if (!UGameplayStatics::SaveGameToMemory(Save, Bytes))
		{
			return nullptr;
		}
		return Cast<UKiteSurfSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	}

	/** A career with something in every field. */
	FCareerSave MakeCareer()
	{
		const FCareerData& Data = CareerCatalog::Get();
		FCareerSave Save;
		CareerRules::BankGoal(Save, TEXT("ML1.Jump3"), Data);
		CareerRules::BankGoal(Save, TEXT("ML2.BackRoll"), Data);
		CareerRules::BankGoal(Save, TEXT("ML3.BeatBrock"), Data);
		CareerRules::RecordRun(Save, TEXT("ML1"), 31.5f, Data);
		CareerRules::RecordRun(Save, TEXT("ML1"), 12.0f, Data);
		CareerRules::RecordRun(Save, TEXT("ML3"), 64.25f, Data);
		CareerRules::RecordChallenge(Save, CareerCatalog::MirrorLagoon, 77.0f, Data);
		FCareerHeatRecord Heat;
		Heat.HeatId = TEXT("Round1");
		Heat.bWon = true;
		Heat.BestTotal = 88.0f;
		Save.Finale.Heats.Add(Heat);
		Save.SeenCards = { TEXT("Coco.Hello"), TEXT("Brock.Smug1") };
		Save.SeenPostcards = { TEXT("MirrorLagoon") };
		FCareerTipOffer Offer;
		Offer.LessonId = TEXT("B4");
		Offer.Declined = 1;
		Save.TipOffers.Add(Offer);
		Save.bMagsTips = false;
		return Save;
	}

	bool CareersEqual(const FCareerSave& A, const FCareerSave& B)
	{
		if (A.Version != B.Version || A.Stops.Num() != B.Stops.Num() || A.LastStop != B.LastStop || A.LastSession != B.LastSession
			|| A.SeenCards != B.SeenCards || A.SeenPostcards != B.SeenPostcards || A.TipOffers.Num() != B.TipOffers.Num()
			|| A.bUnlockAll != B.bUnlockAll || A.bGrandfathered != B.bGrandfathered || A.bMagsTips != B.bMagsTips
			|| A.Finale.bCrown != B.Finale.bCrown || A.Finale.Heats.Num() != B.Finale.Heats.Num())
		{
			return false;
		}
		for (int32 I = 0; I < A.Stops.Num(); ++I)
		{
			const FCareerStopRecord& X = A.Stops[I];
			const FCareerStopRecord& Y = B.Stops[I];
			if (X.StopId != Y.StopId || X.bVisited != Y.bVisited || X.BankedGoals != Y.BankedGoals || X.Sessions.Num() != Y.Sessions.Num()
				|| X.bHasChallengeBest != Y.bHasChallengeBest || X.ChallengeBest != Y.ChallengeBest || X.bStamp != Y.bStamp
				|| X.bRivalBeaten != Y.bRivalBeaten || X.bRematchBeaten != Y.bRematchBeaten)
			{
				return false;
			}
			for (int32 S = 0; S < X.Sessions.Num(); ++S)
			{
				if (X.Sessions[S].SessionId != Y.Sessions[S].SessionId || X.Sessions[S].BestScore != Y.Sessions[S].BestScore
					|| X.Sessions[S].Attempts != Y.Sessions[S].Attempts)
				{
					return false;
				}
			}
		}
		for (int32 I = 0; I < A.Finale.Heats.Num(); ++I)
		{
			if (A.Finale.Heats[I].HeatId != B.Finale.Heats[I].HeatId || A.Finale.Heats[I].bWon != B.Finale.Heats[I].bWon
				|| A.Finale.Heats[I].BestTotal != B.Finale.Heats[I].BestTotal)
			{
				return false;
			}
		}
		for (int32 I = 0; I < A.TipOffers.Num(); ++I)
		{
			if (A.TipOffers[I].LessonId != B.TipOffers[I].LessonId || A.TipOffers[I].Declined != B.TipOffers[I].Declined)
			{
				return false;
			}
		}
		return true;
	}

	FString SettingsSavePath()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SaveGames"), UKiteSurfSaveGame::DefaultSaveSlot + TEXT(".sav"));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerCatalogIsSound, "KiteSurf.Career.CatalogIsSound", CareerTest::Flags)

bool FKiteSurfCareerCatalogIsSound::RunTest(const FString& Parameters)
{
	using namespace CareerTest;
	const FCareerData& Data = CareerCatalog::Get();
	for (const FString& Problem : CareerCatalog::Validate(Data))
	{
		AddError(Problem);
	}
	TestEqual(TEXT("Six stops on the road as designed"), Data.Stops.Num(), 6);

	const FCareerStopDef* Lagoon = Data.FindStop(CareerCatalog::MirrorLagoon);
	if (!TestNotNull(TEXT("Mirror Lagoon is in the catalogue"), Lagoon))
	{
		return false;
	}
	TestTrue(TEXT("Mirror Lagoon is playable"), Lagoon->IsPlayable());
	TestEqual(TEXT("on L_FlatWater"), Lagoon->Map, FName(TEXT("L_FlatWater")));
	TestEqual(TEXT("in 20 kn (kn)"), Lagoon->Loadout.WindKnots, 20.0f);
	TestEqual(TEXT("on the 9 m (m2)"), Lagoon->Loadout.KiteSizeM2, 9.0f);
	TestEqual(TEXT("with three sessions"), Lagoon->Sessions.Num(), 3);
	TestEqual(TEXT("and twelve goals"), Lagoon->NumGoals(), 12);
	TestTrue(TEXT("and a best-three challenge"), Lagoon->Challenge.Type == ECareerChallengeType::BestThree);
	for (const FCareerSessionDef& Session : Lagoon->Sessions)
	{
		bool bWarmUp = false, bSolid = false, bSick = false;
		for (const FCareerGoal& Goal : Session.Goals)
		{
			bWarmUp |= Goal.Tier == ECareerTier::WarmUp;
			bSolid |= Goal.Tier == ECareerTier::Solid;
			bSick |= Goal.Tier == ECareerTier::Sick;
		}
		TestTrue(FString::Printf(TEXT("Session %s has all three tiers"), *Session.Id.ToString()), bWarmUp && bSolid && bSick);
	}
	TestEqual(TEXT("The season today is Shack Bay, Mirror Lagoon and Tradewind Channel"), CareerRules::Road(Data), TArray<FName>({ CareerCatalog::ShackBay, CareerCatalog::MirrorLagoon, CareerCatalog::TradewindChannel }));

	const FCareerStopDef* Stop = nullptr;
	const FCareerSessionDef* Session = nullptr;
	const FCareerGoal* Goal = Data.FindGoal(TEXT("ML3.BeatBrock"), &Stop, &Session);
	if (TestNotNull(TEXT("A goal is found by id"), Goal))
	{
		TestTrue(TEXT("with its stop and session"), Stop == Lagoon && Session && Session->Id == FName(TEXT("ML3")));
		const FCareerRivalRecord* Clip = Data.FindRivalRecord(Goal->RivalRecord);
		TestTrue(TEXT("Brock's clip is a record of that session"), Clip && Clip->SessionId == FName(TEXT("ML3")) && Clip->Value > 0.0f);
	}
	const FCareerRivalRecord* Jam = Data.FindStopRecord(CareerCatalog::MirrorLagoon);
	TestTrue(TEXT("Brock's jam record is above the club's score"), Jam && Jam->Value > Lagoon->Challenge.Target && Jam->RematchValue > Jam->Value);
	TestNull(TEXT("An unknown goal is not found"), Data.FindGoal(TEXT("ML9.Nothing")));

	// The validator finds what it says it finds.
	{
		FCareerData Broken = Data;
		Broken.Stops[1].Sessions[0].Goals[1].Id = Broken.Stops[1].Sessions[0].Goals[0].Id;
		TestTrue(TEXT("A goal id used twice is a problem"), CareerCatalog::Validate(Broken).Num() > 0);
	}
	{
		FCareerData Broken = Data;
		Broken.RivalRecords.RemoveAll([](const FCareerRivalRecord& R) { return R.Id == FName(TEXT("Brock.ML3")); });
		TestTrue(TEXT("A goal naming a missing rival record is a problem"), CareerCatalog::Validate(Broken).Num() > 0);
	}
	{
		FCareerData Broken = Data;
		Broken.Stops[1].Sessions[2].Goals.SetNum(2);
		TestTrue(TEXT("A session of two goals is a problem"), CareerCatalog::Validate(Broken).Num() > 0);
	}
	TestEqual(TEXT("The synthetic season the other tests use is sound too"), CareerCatalog::Validate(MakeSeason()).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerRunStatsAggregate, "KiteSurf.Career.RunStatsAggregate", CareerTest::Flags)

bool FKiteSurfCareerRunStatsAggregate::RunTest(const FString& Parameters)
{
	using namespace CareerTest;
	FCareerRunStats Stats;

	FJumpRecord A = Jump(0, 4.0f, 10.0f, TEXT("back roll"), 20.0f, 2.5f);
	A.Grabs = { Grab(ETrickHand::Back, ETrickGrabZone::Tail, 1.0f), Grab(ETrickHand::Front, ETrickGrabZone::Nose, 0.1f) };
	FJumpRecord B = Jump(1, 6.0f, 40.0f, TEXT("front roll"), 35.0f, 3.0f);
	B.Grabs = { Grab(ETrickHand::Back, ETrickGrabZone::Tail, 0.5f), Grab(ETrickHand::Front, ETrickGrabZone::Tail, 0.5f) };
	FJumpRecord C = Jump(2, 2.0f, 70.0f, TEXT("back roll"), 8.0f, 1.5f);
	FJumpRecord Hop = Jump(3, 0.5f, 100.0f, TEXT("hop"), 1.0f, 0.5f);
	FJumpRecord Fall = Crash(4, 9.0f, 130.0f);
	Fall.Grabs = { Grab(ETrickHand::Front, ETrickGrabZone::HeelEdge, 2.0f) };
	for (const FJumpRecord& R : { A, B, C, Hop, Fall })
	{
		Stats.AddJump(R);
	}

	TestEqual(TEXT("Count: finished jumps"), Stats.Jumps, 5);
	TestEqual(TEXT("Count: landed jumps"), Stats.LandedJumps, 4);
	TestEqual(TEXT("Count: crashes"), Stats.Crashes, 1);
	TestNearlyEqual(TEXT("Sum: height of the landed jumps (m)"), Stats.HeightSumM, 12.5f, 0.001f);
	TestNearlyEqual(TEXT("Sum: airtime of the landed jumps (s)"), Stats.AirtimeSumSeconds, 7.5f, 0.001f);
	TestNearlyEqual(TEXT("Peak: height, the crash's 9 m left out (m)"), Stats.PeakHeightM, 6.0f, 0.001f);
	TestNearlyEqual(TEXT("Peak: airtime (s)"), Stats.PeakAirtimeSeconds, 3.0f, 0.001f);
	TestNearlyEqual(TEXT("Peak: distance (m)"), Stats.PeakDistanceM, 24.0f, 0.001f);
	TestNearlyEqual(TEXT("Peak: clip score"), Stats.PeakClipScore, 35.0f, 0.001f);
	TestEqual(TEXT("Distinct: tricks, a repeat and a hop under 1 m not counted"), Stats.TrickFamilies, TArray<FString>({ TEXT("back roll"), TEXT("front roll") }));
	TestEqual(TEXT("Distinct: grabs held 0.3 s in landed jumps, by hand and zone"), Stats.Grabs.Num(), 2);

	// Loops: a plain loop counts once, a megaloop twice, an unfinished one and a crashed jump's not at all.
	FJumpRecord Looped = Jump(5, 12.0f, 160.0f, TEXT("megaloop"), 60.0f, 5.0f);
	Looped.Loops = { AirLoop(true) };
	const TArray<FTrickLoop> Classified = TrickRecognition::ClassifyLoops(Looped.Loops);
	if (TestEqual(TEXT("The synthetic megaloop classifies as one loop"), Classified.Num(), 1))
	{
		TestTrue(TEXT("and as a megaloop"), Classified[0].Kind == ETrickLoopKind::Megaloop);
	}
	Stats.AddJump(Looped);
	TestEqual(TEXT("A megaloop landed counts double"), Stats.AirLoops, 2);
	FJumpRecord Plain = Jump(6, 3.0f, 200.0f, TEXT("kiteloop"), 15.0f);
	FJumpLoop Half = AirLoop(false);
	Half.Loop.bCompleted = false;
	Half.Loop.TurnDeg = 200.0f;
	Plain.Loops = { AirLoop(false), Half };
	Stats.AddJump(Plain);
	TestEqual(TEXT("A plain loop counts once and an unfinished one not at all"), Stats.AirLoops, 3);
	FJumpRecord LoopCrash = Crash(7, 10.0f, 230.0f);
	LoopCrash.Loops = { AirLoop(true) };
	Stats.AddJump(LoopCrash);
	TestEqual(TEXT("A loop in a crashed jump is not landed"), Stats.AirLoops, 3);

	FKiteLoopRecord Water;
	Water.bCompleted = true;
	Stats.AddWaterLoop(Water);
	Stats.AddWaterLoop(Water);
	Water.bCompleted = false;
	Stats.AddWaterLoop(Water);
	Water.bCompleted = true;
	Water.bKiteCrashed = true;
	Stats.AddWaterLoop(Water);
	TestEqual(TEXT("Count: loops on the water, completed and not crashed"), Stats.WaterLoops, 2);

	// Telemetry: peak speed in knots, net upwind ground from the first sample.
	TestEqual(TEXT("No sample, no upwind ground (m)"), Stats.GetUpwindNetM(), 0.0f);
	Stats.AddSample(Sample(0.0f, 5.0f, -40.0f));
	Stats.AddSample(Sample(1.0f, 11.0f, -10.0f));
	Stats.AddSample(Sample(2.0f, 8.0f, -55.0f));
	TestNearlyEqual(TEXT("Peak speed: 11 m/s (kn)"), Stats.PeakSpeedKnots, 11.0f / 0.5144f, 0.01f);
	TestNearlyEqual(TEXT("Net upwind: 15 m lost since the start (m)"), Stats.GetUpwindNetM(), -15.0f, 0.001f);
	Stats.AddSample(Sample(3.0f, 8.0f, 20.0f));
	TestNearlyEqual(TEXT("Net upwind: 60 m gained (m)"), Stats.GetUpwindNetM(), 60.0f, 0.001f);

	Stats.Reset();
	TestTrue(TEXT("Reset forgets the run"), Stats.Jumps == 0 && Stats.TrickFamilies.Num() == 0 && Stats.AirLoops == 0 && Stats.PeakSpeedKnots == 0.0f && !Stats.bHasSample);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerLineRules, "KiteSurf.Career.LineRules", CareerTest::Flags)

bool FKiteSurfCareerLineRules::RunTest(const FString& Parameters)
{
	using namespace CareerTest;
	FCareerRunStats Stats;

	// Three jumps, each taking off within 8 s of the last landing (jumps last 2 s).
	Stats.AddJump(Jump(0, 3.0f, 10.0f, TEXT("a"), 10.0f)); // lands at 12
	TestEqual(TEXT("One jump is a line of one"), Stats.BestLineLength, 1);
	TestNearlyEqual(TEXT("worth its own score"), Stats.BestLineScore, 10.0f, 0.001f);
	Stats.AddJump(Jump(1, 3.0f, 19.5f, TEXT("b"), 20.0f)); // 7.5 s after: lands at 21.5
	Stats.AddJump(Jump(2, 0.4f, 23.0f, TEXT("hop"), 1.0f, 0.5f)); // a hop: neither joins nor ends
	Stats.AddJump(Jump(3, 3.0f, 29.0f, TEXT("c"), 30.0f)); // 7.5 s after the 21.5 landing: lands at 31
	TestEqual(TEXT("A line of three"), Stats.BestLineLength, 3);
	TestNearlyEqual(TEXT("Line score: (10 + 20 + 30) x 1.2"), Stats.BestLineScore, 72.0f, 0.001f);
	TestEqual(TEXT("The line is live 5 s after the landing"), Stats.GetLiveLineLength(36.0f), 3);
	TestEqual(TEXT("and has lapsed after 8 s"), Stats.GetLiveLineLength(39.5f), 0);

	// The gap: a take-off 8.5 s after the landing starts a new line.
	Stats.AddJump(Jump(4, 3.0f, 39.5f, TEXT("d"), 50.0f)); // lands at 41.5
	TestEqual(TEXT("A jump after the gap starts a new line"), Stats.LineLength, 1);
	TestEqual(TEXT("The best line is still three"), Stats.BestLineLength, 3);
	Stats.AddJump(Jump(5, 3.0f, 45.0f, TEXT("e"), 50.0f)); // lands at 47
	TestEqual(TEXT("which goes on"), Stats.LineLength, 2);
	TestNearlyEqual(TEXT("A shorter line can score more: (50 + 50) x 1.1"), Stats.BestLineScore, 110.0f, 0.001f);

	// A crash ends it, even inside the gap.
	Stats.AddJump(Crash(6, 3.0f, 49.0f));
	TestEqual(TEXT("A crash ends the line"), Stats.LineLength, 0);
	TestEqual(TEXT("and nothing is live"), Stats.GetLiveLineLength(51.5f), 0);
	Stats.AddJump(Jump(7, 3.0f, 53.0f, TEXT("f"), 5.0f));
	TestEqual(TEXT("The next jump starts from one"), Stats.LineLength, 1);
	TestEqual(TEXT("The best line is unchanged"), Stats.BestLineLength, 3);

	// The settings are the rule.
	FCareerRunSettings Tight;
	Tight.LineMaxGapSeconds = 2.0f;
	FCareerRunStats TightStats(Tight);
	TightStats.AddJump(Jump(0, 3.0f, 10.0f));
	TightStats.AddJump(Jump(1, 3.0f, 15.0f));
	TestEqual(TEXT("With a 2 s gap a take-off 3 s later is a new line"), TightStats.BestLineLength, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerJumpGoals, "KiteSurf.Career.JumpGoalsBankAtLandings", CareerTest::Flags)

bool FKiteSurfCareerJumpGoals::RunTest(const FString& Parameters)
{
	using namespace CareerTest;
	using EM = ELessonMetric;
	using ET = ECareerTier;
	using EG = ECareerGoalType;
	const FCareerData Data = MakeSeason();
	const FLessonTelemetry NoTelemetry;

	FLessonObjective CleanInARow;
	CleanInARow.Metric = EM::LandingGrade;
	CleanInARow.Max = static_cast<float>(ELandingGrade::Clean);
	CleanInARow.Count = 3;
	CleanInARow.bInARow = true;

	FCareerGoal Locked = CareerGoals::Jump(TEXT("Kicker"), Txt(TEXT("Off a kicker")), ET::Solid, EM::JumpHeight, 1.0f);
	Locked.RequiresFeature = ELessonFeature::Kickers;

	const FCareerSessionDef Session = OneSession({
		CareerGoals::Jump(TEXT("Height"), Txt(TEXT("Jump 6 m")), ET::WarmUp, EM::JumpHeight, 6.0f),
		CareerGoals::Jump(TEXT("Airtime"), Txt(TEXT("2.5 s in the air")), ET::WarmUp, EM::Airtime, 2.5f),
		CareerGoals::Jump(TEXT("Distance"), Txt(TEXT("Fly 25 m")), ET::WarmUp, EM::JumpDistance, 25.0f),
		CareerGoals::Trick(TEXT("BackRoll"), Txt(TEXT("Back roll")), ET::Solid, TEXT("Back Roll")),
		CareerGoals::Jump(TEXT("GrabHold"), Txt(TEXT("Hold a grab 1.5 s")), ET::Solid, EM::GrabHoldSeconds, 1.5f),
		CareerGoals::Jump(TEXT("Rotation"), Txt(TEXT("Two rotations")), ET::Sick, EM::RotationDeg, 720.0f),
		CareerGoals::Objective(TEXT("CleanRow"), Txt(TEXT("Three clean landings in a row")), ET::Sick, CleanInARow),
		CareerGoals::JumpAggregate(TEXT("Over3"), Txt(TEXT("Three jumps over 3 m")), ET::Sick, EG::JumpCount, EM::JumpHeight, 3.0f, 3.0f),
		CareerGoals::JumpAggregate(TEXT("HeightSum"), Txt(TEXT("15 m of height")), ET::Sick, EG::JumpSum, EM::JumpHeight, 15.0f),
		CareerGoals::JumpAggregate(TEXT("AirPeak"), Txt(TEXT("3 s of air")), ET::Sick, EG::JumpPeak, EM::Airtime, 3.0f),
		Locked });

	FCareerGoalTracker Tracker;
	Tracker.Begin(Session, NoTelemetry, Data);
	TestEqual(TEXT("Nothing is met by starting"), Tracker.TakeNewlyMet().Num(), 0);

	// A crash from 8 m meets nothing: jump goals bank only at a landing that is not a crash.
	Tracker.AddJump(Crash(0, 8.0f, 5.0f), NoTelemetry);
	TestEqual(TEXT("A crashed 8 m jump banks nothing"), Tracker.TakeNewlyMet().Num(), 0);
	TestFalse(TEXT("not even the height goal"), Tracker.IsMet(TEXT("Height")));

	// 4 m, 2 s, 16 m, clean: under every single-jump bar.
	Tracker.AddJump(Jump(1, 4.0f, 20.0f, TEXT("jump")), NoTelemetry);
	TestEqual(TEXT("A 4 m jump meets none of the bars"), Tracker.TakeNewlyMet().Num(), 0);
	TestNearlyEqual(TEXT("The height goal shows the last value (m)"), Tracker.FindState(TEXT("Height"))->Value, 4.0f, 0.001f);
	TestNearlyEqual(TEXT("The sum is running (m)"), Tracker.FindState(TEXT("HeightSum"))->Value, 4.0f, 0.001f);
	TestNearlyEqual(TEXT("with its progress"), Tracker.FindState(TEXT("HeightSum"))->Progress, 4.0f / 15.0f, 0.001f);
	TestEqual(TEXT("One clean landing in the row"), Tracker.FindState(TEXT("CleanRow"))->Value, 1.0f);

	// 7 m, 3 s, 28 m, a back roll: height, airtime, distance, the trick and the airtime peak.
	FJumpRecord Roll = Jump(2, 7.0f, 40.0f, TEXT("back roll"), 30.0f, 3.0f);
	Roll.Inversions = { ETrickInversion::BackRoll };
	Roll.bRotationTracked = true;
	TestEqual(TEXT("The game names a back roll as the goal expects"), TrickNaming::Name(TrickRecognition::SignatureFromJump(Roll)).ToLower(), FString(TEXT("back roll")));
	Tracker.AddJump(Roll, NoTelemetry);
	TestEqual(TEXT("A 7 m back roll banks five goals, in the session's order"), Tracker.TakeNewlyMet(),
		TArray<FName>({ TEXT("Height"), TEXT("Airtime"), TEXT("Distance"), TEXT("BackRoll"), TEXT("AirPeak") }));
	TestEqual(TEXT("A goal is reported once"), Tracker.TakeNewlyMet().Num(), 0);
	TestFalse(TEXT("One rotation is not two"), Tracker.IsMet(TEXT("Rotation")));
	TestEqual(TEXT("Two clean landings in the row"), Tracker.FindState(TEXT("CleanRow"))->Value, 2.0f);

	// A crash breaks the row of clean landings.
	Tracker.AddJump(Crash(3, 2.0f, 60.0f), NoTelemetry);
	TestEqual(TEXT("A crash resets the row"), Tracker.FindState(TEXT("CleanRow"))->Value, 0.0f);

	// A grab held 1.6 s on a double back roll, 4 m: the grab, the rotation, the third jump over 3 m and 15 m of height.
	FJumpRecord Grabbed = Jump(4, 4.0f, 80.0f, TEXT("double back roll indy"), 40.0f);
	Grabbed.Inversions = { ETrickInversion::BackRoll, ETrickInversion::BackRoll };
	Grabbed.bRotationTracked = true;
	Grabbed.Grabs = { Grab(ETrickHand::Back, ETrickGrabZone::ToeEdge, 1.6f) };
	Tracker.AddJump(Grabbed, NoTelemetry);
	TestEqual(TEXT("The grabbed double banks the grab, the rotation, the count and the sum"), Tracker.TakeNewlyMet(),
		TArray<FName>({ TEXT("GrabHold"), TEXT("Rotation"), TEXT("Over3"), TEXT("HeightSum") }));
	TestEqual(TEXT("One clean landing since the crash"), Tracker.FindState(TEXT("CleanRow"))->Value, 1.0f);

	// A sketchy landing breaks the row too; then three clean ones bank it.
	FJumpRecord Sketchy = Jump(5, 2.0f, 100.0f);
	Sketchy.Grade = ELandingGrade::Sketchy;
	Tracker.AddJump(Sketchy, NoTelemetry);
	TestEqual(TEXT("A sketchy landing resets the row"), Tracker.FindState(TEXT("CleanRow"))->Value, 0.0f);
	Tracker.AddJump(Jump(6, 2.0f, 120.0f), NoTelemetry);
	Tracker.AddJump(Jump(7, 2.0f, 140.0f), NoTelemetry);
	TestEqual(TEXT("Two clean landings are not three"), Tracker.TakeNewlyMet().Num(), 0);
	Tracker.AddJump(Jump(8, 2.0f, 160.0f), NoTelemetry);
	TestEqual(TEXT("The third clean landing in a row banks it"), Tracker.TakeNewlyMet(), TArray<FName>({ TEXT("CleanRow") }));

	TestFalse(TEXT("A goal whose feature is not built is never met"), Tracker.IsMet(TEXT("Kicker")));
	TestNull(TEXT("A goal the session does not have has no state"), Tracker.FindState(TEXT("Nope")));

	// A new run starts every goal unmet: banking across runs is the save's job.
	Tracker.Begin(Session, NoTelemetry, Data);
	TestFalse(TEXT("A new run starts unmet"), Tracker.IsMet(TEXT("Height")));
	TestEqual(TEXT("and with no jumps"), Tracker.GetStats().Jumps, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerAggregateGoals, "KiteSurf.Career.AggregateGoals", CareerTest::Flags)

bool FKiteSurfCareerAggregateGoals::RunTest(const FString& Parameters)
{
	using namespace CareerTest;
	using ET = ECareerTier;
	using EG = ECareerGoalType;
	FCareerData Data = MakeSeason();
	FCareerRivalRecord Clip;
	Clip.Id = TEXT("Brock.T1");
	Clip.StopId = TEXT("A");
	Clip.SessionId = TEXT("A1");
	Clip.Value = 75.0f;
	Data.RivalRecords.Add(Clip);

	FLessonObjective Hold;
	Hold.Metric = ELessonMetric::SpeedHeld;
	Hold.Min = 7.7f; // 15 kn
	Hold.WindowSeconds = 10.0f;

	FCareerGoal NoRecord = CareerGoals::BeatRival(TEXT("BeatNobody"), Txt(TEXT("Beat nobody")), TEXT("Brock.Missing"));

	const FCareerSessionDef Session = OneSession({
		CareerGoals::Aggregate(TEXT("Clip"), Txt(TEXT("A 40-point jump")), ET::Solid, EG::ClipScore, 40.0f),
		CareerGoals::Aggregate(TEXT("Total"), Txt(TEXT("Best three over 60")), ET::Sick, EG::SessionScore, 60.0f),
		CareerGoals::BeatRival(TEXT("BeatBrock"), Txt(TEXT("Beat Brock's clip")), TEXT("Brock.T1")),
		NoRecord,
		CareerGoals::Aggregate(TEXT("Tricks"), Txt(TEXT("Three different tricks")), ET::WarmUp, EG::DistinctTricks, 3.0f),
		CareerGoals::Aggregate(TEXT("Grabs"), Txt(TEXT("Two different grabs")), ET::Sick, EG::DistinctGrabs, 2.0f),
		CareerGoals::Aggregate(TEXT("Line"), Txt(TEXT("A line of three")), ET::Solid, EG::LineLength, 3.0f),
		CareerGoals::Aggregate(TEXT("LineScore"), Txt(TEXT("A 70-point line")), ET::Sick, EG::LineScore, 70.0f),
		CareerGoals::Aggregate(TEXT("Speed"), Txt(TEXT("Hit 22 kn")), ET::WarmUp, EG::PeakSpeed, 22.0f),
		CareerGoals::Aggregate(TEXT("Upwind"), Txt(TEXT("Gain 30 m upwind")), ET::WarmUp, EG::UpwindNet, 30.0f),
		CareerGoals::Aggregate(TEXT("Downloops"), Txt(TEXT("Three downloops")), ET::WarmUp, EG::WaterLoops, 3.0f),
		CareerGoals::Aggregate(TEXT("Loops"), Txt(TEXT("Three loops in one battery")), ET::Sick, EG::AirLoops, 3.0f),
		CareerGoals::Objective(TEXT("Hold"), Txt(TEXT("Hold 15 kn for 10 s")), ET::WarmUp, Hold) });

	FLessonTelemetry Telemetry;
	Telemetry.Add(Sample(0.0f, 5.0f, 100.0f));
	FCareerGoalTracker Tracker;
	Tracker.Begin(Session, Telemetry, Data);

	// Speed and upwind ground: 10 m/s is 19.4 kn, 11.5 m/s is 22.4 kn.
	float Time = 0.0f;
	auto Ride = [&](float Seconds, float SpeedMS, float UpwindPerSecondM)
	{
		const float End = Time + Seconds;
		float Upwind = Telemetry.Latest().UpwindM;
		while (Time < End - 0.001f)
		{
			Time += 0.1f;
			Upwind += UpwindPerSecondM * 0.1f;
			Telemetry.Add(Sample(Time, SpeedMS, Upwind));
			Tracker.Update(Telemetry);
		}
	};
	Ride(9.0f, 10.0f, 1.0f);
	TestEqual(TEXT("19 kn for 9 s meets neither speed goal"), Tracker.TakeNewlyMet().Num(), 0);
	TestNearlyEqual(TEXT("The hold shows its progress"), Tracker.FindState(TEXT("Hold"))->Progress, 0.9f, 0.03f);
	Ride(1.5f, 3.0f, 0.0f);
	TestNearlyEqual(TEXT("Dropping under 15 kn empties the hold"), Tracker.FindState(TEXT("Hold"))->Progress, 0.0f, 0.001f);
	Ride(2.0f, 11.5f, 1.0f);
	TestEqual(TEXT("22.4 kn banks the peak speed goal"), Tracker.TakeNewlyMet(), TArray<FName>({ TEXT("Speed") }));
	Ride(8.5f, 9.0f, 2.5f);
	TestEqual(TEXT("10 s over 15 kn banks the hold, and 30 m upwind of the start the upwind goal"), Tracker.TakeNewlyMet(),
		TArray<FName>({ TEXT("Upwind"), TEXT("Hold") }));
	TestTrue(TEXT("Net upwind is measured from where the run started (m)"), Tracker.GetStats().GetUpwindNetM() >= 30.0f && Tracker.GetStats().StartUpwindM == 100.0f);

	// Loops on the water.
	FKiteLoopRecord Water;
	Water.bCompleted = true;
	Tracker.AddWaterLoop(Water);
	Tracker.AddWaterLoop(Water);
	TestEqual(TEXT("Two downloops are not three"), Tracker.TakeNewlyMet().Num(), 0);
	TestNearlyEqual(TEXT("with the count showing"), Tracker.FindState(TEXT("Downloops"))->Value, 2.0f, 0.001f);
	Tracker.AddWaterLoop(Water);
	TestEqual(TEXT("The third banks it"), Tracker.TakeNewlyMet(), TArray<FName>({ TEXT("Downloops") }));

	// Jumps: clip score, tricks, grabs, the line, loops.
	FJumpRecord First = Jump(0, 3.0f, 30.0f, TEXT("back roll"), 25.0f);
	First.Grabs = { Grab(ETrickHand::Back, ETrickGrabZone::Tail, 0.6f) };
	Tracker.AddJump(First, Telemetry); // lands at 32
	TestEqual(TEXT("A 25-point jump banks nothing here"), Tracker.TakeNewlyMet().Num(), 0);
	FJumpRecord Second = Jump(1, 3.0f, 36.0f, TEXT("back roll"), 30.0f);
	Second.Grabs = { Grab(ETrickHand::Front, ETrickGrabZone::Nose, 0.6f) };
	Second.Loops = { AirLoop(false) };
	Tracker.AddJump(Second, Telemetry); // lands at 38
	TestEqual(TEXT("A second grab banks the grabs goal; the same trick twice is one trick"), Tracker.TakeNewlyMet(), TArray<FName>({ TEXT("Grabs") }));
	TestEqual(TEXT("Tricks so far"), Tracker.FindState(TEXT("Tricks"))->Value, 1.0f);
	FJumpRecord Third = Jump(2, 12.0f, 42.0f, TEXT("megaloop"), 45.0f, 5.0f);
	Third.Loops = { AirLoop(true) };
	Tracker.AddJump(Third, Telemetry); // lands at 47: a line of three scoring (25 + 30 + 45) x 1.2 = 120
	TestEqual(TEXT("The megaloop banks the clip, the line, its score and three loops (one plain, one double)"), Tracker.TakeNewlyMet(),
		TArray<FName>({ TEXT("Clip"), TEXT("Line"), TEXT("LineScore"), TEXT("Loops") }));
	Tracker.AddJump(Jump(3, 2.0f, 70.0f, TEXT("front roll"), 12.0f), Telemetry);
	TestEqual(TEXT("A third different trick banks the variety goal"), Tracker.TakeNewlyMet(), TArray<FName>({ TEXT("Tricks") }));

	// The session score, and the rival's clip: matched is not beaten.
	Tracker.SetSessionScore(59.0f);
	TestEqual(TEXT("59 points is under both bars"), Tracker.TakeNewlyMet().Num(), 0);
	Tracker.SetSessionScore(75.0f);
	TestEqual(TEXT("75 points reaches 60 but only matches Brock's 75"), Tracker.TakeNewlyMet(), TArray<FName>({ TEXT("Total") }));
	TestNearlyEqual(TEXT("The rival goal's target is the record"), Tracker.FindState(TEXT("BeatBrock"))->Target, 75.0f, 0.001f);
	Tracker.SetSessionScore(75.5f);
	TestEqual(TEXT("75.5 beats him"), Tracker.TakeNewlyMet(), TArray<FName>({ TEXT("BeatBrock") }));
	Tracker.SetSessionScore(500.0f);
	TestFalse(TEXT("A goal naming a record the data does not have is never met"), Tracker.IsMet(TEXT("BeatNobody")));

	// The pure evaluator agrees with the tracker.
	float Value = 0.0f;
	float Target = 0.0f;
	TestTrue(TEXT("EvaluateAggregate: the line"), CareerGoals::EvaluateAggregate(Session.Goals[6], Tracker.GetStats(), Data, Value, Target));
	TestEqual(TEXT("its value"), Value, 3.0f);
	FCareerRunStats Empty;
	TestFalse(TEXT("EvaluateAggregate: an empty run meets nothing"), CareerGoals::EvaluateAggregate(Session.Goals[6], Empty, Data, Value, Target));
	TestFalse(TEXT("EvaluateAggregate: an objective goal is not an aggregate"), CareerGoals::EvaluateAggregate(Session.Goals[12], Tracker.GetStats(), Data, Value, Target));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerMirrorLagoonGoals, "KiteSurf.Career.MirrorLagoonGoalsOnSyntheticRuns", CareerTest::Flags)

bool FKiteSurfCareerMirrorLagoonGoals::RunTest(const FString& Parameters)
{
	using namespace CareerTest;
	const FCareerData& Data = CareerCatalog::Get();
	const FLessonTelemetry NoTelemetry;
	FCareerGoalTracker Tracker;

	/** A landed jump named and keyed as the game names its signature. */
	auto Named = [](FJumpRecord R)
	{
		const FTrickSignature Signature = TrickRecognition::SignatureFromJump(R);
		R.TrickName = TrickNaming::Name(Signature);
		R.FamilyKey = TrickNaming::FamilyKey(Signature);
		return R;
	};

	// Session 1: something with a grab.
	Tracker.Begin(*Data.FindSession(TEXT("ML1")), NoTelemetry);
	FJumpRecord Indy = Jump(0, 3.2f, 10.0f);
	Indy.Grabs = { Grab(ETrickHand::Back, ETrickGrabZone::ToeEdge, 0.5f) };
	Tracker.AddJump(Named(Indy), NoTelemetry);
	TestEqual(TEXT("ML1: a 3.2 m jump with a short grab banks both Warm-up goals"), Tracker.TakeNewlyMet(),
		TArray<FName>({ TEXT("ML1.Jump3"), TEXT("ML1.AnyGrab") }));
	FJumpRecord Tail = Jump(1, 2.0f, 30.0f);
	Tail.Grabs = { Grab(ETrickHand::Back, ETrickGrabZone::Tail, 1.6f) };
	Tracker.AddJump(Named(Tail), NoTelemetry);
	TestEqual(TEXT("ML1: a grab held 1.6 s banks the Solid goal"), Tracker.TakeNewlyMet(), TArray<FName>({ TEXT("ML1.GrabHold") }));
	FJumpRecord Nose = Jump(2, 2.0f, 50.0f);
	Nose.Grabs = { Grab(ETrickHand::Front, ETrickGrabZone::Nose, 0.4f) };
	Tracker.AddJump(Named(Nose), NoTelemetry);
	TestEqual(TEXT("ML1: the third different grab banks the Sick goal"), Tracker.TakeNewlyMet(), TArray<FName>({ TEXT("ML1.ThreeGrabs") }));

	// Session 2: upside down. The jump transition reads the heading from telemetry, so it stays open here.
	Tracker.Begin(*Data.FindSession(TEXT("ML2")), NoTelemetry);
	FJumpRecord Back = Jump(0, 3.0f, 10.0f);
	Back.bRotationTracked = true;
	Back.Inversions = { ETrickInversion::BackRoll };
	Tracker.AddJump(Named(Back), NoTelemetry);
	TestEqual(TEXT("ML2: a back roll"), Tracker.TakeNewlyMet(), TArray<FName>({ TEXT("ML2.BackRoll") }));
	FJumpRecord Front = Jump(1, 3.0f, 30.0f);
	Front.bRotationTracked = true;
	Front.Inversions = { ETrickInversion::FrontRoll };
	Tracker.AddJump(Named(Front), NoTelemetry);
	TestEqual(TEXT("ML2: a front roll"), Tracker.TakeNewlyMet(), TArray<FName>({ TEXT("ML2.FrontRoll") }));
	FJumpRecord Double = Jump(2, 5.0f, 50.0f);
	Double.bRotationTracked = true;
	Double.Inversions = { ETrickInversion::BackRoll, ETrickInversion::BackRoll };
	Tracker.AddJump(Named(Double), NoTelemetry);
	TestEqual(TEXT("ML2: a double back roll"), Tracker.TakeNewlyMet(), TArray<FName>({ TEXT("ML2.DoubleBackRoll") }));
	TestFalse(TEXT("ML2: no telemetry, no jump transition"), Tracker.IsMet(TEXT("ML2.Transition")));

	// Session 3: Coco's list.
	Tracker.Begin(*Data.FindSession(TEXT("ML3")), NoTelemetry);
	FJumpRecord J0 = Named(Back);
	J0.Index = 0;
	FJumpRecord J1 = Named(Front);
	J1.Index = 1;
	J1.TakeoffTimeSeconds = 16.0f;
	J1.LandingTimeSeconds = 18.0f;
	FJumpRecord J2 = Named(Indy);
	J2.Index = 2;
	J2.TakeoffTimeSeconds = 22.0f;
	J2.LandingTimeSeconds = 24.0f;
	Tracker.AddJump(J0, NoTelemetry);
	Tracker.AddJump(J1, NoTelemetry);
	Tracker.AddJump(J2, NoTelemetry);
	TestEqual(TEXT("ML3: three different tricks in a row are also a line of three"), Tracker.TakeNewlyMet(),
		TArray<FName>({ TEXT("ML3.ThreeTricks"), TEXT("ML3.LineOfThree") }));
	const FCareerRivalRecord* Clip = Data.FindRivalRecord(TEXT("Brock.ML3"));
	const float Club = Data.FindStop(CareerCatalog::MirrorLagoon)->Challenge.Target;
	if (TestNotNull(TEXT("Brock's ML3 clip"), Clip))
	{
		Tracker.SetSessionScore(Club);
		TestEqual(TEXT("ML3: the club's score reached"), Tracker.TakeNewlyMet(), TArray<FName>({ TEXT("ML3.ClubScore") }));
		Tracker.SetSessionScore(Clip->Value + 0.5f);
		TestEqual(TEXT("ML3: Brock's clip beaten"), Tracker.TakeNewlyMet(), TArray<FName>({ TEXT("ML3.BeatBrock") }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerFollowers, "KiteSurf.Career.FollowersAreAFunctionOfTheSave", CareerTest::Flags)

bool FKiteSurfCareerFollowers::RunTest(const FString& Parameters)
{
	using namespace CareerTest;
	const FCareerData Data = MakeSeason();
	FCareerSave Save;
	TestEqual(TEXT("A new save has no followers"), CareerRules::Followers(Save, Data), 0);
	TestEqual(TEXT("and the first tier"), CareerRules::TierFor(0, Data)->Id, FName(TEXT("Nobody")));

	// Goals: 100, 250 and 600 by tier, once each.
	TestTrue(TEXT("A goal banks"), CareerRules::BankGoal(Save, TEXT("A1.G0"), Data));
	TestEqual(TEXT("Warm-up: 100"), CareerRules::Followers(Save, Data), 100);
	TestFalse(TEXT("Banking it again changes nothing"), CareerRules::BankGoal(Save, TEXT("A1.G0"), Data));
	TestEqual(TEXT("and pays nothing"), CareerRules::Followers(Save, Data), 100);
	CareerRules::BankGoal(Save, TEXT("A1.G1"), Data);
	CareerRules::BankGoal(Save, TEXT("A2.G2"), Data);
	TestEqual(TEXT("Solid 250 and Sick 600 on top"), CareerRules::Followers(Save, Data), 950);
	TestEqual(TEXT("500 followers: local hero"), CareerRules::TierFor(CareerRules::Followers(Save, Data), Data)->Id, FName(TEXT("Hero")));
	TestEqual(TEXT("with the next tier named"), CareerRules::NextTier(950, Data)->Id, FName(TEXT("Pro")));
	TestNull(TEXT("and none after the top"), CareerRules::NextTier(5000, Data));
	TestEqual(TEXT("499 is still nobody"), CareerRules::TierFor(499, Data)->Id, FName(TEXT("Nobody")));
	TestEqual(TEXT("500 is the hero"), CareerRules::TierFor(500, Data)->Id, FName(TEXT("Hero")));

	// Sessions: best run score x 10; replaying pays only for improvement.
	TestTrue(TEXT("A first run raises the best"), CareerRules::RecordRun(Save, TEXT("A1"), 12.5f, Data));
	TestEqual(TEXT("12.5 points: 125 followers"), CareerRules::Followers(Save, Data), 1075);
	TestFalse(TEXT("A worse run does not"), CareerRules::RecordRun(Save, TEXT("A1"), 8.0f, Data));
	TestEqual(TEXT("and pays nothing"), CareerRules::Followers(Save, Data), 1075);
	TestEqual(TEXT("but counts as an attempt"), Save.FindStop(TEXT("A"))->FindSession(TEXT("A1"))->Attempts, 2);
	CareerRules::RecordRun(Save, TEXT("A1"), 20.0f, Data);
	CareerRules::RecordRun(Save, TEXT("A2"), 30.0f, Data);
	TestEqual(TEXT("Bests of 20 and 30: 500 followers"), CareerRules::Followers(Save, Data), 950 + 500);
	TestEqual(TEXT("The last session is remembered"), Save.LastSession, FName(TEXT("A2")));

	// The stamp, the rival record and, after the crown, the rematch.
	TestTrue(TEXT("60 points earns A's stamp"), CareerRules::RecordChallenge(Save, TEXT("A"), 60.0f, Data));
	TestEqual(TEXT("1,000 for the stamp"), CareerRules::Followers(Save, Data), 2450);
	TestFalse(TEXT("A worse result changes nothing"), CareerRules::RecordChallenge(Save, TEXT("A"), 40.0f, Data));
	TestTrue(TEXT("nor takes the stamp away"), Save.FindStop(TEXT("A"))->bStamp && Save.FindStop(TEXT("A"))->ChallengeBest == 60.0f);
	CareerRules::RecordChallenge(Save, TEXT("A"), 80.0f, Data);
	TestFalse(TEXT("Matching Brock's 80 is not beating it"), Save.FindStop(TEXT("A"))->bRivalBeaten);
	CareerRules::RecordChallenge(Save, TEXT("A"), 105.0f, Data);
	TestTrue(TEXT("105 beats it"), Save.FindStop(TEXT("A"))->bRivalBeaten);
	TestFalse(TEXT("but there is no rematch before the crown"), Save.FindStop(TEXT("A"))->bRematchBeaten);
	TestEqual(TEXT("1,500 for the record"), CareerRules::Followers(Save, Data), 3950);
	Save.Finale.bCrown = true;
	CareerRules::RecordChallenge(Save, TEXT("A"), 105.0f, Data);
	TestTrue(TEXT("With the crown, 105 beats the rematch record of 100"), Save.FindStop(TEXT("A"))->bRematchBeaten);
	TestEqual(TEXT("1,500 more"), CareerRules::Followers(Save, Data), 5450);

	// Tips passed.
	TestEqual(TEXT("50 per shack tip passed"), CareerRules::Followers(Save, Data, 3), 5600);

	// A course time: lower is better.
	FCareerSave Timed;
	TestTrue(TEXT("A slow course time is still a best"), CareerRules::RecordChallenge(Timed, TEXT("C"), 140.0f, Data));
	TestFalse(TEXT("but no stamp"), Timed.FindStop(TEXT("C"))->bStamp);
	CareerRules::RecordChallenge(Timed, TEXT("C"), 118.0f, Data);
	TestTrue(TEXT("118 s is inside the 120 s mark: the stamp"), Timed.FindStop(TEXT("C"))->bStamp);
	TestFalse(TEXT("Brock's 90 s stands"), Timed.FindStop(TEXT("C"))->bRivalBeaten);
	CareerRules::RecordChallenge(Timed, TEXT("C"), 89.0f, Data);
	TestTrue(TEXT("89 s beats it"), Timed.FindStop(TEXT("C"))->bRivalBeaten);
	TestNearlyEqual(TEXT("The best time is the lowest (s)"), Timed.FindStop(TEXT("C"))->ChallengeBest, 89.0f, 0.001f);
	TestFalse(TEXT("A slower time afterwards changes nothing"), CareerRules::RecordChallenge(Timed, TEXT("C"), 100.0f, Data));

	// Nothing is stored: the same save gives the same number, and a copy too.
	const FCareerSave Copy = Save;
	TestEqual(TEXT("Followers come from the save alone"), CareerRules::Followers(Copy, Data, 3), CareerRules::Followers(Save, Data, 3));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerRoad, "KiteSurf.Career.RoadOpensByGoalsAndStamps", CareerTest::Flags)

bool FKiteSurfCareerRoad::RunTest(const FString& Parameters)
{
	using namespace CareerTest;
	FCareerData Data = MakeSeason();
	FCareerSave Save;
	TestEqual(TEXT("The road is the playable stops in order"), CareerRules::Road(Data), TArray<FName>({ TEXT("A"), TEXT("B"), TEXT("C"), TEXT("F") }));
	TestEqual(TEXT("The finale needs all stamps but one"), CareerRules::StampsForFinale(Data), 2);

	TestTrue(TEXT("The first stop is open on a new save"), CareerRules::IsStopOpen(Save, TEXT("A"), Data));
	TestFalse(TEXT("The second is not"), CareerRules::IsStopOpen(Save, TEXT("B"), Data));
	TestFalse(TEXT("nor the finale"), CareerRules::IsStopOpen(Save, TEXT("F"), Data));
	TestFalse(TEXT("nor a stop that does not exist"), CareerRules::IsStopOpen(Save, TEXT("Z"), Data));
	TestFalse(TEXT("The challenge waits for five goals"), CareerRules::IsChallengeOpen(Save, TEXT("A"), Data));
	TestEqual(TEXT("CONTINUE goes to the first stop"), CareerRules::ContinueStop(Save, Data), FName(TEXT("A")));
	TestEqual(TEXT("Nothing is done"), CareerRules::Completion(Save, Data), 0.0f);

	for (const TCHAR* Goal : { TEXT("A1.G0"), TEXT("A1.G1"), TEXT("A1.G2"), TEXT("A2.G0") })
	{
		CareerRules::BankGoal(Save, Goal, Data);
	}
	TestEqual(TEXT("Four goals banked at A"), CareerRules::GoalsBanked(Save, TEXT("A"), Data), 4);
	TestFalse(TEXT("Four goals do not open B"), CareerRules::IsStopOpen(Save, TEXT("B"), Data));
	CareerRules::BankGoal(Save, TEXT("A2.G1"), Data);
	TestTrue(TEXT("The fifth opens B"), CareerRules::IsStopOpen(Save, TEXT("B"), Data));
	TestTrue(TEXT("and A's challenge"), CareerRules::IsChallengeOpen(Save, TEXT("A"), Data));
	TestFalse(TEXT("but not C"), CareerRules::IsStopOpen(Save, TEXT("C"), Data));
	TestFalse(TEXT("and B's challenge waits for B's own goals"), CareerRules::IsChallengeOpen(Save, TEXT("B"), Data));
	TestEqual(TEXT("CONTINUE goes to the furthest open stop"), CareerRules::ContinueStop(Save, Data), FName(TEXT("B")));
	CareerRules::RecordRun(Save, TEXT("A1"), 5.0f, Data);
	TestEqual(TEXT("or to the stop last played"), CareerRules::ContinueStop(Save, Data), FName(TEXT("A")));
	TestNearlyEqual(TEXT("Five of 18 goals, 3 stamps and the crown"), CareerRules::Completion(Save, Data), 5.0f / 22.0f, 0.0001f);

	// Stamps do not gate the road; the finale needs all but one of them.
	for (const TCHAR* Goal : { TEXT("B1.G0"), TEXT("B1.G1"), TEXT("B1.G2"), TEXT("B2.G0"), TEXT("B2.G1") })
	{
		CareerRules::BankGoal(Save, Goal, Data);
	}
	TestTrue(TEXT("C opens with five goals at B and no stamp anywhere"), CareerRules::IsStopOpen(Save, TEXT("C"), Data));
	CareerRules::RecordChallenge(Save, TEXT("A"), 55.0f, Data);
	TestEqual(TEXT("One stamp"), CareerRules::Stamps(Save, Data), 1);
	TestFalse(TEXT("One stamp does not open the finale"), CareerRules::IsStopOpen(Save, TEXT("F"), Data));
	CareerRules::RecordChallenge(Save, TEXT("B"), 55.0f, Data);
	TestTrue(TEXT("Two of three do: the player who cannot do C's challenge still reaches it"), CareerRules::IsStopOpen(Save, TEXT("F"), Data));
	TestTrue(TEXT("The finale is its own challenge"), CareerRules::IsChallengeOpen(Save, TEXT("F"), Data));

	// The cut line: a stop whose map does not exist is not on the road, and the stop after it follows the one before.
	FCareerData Cut = Data;
	Cut.Stops[1].bMapExists = false;
	TestEqual(TEXT("Without B's map the road is A, C, F"), CareerRules::Road(Cut), TArray<FName>({ TEXT("A"), TEXT("C"), TEXT("F") }));
	TestEqual(TEXT("and the finale needs one stamp"), CareerRules::StampsForFinale(Cut), 1);
	FCareerSave CutSave;
	TestFalse(TEXT("B cannot be played"), CareerRules::IsStopOpen(CutSave, TEXT("B"), Cut));
	TestFalse(TEXT("C waits for A"), CareerRules::IsStopOpen(CutSave, TEXT("C"), Cut));
	for (const TCHAR* Goal : { TEXT("A1.G0"), TEXT("A1.G1"), TEXT("A1.G2"), TEXT("A2.G0"), TEXT("A2.G1") })
	{
		CareerRules::BankGoal(CutSave, Goal, Cut);
	}
	TestTrue(TEXT("and opens with five goals at A"), CareerRules::IsStopOpen(CutSave, TEXT("C"), Cut));

	// Nothing ever locks again: a stop once visited stays open.
	FCareerSave Visited;
	CareerRules::VisitStop(Visited, TEXT("C"), Data);
	TestTrue(TEXT("A visited stop stays open"), CareerRules::IsStopOpen(Visited, TEXT("C"), Data));
	TestFalse(TEXT("VisitStop refuses a stop the data does not have"), CareerRules::VisitStop(Visited, TEXT("Z"), Data));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerUnlocks, "KiteSurf.Career.UnlocksAreAFunctionOfTheSave", CareerTest::Flags)

bool FKiteSurfCareerUnlocks::RunTest(const FString& Parameters)
{
	using namespace CareerTest;
	const FCareerData& Data = CareerCatalog::Get();
	const FName Lagoon = CareerCatalog::MirrorLagoon;

	// A new save: the starter set of docs/story.md section 5.
	FCareerSave Save;
	TestTrue(TEXT("Start: the loop kite"), CareerRules::IsKiteModelUnlocked(Save, EKiteModel::Loop, Data));
	TestTrue(TEXT("Start: the boost kite"), CareerRules::IsKiteModelUnlocked(Save, EKiteModel::Boost, Data));
	TestFalse(TEXT("Start: no freestyle kite"), CareerRules::IsKiteModelUnlocked(Save, EKiteModel::Freestyle, Data));
	TestFalse(TEXT("Start: no wave kite"), CareerRules::IsKiteModelUnlocked(Save, EKiteModel::Wave, Data));
	TestTrue(TEXT("Start: the 7 m"), CareerRules::IsKiteSizeUnlocked(Save, 7.0f, Data));
	TestTrue(TEXT("Start: the 9 m"), CareerRules::IsKiteSizeUnlocked(Save, 9.0f, Data));
	TestTrue(TEXT("Start: the 12 m"), CareerRules::IsKiteSizeUnlocked(Save, 12.0f, Data));
	TestFalse(TEXT("Start: no 6 m"), CareerRules::IsKiteSizeUnlocked(Save, 6.0f, Data));
	TestFalse(TEXT("Start: no 14 m"), CareerRules::IsKiteSizeUnlocked(Save, 14.0f, Data));
	TestTrue(TEXT("Start: the 138"), CareerRules::IsBoardUnlocked(Save, EBoardSize::Medium, Data));
	TestFalse(TEXT("Start: no 132"), CareerRules::IsBoardUnlocked(Save, EBoardSize::Small, Data));
	TestFalse(TEXT("Start: no 145"), CareerRules::IsBoardUnlocked(Save, EBoardSize::Large, Data));
	TestTrue(TEXT("Start: Santa"), CareerRules::IsRiderUnlocked(Save, ERiderCharacter::Santa, Data));
	TestTrue(TEXT("Start: the wetsuit rider"), CareerRules::IsRiderUnlocked(Save, ERiderCharacter::Wetsuit, Data));
	TestFalse(TEXT("Start: no robot"), CareerRules::IsRiderUnlocked(Save, ERiderCharacter::Robot, Data));
	TestTrue(TEXT("Start: free ride on open water"), CareerRules::IsFreeRideMapUnlocked(Save, TEXT("L_OpenWater"), Data));
	TestTrue(TEXT("Start: and on the lagoon"), CareerRules::IsFreeRideMapUnlocked(Save, TEXT("L_FlatWater"), Data));
	TestFalse(TEXT("Start: not in the storm"), CareerRules::IsFreeRideMapUnlocked(Save, TEXT("L_StormWater"), Data));
	FCareerWindRange Wind = CareerRules::WindRange(Save, Data);
	TestEqual(TEXT("Start: wind from 12 kn (kn)"), Wind.MinKnots, 12.0f);
	TestEqual(TEXT("Start: to 25 kn (kn)"), Wind.MaxKnots, 25.0f);
	TestTrue(TEXT("The default free ride loadout (9 m loop, 138, 20 kn) is in the starter set"),
		CareerRules::IsKiteSizeUnlocked(Save, UKiteSurfGameInstance::DefaultKiteSizeM2, Data)
		&& CareerRules::IsKiteModelUnlocked(Save, UKiteSurfGameInstance::DefaultKiteModel, Data)
		&& CareerRules::IsBoardUnlocked(Save, UKiteSurfGameInstance::DefaultBoardSize, Data)
		&& UKiteSurfGameInstance::DefaultWindKnots >= Wind.MinKnots && UKiteSurfGameInstance::DefaultWindKnots <= Wind.MaxKnots);
	const int32 StartCount = CareerRules::GrantedUnlocks(Save, Data).Num();

	// The loaner: a stop's default loadout is usable there, owned or not.
	const FCareerStopDef* Reef = Data.FindStop(CareerCatalog::LoopReef);
	if (TestNotNull(TEXT("Loop Reef"), Reef))
	{
		TestFalse(TEXT("The 5 m on the 132 is not owned"), CareerRules::IsKiteSizeUnlocked(Save, Reef->Loadout.KiteSizeM2, Data) || CareerRules::IsBoardUnlocked(Save, Reef->Loadout.Board, Data));
		TestTrue(TEXT("but is usable at Loop Reef"), CareerRules::IsLoadoutUsableAtStop(Save, Reef->Loadout, CareerCatalog::LoopReef, Data));
		TestFalse(TEXT("and not at Mirror Lagoon"), CareerRules::IsLoadoutUsableAtStop(Save, Reef->Loadout, Lagoon, Data));
	}

	// Stamps give gear.
	const FCareerStopDef* LagoonStop = Data.FindStop(Lagoon);
	CareerRules::RecordChallenge(Save, Lagoon, LagoonStop->Challenge.Target, Data);
	TestTrue(TEXT("Reaching the club's score is Mirror Lagoon's stamp"), Save.FindStop(Lagoon)->bStamp);
	TestTrue(TEXT("Mirror Lagoon stamp: the freestyle kite"), CareerRules::IsKiteModelUnlocked(Save, EKiteModel::Freestyle, Data));
	TestTrue(TEXT("Mirror Lagoon stamp: the 132"), CareerRules::IsBoardUnlocked(Save, EBoardSize::Small, Data));
	TestFalse(TEXT("but not the 145, which is Shack Bay's"), CareerRules::IsBoardUnlocked(Save, EBoardSize::Large, Data));
	// The stamp's 1,000 followers also reach the first sponsor tier, which gives two looks.
	const TArray<FName> AfterStamp = CareerRules::GrantedUnlocks(Save, Data);
	TestEqual(TEXT("Two pieces of gear and the local hero's two looks more than at the start"), AfterStamp.Num(), StartCount + 4);
	TestTrue(TEXT("The looks come from the tier"), AfterStamp.Contains(FName(TEXT("LocalHero.SunriseKite"))) && !AfterStamp.Contains(FName(TEXT("FlowRider.LimeKite"))));
	const FCareerUnlock* Wave = CareerRules::FindKiteModelUnlock(EKiteModel::Wave, Data);
	TestTrue(TEXT("The wave kite's lock names its source: the Tradewind Channel stamp"),
		Wave && Wave->Source == ECareerUnlockSource::Stamp && Wave->SourceId == CareerCatalog::TradewindChannel);

	FCareerSave Channel;
	Channel.FindOrAddStop(CareerCatalog::TradewindChannel).bStamp = true;
	Wind = CareerRules::WindRange(Channel, Data);
	TestTrue(TEXT("Tradewind Channel stamp: wind to 35 kn, the 5 and 6 m, the wave kite"), Wind.MinKnots == 12.0f && Wind.MaxKnots == 35.0f
		&& CareerRules::IsKiteSizeUnlocked(Channel, 5.0f, Data) && CareerRules::IsKiteSizeUnlocked(Channel, 6.0f, Data)
		&& !CareerRules::IsKiteSizeUnlocked(Channel, 4.0f, Data) && CareerRules::IsKiteModelUnlocked(Channel, EKiteModel::Wave, Data));
	Channel.FindOrAddStop(CareerCatalog::ShackBay).bStamp = true;
	Wind = CareerRules::WindRange(Channel, Data);
	TestTrue(TEXT("Shack Bay stamp: wind down to 8 kn, the 14 and 17 m but no 15 m, the 145"), Wind.MinKnots == 8.0f && Wind.MaxKnots == 35.0f
		&& CareerRules::IsKiteSizeUnlocked(Channel, 14.0f, Data) && CareerRules::IsKiteSizeUnlocked(Channel, 17.0f, Data)
		&& !CareerRules::IsKiteSizeUnlocked(Channel, 15.0f, Data) && CareerRules::IsBoardUnlocked(Channel, EBoardSize::Large, Data));
	Channel.FindOrAddStop(CareerCatalog::LoopReef).bStamp = true;
	TestTrue(TEXT("Loop Reef stamp: the 4 m and GL-9"), CareerRules::IsKiteSizeUnlocked(Channel, 4.0f, Data) && CareerRules::IsRiderUnlocked(Channel, ERiderCharacter::Robot, Data));

	// Visiting a stop opens its map; the storm is the crown's.
	FCareerSave Visitor;
	CareerRules::VisitStop(Visitor, CareerCatalog::Stormbreak, Data);
	TestFalse(TEXT("Visiting Stormbreak does not open storm free ride"), CareerRules::IsFreeRideMapUnlocked(Visitor, TEXT("L_StormWater"), Data));
	TestFalse(TEXT("Pier Point's map is locked before a visit"), CareerRules::IsFreeRideMapUnlocked(Visitor, TEXT("L_PierPoint"), Data));
	CareerRules::VisitStop(Visitor, CareerCatalog::PierPoint, Data);
	TestTrue(TEXT("and open after one"), CareerRules::IsFreeRideMapUnlocked(Visitor, TEXT("L_PierPoint"), Data));
	Visitor.Finale.bCrown = true;
	Wind = CareerRules::WindRange(Visitor, Data);
	TestTrue(TEXT("The crown: storm free ride, wind to 90 kn, the 2 and 3 m"), CareerRules::IsFreeRideMapUnlocked(Visitor, TEXT("L_StormWater"), Data)
		&& Wind.MaxKnots == 90.0f && CareerRules::IsKiteSizeUnlocked(Visitor, 2.0f, Data) && CareerRules::IsKiteSizeUnlocked(Visitor, 3.0f, Data));

	// Tiers give looks, by followers.
	const FCareerData Season = MakeSeason();
	FCareerSave Fan;
	const FCareerUnlock* Look = Season.Unlocks.FindByPredicate([](const FCareerUnlock& U) { return U.Id == FName(TEXT("Hero.Look")); });
	TestFalse(TEXT("A tier's look is locked at 0 followers"), CareerRules::IsGranted(*Look, Fan, Season));
	TestTrue(TEXT("Ten tips passed are 500 followers: the look"), CareerRules::IsGranted(*Look, Fan, Season, 10));
	CareerRules::BankGoal(Fan, TEXT("A1.G2"), Season);
	TestTrue(TEXT("A Sick goal's 600 followers reach the tier too"), CareerRules::IsGranted(*Look, Fan, Season));
	TestFalse(TEXT("B's map waits for a visit"), CareerRules::IsFreeRideMapUnlocked(Fan, TEXT("L_B"), Season));

	// UNLOCK EVERYTHING: everything, with no progress given or taken, and back again.
	FCareerSave Toggle;
	CareerRules::BankGoal(Toggle, TEXT("ML1.Jump3"), Data);
	const int32 FollowersBefore = CareerRules::Followers(Toggle, Data);
	Toggle.bUnlockAll = true;
	Wind = CareerRules::WindRange(Toggle, Data);
	TestTrue(TEXT("UNLOCK EVERYTHING opens every kite, size, board, rider, spot and wind"),
		CareerRules::IsKiteModelUnlocked(Toggle, EKiteModel::Wave, Data) && CareerRules::IsKiteSizeUnlocked(Toggle, 2.0f, Data)
		&& CareerRules::IsKiteSizeUnlocked(Toggle, 15.0f, Data) && CareerRules::IsBoardUnlocked(Toggle, EBoardSize::Large, Data)
		&& CareerRules::IsRiderUnlocked(Toggle, ERiderCharacter::Robot, Data) && CareerRules::IsFreeRideMapUnlocked(Toggle, TEXT("L_StormWater"), Data)
		&& Wind.MinKnots == KiteGear::MinWindKnots && Wind.MaxKnots == KiteGear::MaxWindKnots);
	TestEqual(TEXT("and every unlock in the data"), CareerRules::GrantedUnlocks(Toggle, Data).Num(), Data.Unlocks.Num());
	TestEqual(TEXT("It gives no followers"), CareerRules::Followers(Toggle, Data), FollowersBefore);
	TestFalse(TEXT("and opens no stop: the road is earned"), CareerRules::IsStopOpen(Toggle, CareerCatalog::Stormbreak, Data));
	Toggle.bUnlockAll = false;
	TestFalse(TEXT("Switched off, the locks are back"), CareerRules::IsKiteModelUnlocked(Toggle, EKiteModel::Wave, Data));
	TestTrue(TEXT("and the progress is as it was"), CareerRules::IsGoalBanked(Toggle, TEXT("ML1.Jump3"), Data) && CareerRules::Followers(Toggle, Data) == FollowersBefore);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerSaveRoundTrip, "KiteSurf.Career.SaveRoundTrip", CareerTest::Flags)

bool FKiteSurfCareerSaveRoundTrip::RunTest(const FString& Parameters)
{
	using namespace CareerTest;
	const FCareerData& Data = CareerCatalog::Get();
	const FCareerSave Career = MakeCareer();
	TestTrue(TEXT("The test career has a stamp and a beaten record"), Career.FindStop(CareerCatalog::MirrorLagoon)->bStamp && Career.FindStop(CareerCatalog::MirrorLagoon)->bRivalBeaten);
	const int32 Followers = CareerRules::Followers(Career, Data);
	// 100 + 100 + 600 for the goals, (31.5 + 64.25) x 10 = 957 for the runs, 1,000 and 1,500.
	TestEqual(TEXT("Its followers"), Followers, 800 + 957 + 2500);

	// Through memory, as the save system serialises it.
	UKiteSurfSaveGame* Save = NewObject<UKiteSurfSaveGame>();
	Save->SaveVersion = UKiteSurfSaveGame::CurrentVersion;
	Save->Career = Career;
	UKiteSurfSaveGame* Loaded = RoundTrip(Save);
	if (!TestNotNull(TEXT("The save loads from memory"), Loaded))
	{
		return false;
	}
	TestTrue(TEXT("Every career field survives the round trip"), CareersEqual(Loaded->Career, Career));
	TestEqual(TEXT("and so the followers"), CareerRules::Followers(Loaded->Career, Data), Followers);
	TestFalse(TEXT("A current save is not grandfathered by loading"), Loaded->MigrateToCurrentVersion() || Loaded->Career.bGrandfathered);

	// Through the subsystem.
	UCareerSubsystem* Subsystem = NewObject<UCareerSubsystem>(NewObject<UKiteSurfGameInstance>());
	Subsystem->SetWriteToDisk(false);
	Subsystem->LoadFromSaveGame(*Loaded);
	TestTrue(TEXT("LoadFromSaveGame takes the career"), CareersEqual(Subsystem->GetSave(), Career));
	TestEqual(TEXT("The subsystem's followers"), Subsystem->GetFollowers(), Followers);
	TestTrue(TEXT("Its banked goals"), Subsystem->IsGoalBanked(TEXT("ML3.BeatBrock")) && !Subsystem->IsGoalBanked(TEXT("ML1.AnyGrab")));
	TestEqual(TEXT("Its goal count at the stop"), Subsystem->GetGoalsBanked(CareerCatalog::MirrorLagoon), 3);
	UKiteSurfSaveGame* Written = NewObject<UKiteSurfSaveGame>();
	Subsystem->WriteToSaveGame(*Written);
	TestTrue(TEXT("WriteToSaveGame writes it back"), CareersEqual(Written->Career, Career));

	// Through the slot on disk (a test slot, never the player's).
	const FString TestSlot = TEXT("CareerAutomationTest");
	TestNotEqual(TEXT("The test slot is not the player's slot"), TestSlot, UKiteSurfSaveGame::DefaultSaveSlot);
	UGameplayStatics::DeleteGameInSlot(TestSlot, UKiteSurfSaveGame::DefaultUserIndex);
	TestTrue(TEXT("The save is written to the test slot"), Written->SaveSettings(TestSlot));
	const UKiteSurfSaveGame* FromDisk = UKiteSurfSaveGame::LoadOrCreateSettings(TestSlot);
	TestTrue(TEXT("and read back whole"), FromDisk && CareersEqual(FromDisk->Career, Career));
	UGameplayStatics::DeleteGameInSlot(TestSlot, UKiteSurfSaveGame::DefaultUserIndex);
	TestFalse(TEXT("The test slot is cleaned up"), UGameplayStatics::DoesSaveGameExist(TestSlot, UKiteSurfSaveGame::DefaultUserIndex));

	// Loading tidies duplicates and keeps the rest.
	UKiteSurfSaveGame* Messy = NewObject<UKiteSurfSaveGame>();
	Messy->Career = Career;
	Messy->Career.Stops[0].BankedGoals.Add(TEXT("ML1.Jump3"));
	const FCareerStopRecord Twice = Messy->Career.Stops[0];
	Messy->Career.Stops.Add(Twice);
	Messy->Career.SeenCards.Add(TEXT("Coco.Hello"));
	Subsystem->LoadFromSaveGame(*Messy);
	TestTrue(TEXT("A save with duplicated records loads as the clean one"), CareersEqual(Subsystem->GetSave(), Career));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerOldSaveGrandfathered, "KiteSurf.Career.OldSaveIsGrandfathered", CareerTest::Flags)

bool FKiteSurfCareerOldSaveGrandfathered::RunTest(const FString& Parameters)
{
	using namespace CareerTest;
	const FCareerData& Data = CareerCatalog::Get();
	TestTrue(TEXT("The career raised the save version"), UKiteSurfSaveGame::CareerVersion > UKiteSurfSaveGame::DefaultLoadoutVersion
		&& UKiteSurfSaveGame::CurrentVersion >= UKiteSurfSaveGame::CareerVersion);

	// A save as the build before the career wrote it: version 1, no Career property, the player's own gear.
	UKiteSurfSaveGame* Old = NewObject<UKiteSurfSaveGame>();
	Old->SaveVersion = UKiteSurfSaveGame::DefaultLoadoutVersion;
	Old->WindStrengthKnots = 60.0f;
	Old->KiteSizeM2 = 4.0f;
	Old->KiteModelIndex = static_cast<int32>(EKiteModel::Wave);
	Old->BoardSizeIndex = static_cast<int32>(EBoardSize::Small);
	Old->RiderCharacterIndex = static_cast<int32>(ERiderCharacter::Robot);
	// A career in the object shows that the bytes really leave it out (a default one is not written at all).
	Old->Career = MakeCareer();
	const TArray<uint8> OldBytes = BytesWithoutCareer(*Old);
	Old->Career = FCareerSave();
	if (!TestTrue(TEXT("An old save's bytes can be built (the save without its Career property is smaller)"), OldBytes.Num() > 0))
	{
		return false;
	}
	UKiteSurfSaveGame* Loaded = Cast<UKiteSurfSaveGame>(UGameplayStatics::LoadGameFromMemory(OldBytes));
	if (!TestNotNull(TEXT("A save without a career loads"), Loaded))
	{
		return false;
	}
	TestEqual(TEXT("It is a version 1 save"), Loaded->SaveVersion, UKiteSurfSaveGame::DefaultLoadoutVersion);
	TestTrue(TEXT("with an empty career"), Loaded->Career.Stops.Num() == 0 && Loaded->Career.Version == 0 && !Loaded->Career.bGrandfathered);
	TestTrue(TEXT("It migrates"), Loaded->MigrateToCurrentVersion());
	TestTrue(TEXT("and is grandfathered"), Loaded->Career.bGrandfathered);
	TestEqual(TEXT("Its wind is kept (kn)"), Loaded->WindStrengthKnots, 60.0f);
	TestEqual(TEXT("Its kite is kept (m2)"), Loaded->KiteSizeM2, 4.0f);
	TestEqual(TEXT("Its kite model is kept"), Loaded->KiteModelIndex, static_cast<int32>(EKiteModel::Wave));
	TestEqual(TEXT("Its board is kept"), Loaded->BoardSizeIndex, static_cast<int32>(EBoardSize::Small));
	TestEqual(TEXT("Its rider is kept"), Loaded->RiderCharacterIndex, static_cast<int32>(ERiderCharacter::Robot));
	TestFalse(TEXT("A second migration does nothing"), Loaded->MigrateToCurrentVersion());

	// Grandfathered: every kite, board, rider, spot and wind stays unlocked.
	const FCareerSave& Career = Loaded->Career;
	const FCareerWindRange Wind = CareerRules::WindRange(Career, Data);
	TestTrue(TEXT("Every kite model"), CareerRules::IsKiteModelUnlocked(Career, EKiteModel::Wave, Data) && CareerRules::IsKiteModelUnlocked(Career, EKiteModel::Freestyle, Data));
	TestTrue(TEXT("Every kite size"), CareerRules::IsKiteSizeUnlocked(Career, 2.0f, Data) && CareerRules::IsKiteSizeUnlocked(Career, 17.0f, Data));
	TestTrue(TEXT("Every board"), CareerRules::IsBoardUnlocked(Career, EBoardSize::Small, Data) && CareerRules::IsBoardUnlocked(Career, EBoardSize::Large, Data));
	TestTrue(TEXT("Every rider"), CareerRules::IsRiderUnlocked(Career, ERiderCharacter::Robot, Data));
	TestTrue(TEXT("Every spot"), CareerRules::IsFreeRideMapUnlocked(Career, TEXT("L_StormWater"), Data));
	TestTrue(TEXT("The whole wind range (kn)"), Wind.MinKnots == KiteGear::MinWindKnots && Wind.MaxKnots == KiteGear::MaxWindKnots);
	TestEqual(TEXT("But no followers: the career starts from nothing"), CareerRules::Followers(Career, Data), 0);

	// The flag is written with the next save and survives: it is set once.
	UCareerSubsystem* Subsystem = NewObject<UCareerSubsystem>(NewObject<UKiteSurfGameInstance>());
	Subsystem->SetWriteToDisk(false);
	Subsystem->LoadFromSaveGame(*Loaded);
	TestTrue(TEXT("The subsystem unlocks everything for it"), Subsystem->IsKiteModelUnlocked(EKiteModel::Wave) && Subsystem->IsKiteSizeUnlocked(3.0f));
	Subsystem->BankGoal(TEXT("ML1.Jump3"));
	Subsystem->ResetProgress();
	TestTrue(TEXT("Resetting the career keeps the grandfathered flag"), Subsystem->GetSave().bGrandfathered && !Subsystem->IsGoalBanked(TEXT("ML1.Jump3")));
	UKiteSurfSaveGame* Written = NewObject<UKiteSurfSaveGame>();
	Written->SaveVersion = UKiteSurfSaveGame::CurrentVersion;
	Subsystem->WriteToSaveGame(*Written);
	UKiteSurfSaveGame* Again = RoundTrip(Written);
	TestTrue(TEXT("The flag survives the next save and load"), Again && Again->Career.bGrandfathered && !Again->MigrateToCurrentVersion());

	// Through a slot on disk: an old file is grandfathered by LoadOrCreateSettings, a missing one is a new save.
	const FString TestSlot = TEXT("CareerAutomationTest");
	UGameplayStatics::DeleteGameInSlot(TestSlot, UKiteSurfSaveGame::DefaultUserIndex);
	const UKiteSurfSaveGame* Fresh = UKiteSurfSaveGame::LoadOrCreateSettings(TestSlot);
	TestTrue(TEXT("A new save is not grandfathered"), Fresh && !Fresh->Career.bGrandfathered && Fresh->SaveVersion == UKiteSurfSaveGame::CurrentVersion);
	TestTrue(TEXT("UNLOCK ALL starts on only in a build whose new saves unlock everything (Shipping, the TestFlight builds)"),
		Fresh && Fresh->Career.bUnlockAll == UKiteSurfSaveGame::NewSaveUnlocksAll());
	TestEqual(TEXT("so the locks are there exactly when it starts off"),
		Fresh && !CareerRules::IsKiteModelUnlocked(Fresh->Career, EKiteModel::Wave, Data), !UKiteSurfSaveGame::NewSaveUnlocksAll());
	TestTrue(TEXT("An old save is written to the test slot"), UGameplayStatics::SaveGameToSlot(Old, TestSlot, UKiteSurfSaveGame::DefaultUserIndex));
	const UKiteSurfSaveGame* OldFromDisk = UKiteSurfSaveGame::LoadOrCreateSettings(TestSlot);
	TestTrue(TEXT("An old save in a slot loads grandfathered"), OldFromDisk && OldFromDisk->Career.bGrandfathered);
	UGameplayStatics::DeleteGameInSlot(TestSlot, UKiteSurfSaveGame::DefaultUserIndex);
	TestFalse(TEXT("The test slot is cleaned up"), UGameplayStatics::DoesSaveGameExist(TestSlot, UKiteSurfSaveGame::DefaultUserIndex));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerUnknownGoalIgnored, "KiteSurf.Career.UnknownGoalIdIsIgnored", CareerTest::Flags)

bool FKiteSurfCareerUnknownGoalIgnored::RunTest(const FString& Parameters)
{
	using namespace CareerTest;
	const FCareerData& Data = CareerCatalog::Get();
	const FName Lagoon = CareerCatalog::MirrorLagoon;

	FCareerSave Clean;
	CareerRules::BankGoal(Clean, TEXT("ML1.Jump3"), Data);
	CareerRules::RecordRun(Clean, TEXT("ML1"), 10.0f, Data);

	// The same save with what a later or earlier build left in it: a goal, a session and a stop this catalogue does not have.
	FCareerSave Odd = Clean;
	Odd.Stops[0].BankedGoals.Add(TEXT("ML1.RemovedGoal"));
	Odd.Stops[0].BankedGoals.Add(TEXT("ML2.BackRoll.Old"));
	FCareerSessionRecord GoneSession;
	GoneSession.SessionId = TEXT("ML9");
	GoneSession.BestScore = 500.0f;
	Odd.Stops[0].Sessions.Add(GoneSession);
	FCareerStopRecord& GoneStop = Odd.FindOrAddStop(TEXT("AtlantisReef"));
	GoneStop.BankedGoals = { TEXT("AR1.Jump"), TEXT("ML1.AnyGrab") };
	GoneStop.bStamp = true;
	GoneStop.bRivalBeaten = true;
	GoneStop.bVisited = true;

	UKiteSurfSaveGame* Save = NewObject<UKiteSurfSaveGame>();
	Save->SaveVersion = UKiteSurfSaveGame::CurrentVersion;
	Save->Career = Odd;
	UKiteSurfSaveGame* Loaded = RoundTrip(Save);
	if (!TestNotNull(TEXT("A save with unknown ids loads"), Loaded))
	{
		return false;
	}
	UCareerSubsystem* Subsystem = NewObject<UCareerSubsystem>(NewObject<UKiteSurfGameInstance>());
	Subsystem->SetWriteToDisk(false);
	Subsystem->LoadFromSaveGame(*Loaded);
	const FCareerSave& Career = Subsystem->GetSave();

	TestEqual(TEXT("Unknown goals do not count at the stop"), Subsystem->GetGoalsBanked(Lagoon), 1);
	TestFalse(TEXT("An unknown goal is not banked"), Subsystem->IsGoalBanked(TEXT("ML1.RemovedGoal")));
	TestFalse(TEXT("A known goal banked under a stop it does not belong to is not banked"), Subsystem->IsGoalBanked(TEXT("ML1.AnyGrab")));
	TestEqual(TEXT("Followers ignore the unknown goal, session and stop"), Subsystem->GetFollowers(), CareerRules::Followers(Clean, Data));
	TestEqual(TEXT("which is one Warm-up goal and a 10-point run"), Subsystem->GetFollowers(), 200);
	TestEqual(TEXT("Stamps ignore the unknown stop"), CareerRules::Stamps(Career, Data), 0);
	TestEqual(TEXT("Completion ignores them"), Subsystem->GetCompletion(), CareerRules::Completion(Clean, Data));
	TestFalse(TEXT("An unknown stop is not open"), Subsystem->IsStopOpen(TEXT("AtlantisReef")));
	TestEqual(TEXT("The unlocks are the clean save's"), CareerRules::GrantedUnlocks(Career, Data), CareerRules::GrantedUnlocks(Clean, Data));

	// They are kept, so a build that has them again finds them.
	TestTrue(TEXT("The unknown goal id is kept in the save"), Career.FindStop(Lagoon)->BankedGoals.Contains(FName(TEXT("ML1.RemovedGoal"))));
	TestNotNull(TEXT("and the unknown stop's record"), Career.FindStop(TEXT("AtlantisReef")));

	// Nothing unknown can be added through the rules or the subsystem.
	AddExpectedError(TEXT("no goal"), EAutomationExpectedErrorFlags::Contains, 1);
	AddExpectedError(TEXT("no session"), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("Banking an unknown goal is refused"), Subsystem->BankGoal(TEXT("ML1.NotAGoal")));
	TestFalse(TEXT("Banking None is refused"), CareerRules::BankGoal(Odd, NAME_None, Data));
	TestFalse(TEXT("A run of an unknown session is refused"), Subsystem->RecordRun(TEXT("ML9"), 99.0f));
	TestFalse(TEXT("A challenge at an unknown stop is refused"), Subsystem->RecordChallenge(TEXT("AtlantisReef"), 99.0f));
	TestFalse(TEXT("A challenge at a stop without one is refused"), Subsystem->RecordChallenge(CareerCatalog::Stormbreak, 99.0f));
	TestEqual(TEXT("and the followers have not moved"), Subsystem->GetFollowers(), 200);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfCareerSubsystemOnGameInstance, "KiteSurf.Career.SubsystemOnGameInstance", CareerTest::Flags)

bool FKiteSurfCareerSubsystemOnGameInstance::RunTest(const FString& Parameters)
{
	using namespace CareerTest;
	TestFalse(TEXT("The subsystem is not made for a plain game instance"), GetDefault<UCareerSubsystem>()->ShouldCreateSubsystem(NewObject<UGameInstance>()));

	// The player's Settings file, if there is one, must come out of this untouched.
	const FString SettingsPath = SettingsSavePath();
	const bool bSettingsExisted = IFileManager::Get().FileExists(*SettingsPath);
	const FDateTime SettingsStamp = IFileManager::Get().GetTimeStamp(*SettingsPath);
	const int64 SettingsSize = IFileManager::Get().FileSize(*SettingsPath);
	const float VolumeBefore = FApp::GetVolumeMultiplier(); // Init applies the Settings slot's volume

	UKiteSurfGameInstance* GI = NewObject<UKiteSurfGameInstance>(GEngine);
	GI->InitializeStandalone();
	UWorld* World = GI->GetWorld();
	UCareerSubsystem* Career = GI->GetSubsystem<UCareerSubsystem>();
	if (TestNotNull(TEXT("Init creates the career subsystem on the KiteSurf game instance"), Career))
	{
		Career->SetWriteToDisk(false);
		// Forget whatever the Settings slot held.
		GI->ApplySaveGame(*NewObject<UKiteSurfSaveGame>());
		TestEqual(TEXT("ApplySaveGame of a save with no career leaves none"), Career->GetSave().Stops.Num(), 0);
		TestEqual(TEXT("A new career has no followers from goals"), Career->GetGoalsBanked(CareerCatalog::MirrorLagoon), 0);
		TestTrue(TEXT("Shack Bay, home, is open"), Career->IsStopOpen(CareerCatalog::ShackBay));
		TestEqual(TEXT("and is where CONTINUE goes"), Career->GetContinueStop(), CareerCatalog::ShackBay);
		TestFalse(TEXT("Its challenge is not"), Career->IsChallengeOpen(CareerCatalog::ShackBay));
		TestFalse(TEXT("Mirror Lagoon waits for five goals at Shack Bay"), Career->IsStopOpen(CareerCatalog::MirrorLagoon));
		TestFalse(TEXT("A stop that is not open cannot be visited"), Career->VisitStop(CareerCatalog::MirrorLagoon));
		TestTrue(TEXT("Shack Bay can"), Career->VisitStop(CareerCatalog::ShackBay));
		for (const TCHAR* Goal : { TEXT("SB1.Ride"), TEXT("SB1.Pop"), TEXT("SB1.Jump"), TEXT("SB2.HoldSpeed"), TEXT("SB2.Turns") })
		{
			Career->BankGoal(Goal);
		}
		TestTrue(TEXT("Five goals at Shack Bay open Mirror Lagoon"), Career->IsStopOpen(CareerCatalog::MirrorLagoon));
		TestFalse(TEXT("but not its challenge"), Career->IsChallengeOpen(CareerCatalog::MirrorLagoon));
		TestTrue(TEXT("Mirror Lagoon can be visited"), Career->VisitStop(CareerCatalog::MirrorLagoon));

		// Banking: once, with the delegate, and it stays whatever happens to the run.
		TArray<FName> Banked;
		const FDelegateHandle Handle = Career->OnGoalBanked.AddLambda([&Banked](FName GoalId) { Banked.Add(GoalId); });
		const int32 Before = Career->GetFollowers();
		TestTrue(TEXT("A goal banks"), Career->BankGoal(TEXT("ML1.Jump3")));
		TestFalse(TEXT("only once"), Career->BankGoal(TEXT("ML1.Jump3")));
		TestEqual(TEXT("The delegate fires once"), Banked, TArray<FName>({ TEXT("ML1.Jump3") }));
		TestEqual(TEXT("A Warm-up goal pays 100 followers"), Career->GetFollowers(), Before + 100);
		Career->RecordRun(TEXT("ML1"), 0.0f); // the run is abandoned with nothing scored
		TestTrue(TEXT("A goal banked in an abandoned run stays banked"), Career->IsGoalBanked(TEXT("ML1.Jump3")));
		Career->OnGoalBanked.Remove(Handle);

		for (const TCHAR* Goal : { TEXT("ML1.AnyGrab"), TEXT("ML2.BackRoll"), TEXT("ML3.ThreeTricks"), TEXT("ML3.LineOfThree") })
		{
			Career->BankGoal(Goal);
		}
		TestTrue(TEXT("Five goals open the golden hour jam"), Career->IsChallengeOpen(CareerCatalog::MirrorLagoon));
		TestFalse(TEXT("The freestyle kite is locked before the stamp"), Career->IsKiteModelUnlocked(EKiteModel::Freestyle));
		TestTrue(TEXT("The jam's score earns the stamp"), Career->RecordChallenge(CareerCatalog::MirrorLagoon, 61.0f));
		TestTrue(TEXT("and the freestyle kite"), Career->IsKiteModelUnlocked(EKiteModel::Freestyle));
		TestTrue(TEXT("The tier follows the followers"), Career->GetFollowers() >= 500 && Career->GetTierId() == FName(TEXT("LocalHero")));

		// The game instance's save path carries the career both ways.
		const FCareerSave Held = Career->GetSave();
		UKiteSurfSaveGame* Written = NewObject<UKiteSurfSaveGame>();
		GI->WriteToSaveGame(*Written);
		TestTrue(TEXT("The game instance's WriteToSaveGame writes the career"), CareersEqual(Written->Career, Held));
		TestEqual(TEXT("stamped with the career data version"), Written->Career.Version, FCareerSave::CurrentVersion);
		UKiteSurfSaveGame* Loaded = RoundTrip(Written);
		Career->ResetProgress();
		TestEqual(TEXT("A reset forgets the goals"), Career->GetGoalsBanked(CareerCatalog::MirrorLagoon), 0);
		if (TestNotNull(TEXT("The written save loads"), Loaded))
		{
			GI->ApplySaveGame(*Loaded);
			TestTrue(TEXT("The game instance's ApplySaveGame hands the career back"), CareersEqual(Career->GetSave(), Held));
		}

		// UNLOCK EVERYTHING through the subsystem.
		Career->SetUnlockAll(true);
		TestTrue(TEXT("UNLOCK EVERYTHING opens the wave kite"), Career->IsKiteModelUnlocked(EKiteModel::Wave));
		TestEqual(TEXT("and the storm's wind (kn)"), Career->GetWindRange().MaxKnots, KiteGear::MaxWindKnots);
		Career->SetUnlockAll(false);
		TestFalse(TEXT("and off again"), Career->IsKiteModelUnlocked(EKiteModel::Wave));
	}

	GI->Shutdown();
	if (World)
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	}
	FApp::SetVolumeMultiplier(VolumeBefore);

	TestTrue(TEXT("The Settings file still exists or still does not"), IFileManager::Get().FileExists(*SettingsPath) == bSettingsExisted);
	TestTrue(TEXT("The Settings file was not rewritten (time stamp)"), IFileManager::Get().GetTimeStamp(*SettingsPath) == SettingsStamp);
	TestEqual(TEXT("The Settings file was not rewritten (size)"), IFileManager::Get().FileSize(*SettingsPath), SettingsSize);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
