#include "Misc/Build.h" // WITH_DEV_AUTOMATION_TESTS
#if WITH_DEV_AUTOMATION_TESTS // the whole file: tests are not built into Shipping

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "AnimationRuntime.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Materials/MaterialInterface.h"
#include "RiderCharacter.h"
#include "RiderRig.h"

#if WITH_DEV_AUTOMATION_TESTS

// In the straps the feet stand flat on the deck with the toes across the board towards the way the
// rider faces; lifted out, a foot turns with its shin.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfRiderFeetFlatInStraps, "KiteSurf.Rider.FeetFlatInStraps", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfRiderFeetFlatInStraps::RunTest(const FString& Parameters)
{
	auto CheckFlat = [this](const TCHAR* What, const FRiderRigPose& Pose, const FRiderRigInput& Input, const FVector& Facing)
	{
		const FVector BoardUp = Input.Board.GetUnitAxis(EAxis::Z);
		const FVector Across = Input.Board.GetUnitAxis(EAxis::Y);
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FVector Up = Pose.Feet[Side].GetAxisZ();
			const FVector Toes = Pose.Feet[Side].GetAxisX();
			TestTrue(FString::Printf(TEXT("%s: foot %d's sole is on the deck (up %.3f along the board's up)"), What, Side, FVector::DotProduct(Up, BoardUp)),
				FVector::DotProduct(Up, BoardUp) > 0.9999f);
			TestTrue(FString::Printf(TEXT("%s: foot %d points across the board (%.3f)"), What, Side, FMath::Abs(FVector::DotProduct(Toes, Across))),
				FMath::Abs(FVector::DotProduct(Toes, Across)) > 0.9999f);
			TestTrue(FString::Printf(TEXT("%s: foot %d's toes are on the side the rider faces"), What, Side), FVector::DotProduct(Toes, Facing) > 0.0f);
		}
	};

	// Standing across a level board that points along +X, facing its right rail (+Y).
	FRiderRigInput Input;
	Input.Board = FTransform(FRotator::ZeroRotator, FVector(1000.0f, 2000.0f, 50.0f));
	Input.Facing = FVector::RightVector;
	CheckFlat(TEXT("Standing"), RiderRig::SolveBody(Input), Input, Input.Facing);

	// Crouched and leaning back the shins tilt, the feet do not.
	Input.Crouch = 1.0f;
	Input.BodyUp = (FVector::UpVector - Input.Facing * 0.7f).GetSafeNormal();
	CheckFlat(TEXT("Crouched and leaning"), RiderRig::SolveBody(Input), Input, Input.Facing);
	Input.Crouch = 0.0f;
	Input.BodyUp = FVector::UpVector;

	// Facing the other rail, the toes turn round with the rider.
	Input.Facing = -FVector::RightVector;
	CheckFlat(TEXT("Facing the other rail"), RiderRig::SolveBody(Input), Input, Input.Facing);

	// On a board tilted and turned in the air, the feet go with the board.
	Input.Board = FTransform(FRotator(25.0f, 140.0f, -30.0f), FVector(-500.0f, 300.0f, 900.0f));
	Input.Facing = FRotator(0.0f, 140.0f - 90.0f, 0.0f).Vector();
	CheckFlat(TEXT("On a tilted board"), RiderRig::SolveBody(Input), Input, Input.Facing);

	// One foot out of its strap, well clear of the board (a one-footer): it turns with its shin.
	Input.Board = FTransform(FRotator::ZeroRotator, FVector(0.0f, 0.0f, 0.0f));
	Input.Facing = FVector::RightVector;
	const FRiderRigPose InStraps = RiderRig::SolveBody(Input);
	Input.Feet[1].AnkleTarget = InStraps.Legs[1].End + FVector(-25.0f, 10.0f, 30.0f);
	const FRiderRigPose OneFooter = RiderRig::SolveBody(Input);
	const FRiderLimbPose& FreeLeg = OneFooter.Legs[1];
	const FVector ShinUp = (FreeLeg.Joint - FreeLeg.End).GetSafeNormal();
	TestTrue(FString::Printf(TEXT("The free foot's up is along its shin (%.3f)"), FVector::DotProduct(OneFooter.Feet[1].GetAxisZ(), ShinUp)),
		FVector::DotProduct(OneFooter.Feet[1].GetAxisZ(), ShinUp) > 0.999f);
	TestTrue(TEXT("and its toes point the way the knee bends"), FVector::DotProduct(OneFooter.Feet[1].GetAxisX(), FreeLeg.Pole) > 0.0f);
	TestTrue(TEXT("The other foot stays flat in its strap"), FVector::DotProduct(OneFooter.Feet[0].GetAxisZ(), FVector::UpVector) > 0.9999f);

	// The hand-over is gradual: flat near the strap, with the shin far from it.
	TestNearlyEqual(TEXT("In the strap the foot is all strap"), RiderRig::FootInStrapWeight(0.0f), 1.0f, 1e-4f);
	TestNearlyEqual(TEXT("Well out of it, all shin"), RiderRig::FootInStrapWeight(RiderRig::FootReleaseEndCm + 1.0f), 0.0f, 1e-4f);
	const float Halfway = RiderRig::FootInStrapWeight(0.5f * (RiderRig::FootReleaseStartCm + RiderRig::FootReleaseEndCm));
	TestTrue(FString::Printf(TEXT("and in between, part of each (%.2f)"), Halfway), Halfway > 0.1f && Halfway < 0.9f);
	return true;
}

