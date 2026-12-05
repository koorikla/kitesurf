#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "KiteRiderPawn.h"
#include "KiteComponent.h"
#include "KiteGear.h"
#include "CableComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#if WITH_EDITOR
#include "StaticMeshAttributes.h"
#endif

#if WITH_DEV_AUTOMATION_TESTS

// Guards the kites, bar and chicken loop that scripts/editor/kite_meshes.py, kite_textures.py and
// kite_materials.py make: each model is a leading-edge inflatable at the 12 m2 the simulation flies,
// within a phone's triangle budget, shaped like its category, with its lines meeting it where it has them.

namespace KiteGearVisualTest
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
	const TCHAR* const SocketNames[] = { TEXT("LineFrontLeft"), TEXT("LineFrontRight"), TEXT("LineBackLeft"), TEXT("LineBackRight") };
	/** Triangles per kite on a phone (SM5 deferred at 60 fps alongside the rider and the water). */
	constexpr int32 MaxKiteTriangles = 10000;

#if WITH_EDITOR
	/** Area of the triangles in the canopy's material slot (m2), from the mesh's source description. */
	float CanopyAreaM2(const UStaticMesh* Mesh)
	{
		const FMeshDescription* Description = Mesh ? const_cast<UStaticMesh*>(Mesh)->GetMeshDescription(0) : nullptr;
		if (!Description)
		{
			return 0.0f;
		}
		FStaticMeshConstAttributes Attributes(*Description);
		const TPolygonGroupAttributesConstRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
		const TVertexAttributesConstRef<FVector3f> Positions = Attributes.GetVertexPositions();
		double AreaCm2 = 0.0;
		for (const FTriangleID Triangle : Description->Triangles().GetElementIDs())
		{
			if (!SlotNames[Description->GetTrianglePolygonGroup(Triangle)].ToString().StartsWith(TEXT("KiteCanopy")))
			{
				continue;
			}
			const TArrayView<const FVertexID> Vertices = Description->GetTriangleVertices(Triangle);
			const FVector3f A = Positions[Vertices[0]];
			AreaCm2 += 0.5 * FVector3f::CrossProduct(Positions[Vertices[1]] - A, Positions[Vertices[2]] - A).Size();
		}
		return static_cast<float>(AreaCm2 / 1.0e4);
	}
#endif
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfAssetsKiteModelsAreInflatables, "KiteSurf.Assets.KiteModelsAreInflatables", KiteGearVisualTest::Flags)

bool FKiteSurfAssetsKiteModelsAreInflatables::RunTest(const FString& Parameters)
{
	using namespace KiteGearVisualTest;
	TMap<EKiteModel, FVector> Sizes;
	for (int32 Index = 0; Index < static_cast<int32>(EKiteModel::Count); ++Index)
	{
		const EKiteModel Model = static_cast<EKiteModel>(Index);
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, KiteGear::GetMeshPath(Model));
		const FString Name = KiteGear::GetDisplayName(Model);
		TestNotNull(FString::Printf(TEXT("%s mesh loads"), *Name), Mesh);
		if (!Mesh)
		{
			continue;
		}

		// Canopy, Dacron and hardware on the palette, bridle: three slots, all project materials.
		TestEqual(FString::Printf(TEXT("%s has canopy, gear and bridle slots"), *Name), Mesh->GetStaticMaterials().Num(), 3);
		for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials())
		{
			TestTrue(FString::Printf(TEXT("%s slot %s uses a project material"), *Name, *Slot.MaterialSlotName.ToString()),
				Slot.MaterialInterface && Slot.MaterialInterface->GetPathName().StartsWith(TEXT("/Game/Materials/")));
		}
		const int32 Triangles = Mesh->GetNumTriangles(0);
		TestTrue(FString::Printf(TEXT("%s is within the phone budget (%d triangles, at most %d)"), *Name, Triangles, MaxKiteTriangles), Triangles > 2000 && Triangles <= MaxKiteTriangles);
		// Phones have no Nanite: a Nanite mesh would draw there as its coarse fallback.
#if WITH_EDITORONLY_DATA // IsNaniteEnabled() only exists with editor data; game builds (iOS) have no Nanite settings
		TestFalse(FString::Printf(TEXT("%s draws its full mesh everywhere, not a Nanite fallback"), *Name), Mesh->IsNaniteEnabled());