// Each bone carries one frame of the pose: the limb bones at their upper joints along the limb, the
// feet at the ankles, the hips and torso at the pelvis, the root under the pelvis.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfRiderPartTransforms, "KiteSurf.Rider.PartTransforms", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfRiderPartTransforms::RunTest(const FString& Parameters)
{
	FRiderRigInput Input;
	Input.Board = FTransform(FRotator(10.0f, 30.0f, -5.0f), FVector(100.0f, -200.0f, 40.0f));
	Input.Facing = FRotator(0.0f, 30.0f + 90.0f, 0.0f).Vector();
	Input.Crouch = 0.6f;
	Input.TorsoTwistDeg = 40.0f;
	FRiderRigPose Pose = RiderRig::SolveBody(Input);
	RiderRig::SolveArms(Pose, Pose.Pelvis + Pose.Torso.RotateVector(FVector(46.0f, -22.0f, 22.0f)), Pose.Pelvis + Pose.Torso.RotateVector(FVector(46.0f, 22.0f, 22.0f)));
	FTransform Parts[RiderRig::BoneCount];
	RiderRig::PartTransforms(Pose, Parts);
	auto Part = [&Parts](ERiderBone Bone) -> const FTransform& { return Parts[static_cast<int32>(Bone)]; };

	TestTrue(TEXT("The spine is the torso at the pelvis"), Part(ERiderBone::Spine).GetLocation().Equals(Pose.Pelvis, 1e-3f) && Part(ERiderBone::Spine).GetRotation().Equals(Pose.Torso, 1e-4f));
	TestTrue(TEXT("The pelvis bone is the hips at the pelvis"), Part(ERiderBone::Pelvis).GetLocation().Equals(Pose.Pelvis, 1e-3f) && Part(ERiderBone::Pelvis).GetRotation().Equals(Pose.Hips, 1e-4f));
	TestTrue(TEXT("The root is under the pelvis along the hips' up"), Part(ERiderBone::Root).GetLocation().Equals(Pose.Pelvis - Pose.Hips.GetAxisZ() * RiderRig::BindPelvisHeightCm, 1e-3f));
	const ERiderBone Thighs[2] = { ERiderBone::ThighL, ERiderBone::ThighR };
	const ERiderBone Shins[2] = { ERiderBone::ShinL, ERiderBone::ShinR };
	const ERiderBone Feet[2] = { ERiderBone::FootL, ERiderBone::FootR };
	const ERiderBone Forearms[2] = { ERiderBone::ForearmL, ERiderBone::ForearmR };
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FRiderLimbPose& Leg = Pose.Legs[Side];
		TestTrue(FString::Printf(TEXT("Leg %d: the thigh runs from the hip to the knee"), Side),
			Part(Thighs[Side]).GetLocation().Equals(Leg.Root, 1e-3f) && Part(Thighs[Side]).TransformPosition(FVector(RiderRig::ThighLengthCm, 0.0f, 0.0f)).Equals(Leg.Joint, 0.01f));
		TestTrue(FString::Printf(TEXT("Leg %d: the shin runs from the knee to the ankle"), Side),
			Part(Shins[Side]).GetLocation().Equals(Leg.Joint, 1e-3f) && Part(Shins[Side]).TransformPosition(FVector(RiderRig::ShinLengthCm, 0.0f, 0.0f)).Equals(Leg.End, 0.01f));
		TestTrue(FString::Printf(TEXT("Leg %d: the knee bends towards the shin's +Z"), Side), FVector::DotProduct(Part(Shins[Side]).GetRotation().GetAxisZ(), Leg.Pole) > 0.0f);
		TestTrue(FString::Printf(TEXT("Leg %d: the foot is at the ankle, turned as the rig turns it"), Side),
			Part(Feet[Side]).GetLocation().Equals(Leg.End, 1e-3f) && Part(Feet[Side]).GetRotation().Equals(Pose.Feet[Side], 1e-4f));
		TestTrue(FString::Printf(TEXT("Arm %d: the forearm runs from the elbow to the hand"), Side),
			Part(Forearms[Side]).GetLocation().Equals(Pose.Arms[Side].Joint, 1e-3f)
			&& Part(Forearms[Side]).TransformPosition(FVector(RiderRig::ForearmLengthCm, 0.0f, 0.0f)).Equals(Pose.Arms[Side].End, 0.01f));
	}
	for (int32 Index = 1; Index < RiderRig::BoneCount; ++Index)
	{
		TestTrue(FString::Printf(TEXT("%s's parent comes before it"), *RiderRig::BoneName(static_cast<ERiderBone>(Index)).ToString()),
			static_cast<int32>(RiderRig::BoneParent(static_cast<ERiderBone>(Index))) < Index);
	}

	// The bind pose the skin is built in stands straight: legs down, ankles at the deck's ankle height.
	FTransform Bind[RiderRig::BoneCount];
	RiderRig::BindPartTransforms(Bind);
	TestTrue(TEXT("In the bind pose the root is on the ground under the pelvis"), Bind[static_cast<int32>(ERiderBone::Root)].Equals(FTransform::Identity, 1e-3f));
	TestNearlyEqual(TEXT("and the ankles are at ankle height"), static_cast<float>(Bind[static_cast<int32>(ERiderBone::FootL)].GetLocation().Z), RiderRig::AnkleHeightCm, 1e-3f);
	return true;
}

// Guards the output of scripts/editor/import_rider_parts.py: every outfit's skinned mesh is on the
// rig's skeleton, bound in the rig's bind pose, uses the rider materials, and fits a phone's budget;
// the gear screen's preview meshes and the palette are as the materials expect.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKiteSurfAssetsRiderMeshes, "KiteSurf.Assets.RiderMeshes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FKiteSurfAssetsRiderMeshes::RunTest(const FString& Parameters)
{
	constexpr int32 MaxRiderTriangles = 40000;   // the rider's provisional phone ceiling (docs/graphics-budget.md)
	constexpr int32 MinRiderTriangles = 4000;
	constexpr int32 MaxRiderMaterials = 4;
	const TSet<FString> RiderMaterials = { TEXT("M_RiderSkin"), TEXT("M_RiderCloth"), TEXT("M_RiderGloss"), TEXT("M_RiderGlow") };
	auto CheckMaterial = [this, &RiderMaterials](const UMaterialInterface* Material, const FString& What)
	{
		const FString Name = Material ? Material->GetName() : FString(TEXT("none"));
		TestTrue(FString::Printf(TEXT("%s uses a rider material (%s)"), *What, *Name),
			Material && RiderMaterials.Contains(Name) && Material->GetPathName().StartsWith(TEXT("/Game/Materials/")));
		TestTrue(FString::Printf(TEXT("%s is opaque"), *What), Material && Material->GetBlendMode() == BLEND_Opaque);
	};
	FTransform Bind[RiderRig::BoneCount];
	RiderRig::BindPartTransforms(Bind);

	for (int32 Index = 0; Index < static_cast<int32>(ERiderCharacter::Count); ++Index)
	{
		const ERiderCharacter Character = static_cast<ERiderCharacter>(Index);
		const TCHAR* Path = RiderCharacter::GetSkeletalMeshPath(Character);
		const USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, Path);
		TestNotNull(FString::Printf(TEXT("%s loads"), Path), Mesh);
		if (!Mesh)
		{
			continue;
		}
		const TArray<FSkeletalMaterial>& Slots = Mesh->GetMaterials();
		TestTrue(FString::Printf(TEXT("%s has 1 to %d materials (%d)"), Path, MaxRiderMaterials, Slots.Num()), Slots.Num() >= 1 && Slots.Num() <= MaxRiderMaterials);
		for (const FSkeletalMaterial& Slot : Slots)
		{
			CheckMaterial(Slot.MaterialInterface, FString::Printf(TEXT("%s slot %s"), Path, *Slot.MaterialSlotName.ToString()));
		}
		const FSkeletalMeshRenderData* RenderData = Mesh->GetResourceForRendering();
		const int32 Triangles = RenderData && RenderData->LODRenderData.Num() > 0 ? static_cast<int32>(RenderData->LODRenderData[0].GetTotalFaces()) : 0;
		TestTrue(FString::Printf(TEXT("%s draws %d triangles, within %d..%d"), Path, Triangles, MinRiderTriangles, MaxRiderTriangles),
			Triangles >= MinRiderTriangles && Triangles <= MaxRiderTriangles);
		const float HeightCm = static_cast<float>(Mesh->GetImportedBounds().BoxExtent.Z) * 2.0f;
		TestTrue(FString::Printf(TEXT("%s stands 150 to 200 cm tall in the bind pose (%.0f)"), Path, HeightCm), HeightCm >= 150.0f && HeightCm <= 200.0f);

		// The skeleton is the rig's, bound where the rig's bind pose puts each part: this is what
		// lets the pawn put the skin on the pose, and it catches the importer moving or turning a bone.
		const FReferenceSkeleton& RefSkeleton = Mesh->GetRefSkeleton();
		TestEqual(FString::Printf(TEXT("%s has the rig's %d bones"), Path, RiderRig::BoneCount), RefSkeleton.GetNum(), RiderRig::BoneCount);
		for (int32 Bone = 0; Bone < RiderRig::BoneCount; ++Bone)
		{
			const FName Name = RiderRig::BoneName(static_cast<ERiderBone>(Bone));
			const int32 BoneIndex = RefSkeleton.FindBoneIndex(Name);
			TestTrue(FString::Printf(TEXT("%s has the bone %s"), Path, *Name.ToString()), BoneIndex != INDEX_NONE);
			if (BoneIndex == INDEX_NONE)
			{
				continue;
			}
			const FTransform BoneBind = FAnimationRuntime::GetComponentSpaceTransformRefPose(RefSkeleton, BoneIndex);
			TestTrue(FString::Printf(TEXT("%s: %s is bound at its part's origin (%s, expected %s)"), Path, *Name.ToString(), *BoneBind.GetLocation().ToString(), *Bind[Bone].GetLocation().ToString()),
				BoneBind.GetLocation().Equals(Bind[Bone].GetLocation(), 0.05f));
			TestTrue(FString::Printf(TEXT("%s: %s is bound unturned"), Path, *Name.ToString()), BoneBind.GetRotation().Equals(FQuat::Identity, 1e-3f));
			const ERiderBone Parent = RiderRig::BoneParent(static_cast<ERiderBone>(Bone));
			const int32 ParentIndex = RefSkeleton.GetParentIndex(BoneIndex);
			TestTrue(FString::Printf(TEXT("%s: %s hangs off %s"), Path, *Name.ToString(), Parent == ERiderBone::Count ? TEXT("nothing") : *RiderRig::BoneName(Parent).ToString()),
				Parent == ERiderBone::Count ? ParentIndex == INDEX_NONE : (ParentIndex != INDEX_NONE && RefSkeleton.GetBoneName(ParentIndex) == RiderRig::BoneName(Parent)));
		}

		// The one-piece rider on the gear screen's preview.
		const UStaticMesh* Preview = LoadObject<UStaticMesh>(nullptr, RiderCharacter::GetStaticMeshPath(Character));
		TestNotNull(FString::Printf(TEXT("The %s preview mesh loads"), Path), Preview);
		if (Preview)
		{
			TestTrue(FString::Printf(TEXT("The %s preview has 1 to %d materials"), Path, MaxRiderMaterials),
				Preview->GetStaticMaterials().Num() >= 1 && Preview->GetStaticMaterials().Num() <= MaxRiderMaterials);
			for (const FStaticMaterial& Slot : Preview->GetStaticMaterials())
			{
				CheckMaterial(Slot.MaterialInterface, FString::Printf(TEXT("The %s preview's slot %s"), Path, *Slot.MaterialSlotName.ToString()));
			}
#if WITH_EDITORONLY_DATA // IsNaniteEnabled() only exists with editor data; game builds (iOS) have no Nanite settings
			TestFalse(FString::Printf(TEXT("The %s preview is not Nanite, so a phone draws the full mesh"), Path), Preview->IsNaniteEnabled());
#endif
			const float PreviewHeightCm = static_cast<float>(Preview->GetBounds().BoxExtent.Z) * 2.0f;
			TestTrue(FString::Printf(TEXT("The %s preview rider stands 140 to 200 cm tall (%.0f)"), Path, PreviewHeightCm), PreviewHeightCm >= 140.0f && PreviewHeightCm <= 200.0f);
		}
	}

	// The palette every rider material reads: exact swatches, no mipmaps to blend them.
	const UTexture2D* Palette = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Textures/T_RiderPalette.T_RiderPalette"));
	TestNotNull(TEXT("The rider palette loads"), Palette);
	if (Palette)
	{
#if WITH_EDITORONLY_DATA
		TestEqual(TEXT("The palette has no mipmaps"), Palette->MipGenSettings.GetValue(), TMGS_NoMipmaps);
#endif
		TestEqual(TEXT("and is point-sampled"), Palette->Filter.GetValue(), TF_Nearest);
	}
	return true;
}

#endif

#endif // WITH_DEV_AUTOMATION_TESTS (whole file)