#endif

		// The lines meet the kite at its sockets: the steering lines out at the wingtips, the power lines
		// inboard on the bridle below the leading edge.
		const FBox Bounds = Mesh->GetBoundingBox();
		const float HalfSpanCm = static_cast<float>(FMath::Max(-Bounds.Min.Y, Bounds.Max.Y));
		for (const TCHAR* Socket : SocketNames)
		{
			TestNotNull(FString::Printf(TEXT("%s has the %s socket"), *Name, Socket), Mesh->FindSocket(Socket));
		}
		TestEqual(FString::Printf(TEXT("%s has just the four line sockets (a reimport replaces them)"), *Name), Mesh->Sockets.Num(), 4);
		const UKiteComponent::FLineAttachPoints Attach = UKiteComponent::GetLineAttachPoints(Mesh);
		TestTrue(FString::Printf(TEXT("%s: the left steering line is at the left wingtip (y %.0f of %.0f cm)"), *Name, Attach.BackLeft.Y, HalfSpanCm), Attach.BackLeft.Y < -0.8f * HalfSpanCm);
		TestTrue(FString::Printf(TEXT("%s: the right steering line is at the right wingtip (y %.0f of %.0f cm)"), *Name, Attach.BackRight.Y, HalfSpanCm), Attach.BackRight.Y > 0.8f * HalfSpanCm);
		TestTrue(FString::Printf(TEXT("%s: the power lines are inboard (y %.0f, %.0f cm)"), *Name, Attach.FrontLeft.Y, Attach.FrontRight.Y),
			Attach.FrontLeft.Y < 0.0f && Attach.FrontRight.Y > 0.0f && FMath::Abs(Attach.FrontLeft.Y) < 0.4f * HalfSpanCm);
		TestTrue(FString::Printf(TEXT("%s: the bridle hangs below the leading edge towards the rider (z %.0f cm)"), *Name, Attach.FrontLeft.Z), Attach.FrontLeft.Z < -80.0f);
		TestNearlyEqual(FString::Printf(TEXT("%s is symmetric"), *Name), static_cast<float>(Attach.FrontLeft.Y), static_cast<float>(-Attach.FrontRight.Y), 0.1f);

#if WITH_EDITOR
		// The canopy's cloth is the kite size the simulation flies: a kite's flat area is its canopy laid flat,
		// 12 m2 at scale 1 (UKiteComponent::GetSizeScale scales it to the rigged size).
		const float AreaM2 = CanopyAreaM2(Mesh);
		TestNearlyEqual(FString::Printf(TEXT("%s canopy area is the 12 m2 the simulation flies (m2)"), *Name), AreaM2, UKiteComponent::ReferenceAreaM2, 0.24f);
#endif
		Sizes.Add(Model, Bounds.GetSize());
	}

	if (Sizes.Num() == static_cast<int32>(EKiteModel::Count))
	{
		// The categories read from their shape: the boost kite spans widest, the freestyle C is the deepest arc
		// for its span, and the wave kite is the most swept back for its span.
		const FVector Loop = Sizes[EKiteModel::Loop], Boost = Sizes[EKiteModel::Boost], Wave = Sizes[EKiteModel::Wave], Freestyle = Sizes[EKiteModel::Freestyle];
		TestTrue(FString::Printf(TEXT("The boost kite spans wider than the loop kite (%.0f against %.0f cm)"), Boost.Y, Loop.Y), Boost.Y > Loop.Y * 1.05f);
		TestTrue(FString::Printf(TEXT("The loop kite spans wider than the freestyle C (%.0f against %.0f cm)"), Loop.Y, Freestyle.Y), Loop.Y > Freestyle.Y * 1.05f);
		TestTrue(TEXT("The freestyle C has the deepest arc for its span"),
			Freestyle.Z / Freestyle.Y > Loop.Z / Loop.Y && Freestyle.Z / Freestyle.Y > Boost.Z / Boost.Y && Freestyle.Z / Freestyle.Y > Wave.Z / Wave.Y);
		TestTrue(TEXT("The wave kite is the longest front to back for its span"),
			Wave.X / Wave.Y > Loop.X / Loop.Y && Wave.X / Wave.Y > Boost.X / Boost.Y && Wave.X / Wave.Y > Freestyle.X / Freestyle.Y);
	}

	// The bar and the chicken loop are on the shared palette material, cheap enough to draw every frame.
	for (const TCHAR* Path : { TEXT("/Game/Meshes/SM_ControlBar.SM_ControlBar"), TEXT("/Game/Meshes/SM_ChickenLoop.SM_ChickenLoop") })
	{
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
		TestNotNull(FString::Printf(TEXT("%s loads"), Path), Mesh);
		if (Mesh)
		{
			TestEqual(FString::Printf(TEXT("%s draws with one material"), Path), Mesh->GetStaticMaterials().Num(), 1);
			TestTrue(FString::Printf(TEXT("%s uses M_KiteGear"), Path), Mesh->GetMaterial(0) && Mesh->GetMaterial(0)->GetName() == TEXT("M_KiteGear"));
			TestTrue(FString::Printf(TEXT("%s is cheap (%d triangles)"), Path, Mesh->GetNumTriangles(0)), Mesh->GetNumTriangles(0) <= 2500);
#if WITH_EDITORONLY_DATA // IsNaniteEnabled() only exists with editor data; game builds (iOS) have no Nanite settings
			TestFalse(FString::Printf(TEXT("%s is not a Nanite mesh"), Path), Mesh->IsNaniteEnabled());
#endif
		}
	}
	const UStaticMesh* Bar = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Meshes/SM_ControlBar.SM_ControlBar"));
	if (Bar)
	{
		// The steering lines leave the bar at +-25 cm (AKiteRiderPawn's BarHalfWidthCm), inside the end floats.
		TestTrue(TEXT("The bar's floats reach past where the lines leave it"), Bar->GetBoundingBox().Max.Y > 25.0f && Bar->GetBoundingBox().Max.Y < 32.0f);
	}
	const UMaterialInterface* Lines = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_KiteLines.M_KiteLines"));
	TestNotNull(TEXT("The line material loads"), Lines);
	const UMaterialInterface* Canopy = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_KiteCanopy.M_KiteCanopy"));
	TestTrue(TEXT("The canopy lets the sun through (two-sided foliage, no translucency)"), Canopy && Canopy->GetBlendMode() == BLEND_Opaque && Canopy->GetShadingModels().HasShadingModel(MSM_TwoSidedFoliage));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfKiteLinesMeetTheKite, "KiteSurf.Kite.LinesMeetTheKiteAndTheBar", KiteGearVisualTest::Flags)

bool FKiteSurfKiteLinesMeetTheKite::RunTest(const FString& Parameters)
{
	TGuardValue<bool> ScriptExecutionGuard(GAllowActorScriptExecutionInEditor, true);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	AKiteRiderPawn* Pawn = World ? World->SpawnActor<AKiteRiderPawn>() : nullptr;
	UKiteComponent* Kite = Pawn ? Pawn->GetKite() : nullptr;
	TestNotNull(TEXT("Pawn with a kite spawned"), Kite);
	if (!Kite)
	{
		if (World)
		{
			World->DestroyWorld(false);
		}
		return false;
	}
	Pawn->DispatchBeginPlay();
	TestTrue(TEXT("The kite draws its mesh, four lines and the chicken loop"), Kite->GetKiteMesh() && Kite->GetLeftLine() && Kite->GetRightLine()
		&& Kite->GetLeftCenterLine() && Kite->GetRightCenterLine() && Kite->GetChickenLoopMesh() && Kite->GetChickenLoopMesh()->GetStaticMesh());

	// Where the cable puts its far end: EndLocation in the frame of the component it is held on.
	auto LineEnd = [](const UCableComponent* Line)
	{
		const USceneComponent* EndComponent = Line->GetAttachedComponent();
		return (EndComponent ? EndComponent : Line)->GetComponentTransform().TransformPosition(Line->EndLocation);
	};
	const FVector LeftBar(0.0f, -25.0f, 100.0f), RightBar(0.0f, 25.0f, 100.0f);
	for (int32 Index = 0; Index < static_cast<int32>(EKiteModel::Count) && Kite->GetKiteMesh(); ++Index)
	{
		const EKiteModel Model = static_cast<EKiteModel>(Index);
		const FString Name = KiteGear::GetDisplayName(Model);
		Kite->SetKiteModel(Model);
		Kite->SetKiteSize(9.0f);
		Kite->SetBarEnds(LeftBar, RightBar);
		Kite->SetChickenLoop(FVector(-40.0f, 0.0f, 90.0f), true);
		Kite->UpdateVisuals();
		const UStaticMeshComponent* Mesh = Kite->GetKiteMesh();
		TestTrue(FString::Printf(TEXT("%s: the kite shows its own mesh"), *Name), Mesh->GetStaticMesh() == LoadObject<UStaticMesh>(nullptr, KiteGear::GetMeshPath(Model)));

		// Each line ends on its socket on the drawn (scaled) kite and starts at the bar or the chicken loop.
		const TPair<const UCableComponent*, const TCHAR*> Ends[] = {
			{ Kite->GetLeftLine(), TEXT("LineBackLeft") }, { Kite->GetRightLine(), TEXT("LineBackRight") },
			{ Kite->GetLeftCenterLine(), TEXT("LineFrontLeft") }, { Kite->GetRightCenterLine(), TEXT("LineFrontRight") } };
		for (const TPair<const UCableComponent*, const TCHAR*>& End : Ends)
		{
			const FVector Socket = Mesh->GetSocketLocation(End.Value);
			TestTrue(FString::Printf(TEXT("%s: the line to %s ends on it (%.2f cm off)"), *Name, End.Value, FVector::Dist(LineEnd(End.Key), Socket)), FVector::Dist(LineEnd(End.Key), Socket) < 1.0f);
		}
		// And the simulated lines, as they are drawn, run from the bar to the socket.
		for (const TPair<const UCableComponent*, const TCHAR*>& End : Ends)
		{
			UCableComponent* Line = const_cast<UCableComponent*>(End.Key);
			Line->TickComponent(1.0f / 30.0f, LEVELTICK_All, nullptr);
			TArray<FVector> Points;
			Line->GetCableParticleLocations(Points);
			const FVector Socket = Mesh->GetSocketLocation(End.Value);
			const bool bSimulated = Points.Num() > Line->NumSegments;
			const double EndOff = bSimulated ? FVector::Dist(Points[Line->NumSegments], Socket) : -1.0;
			const double StartOff = bSimulated ? FVector::Dist(Points[0], Line->GetComponentLocation()) : -1.0;
			TestTrue(FString::Printf(TEXT("%s: the simulated line runs from the bar to %s (%.2f cm off at the kite, %.2f at the bar)"), *Name, End.Value, EndOff, StartOff),
				bSimulated && EndOff < 1.0 && StartOff < 1.0);
		}
		TestTrue(FString::Printf(TEXT("%s: the steering lines start at the bar ends"), *Name),
			Kite->GetLeftLine()->GetComponentLocation().Equals(LeftBar, 0.01) && Kite->GetRightLine()->GetComponentLocation().Equals(RightBar, 0.01));

		// Hooked in: the chicken loop is on the hook and the power lines leave it up the lines.
		const FVector Hook(-40.0f, 0.0f, 90.0f);
		const FVector Up = (Kite->GetKiteWorldPosition() - Hook).GetSafeNormal();
		TestTrue(FString::Printf(TEXT("%s: the chicken loop hangs on the harness hook"), *Name), Kite->GetChickenLoopMesh()->GetComponentLocation().Equals(Hook, 0.01));
		TestTrue(FString::Printf(TEXT("%s: the power lines leave the top of the chicken loop"), *Name),
			Kite->GetLeftCenterLine()->GetComponentLocation().Equals(Hook + Up * UKiteComponent::ChickenLoopLengthCm, 1.0));
	}

	// The rider's root moves and turns with the board on every wave; the lines' far ends must stay on the kite.
	{
		const FVector SocketBefore = Kite->GetKiteMesh()->GetSocketLocation(TEXT("LineBackLeft"));
		Pawn->SetActorLocationAndRotation(Pawn->GetActorLocation() + FVector(300.0f, -200.0f, 50.0f), Pawn->GetActorRotation() + FRotator(6.0f, 20.0f, -4.0f));
		UCableComponent* Line = Kite->GetLeftLine();
		Line->TickComponent(1.0f / 30.0f, LEVELTICK_All, nullptr);
		TArray<FVector> Points;
		Line->GetCableParticleLocations(Points);
		const double Off = Points.Num() > Line->NumSegments ? FVector::Dist(Points[Line->NumSegments], SocketBefore) : -1.0;
		TestTrue(FString::Printf(TEXT("The steering line stays on the wingtip when the rider's root moves and turns (%.1f cm off)"), Off), Off >= 0.0 && Off < 1.0);
		Kite->UpdateVisuals();
	}

	// Unhooked: the chicken loop dangles below the bar and the power lines run from the bar's middle.
	Kite->SetChickenLoop(FVector(-40.0f, 0.0f, 90.0f), false);
	Kite->UpdateVisuals();
	const FVector BarCentre = (LeftBar + RightBar) * 0.5f;
	TestTrue(TEXT("Unhooked, the power lines run from the bar's middle"), Kite->GetLeftCenterLine()->GetComponentLocation().Equals(BarCentre, 0.01));
	TestTrue(TEXT("and the chicken loop hangs below the bar, away from the kite"),
		FVector::DotProduct(Kite->GetChickenLoopMesh()->GetComponentLocation() - BarCentre, Kite->GetKiteWorldPosition() - BarCentre) < 0.0f);
	TestNearlyEqual(TEXT("The lines are drawn thin; the material widens them on screen"), Kite->GetLeftLine()->CableWidth, static_cast<float>(UKiteComponent::LineWidthCm), 0.001f);

	World->DestroyWorld(false);
	return true;
}

#endif
