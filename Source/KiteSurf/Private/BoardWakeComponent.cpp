#include "BoardWakeComponent.h"
#include "KiteSurfUnits.h"
#include "BoardMovementComponent.h"
#include "WaterFxBudget.h"
#include "WaterFxCommon.h"

namespace
{
	const float SprayGravityCmS2 = -KiteUnits::GravityCmS2;
	const float FullSpraySpeedCmS = KiteUnits::KnotsToCmS(20.0f);
	// Air drag on a puff of spray (1/s): the sheet hangs and falls rather than flying off like shot.
	const float SprayDragPerSec = 1.6f;
}

UBoardWakeComponent::UBoardWakeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;

	MinWakeSpeedCmS = 250.0f;
	FoamSpacingCm = 90.0f;
	FoamMinInterval = 0.115f;
	FoamLifetime = 4.2f;
	CoreLifetime = 1.8f;
	WakeHalfAngleDeg = 14.0f;
	EdgeNarrowing = 0.5f;
	FoamOpacity = 0.5f;
	MaxFoamPatches = WaterFxBudget::WakeFoam;
	SprayRatePerSec = 108.0f;
	MaxSprayDrops = WaterFxBudget::WakeSpray;
	SprayOpacity = 0.3f;

	DistanceSinceFoamCm = 0.0f;
	TimeSinceFoam = 0.0f;
	SprayDebt = 0.0f;
	Random.Initialize(1337);
}

void UBoardWakeComponent::BeginPlay()
{
	Super::BeginPlay();

	if (AActor* Owner = GetOwner())
	{
		BoardMovement = Owner->FindComponentByClass<UBoardMovementComponent>();
		if (BoardMovement)
		{
			// The owning pawn steps the board inside its own tick; the wake follows that.
			AddTickPrerequisiteActor(Owner);
		}
	}

	FoamInstances = CreateInstances(TEXT("WakeFoam"), WaterFx::PlaneMeshPath, WaterFx::FoamMaterialPath, MaxFoamPatches, WaterFx::FoamCustomFloats);
	SprayInstances = CreateInstances(TEXT("WakeSpray"), WaterFx::SprayMeshPath(), WaterFx::SprayMaterialPath, MaxSprayDrops, WaterFx::SprayCustomFloats);
}

UInstancedStaticMeshComponent* UBoardWakeComponent::CreateInstances(const TCHAR* Name, const TCHAR* MeshPath, const TCHAR* MaterialPath, int32 Count, int32 NumCustomFloats)
{
	return WaterFx::CreatePool(GetOwner(), Name, MeshPath, MaterialPath, Count, NumCustomFloats);
}

float UBoardWakeComponent::GetWakeHalfAngleDeg(float EdgeInput) const
{
	return WakeHalfAngleDeg * (1.0f - EdgeNarrowing * FMath::Clamp(FMath::Abs(EdgeInput), 0.0f, 1.0f));
}

float UBoardWakeComponent::GetWakeSpreadCm() const
{
	// The widest gap between a patch of one arm and a patch of the other, across the newest patch's track.
	float Spread = 0.0f;
	for (const FFoamPatch& A : FoamPatches)
	{
		if (A.Side <= 0 || A.Velocity.IsNearlyZero())
		{
			continue;
		}
		const FVector2D Across = A.Velocity.GetSafeNormal();
		for (const FFoamPatch& B : FoamPatches)
		{
			if (B.Side < 0 && FMath::IsNearlyEqual(A.Age, B.Age, 1.e-3f))
			{
				Spread = FMath::Max(Spread, static_cast<float>(FVector2D::DotProduct(A.Position - B.Position, Across)));
			}
		}
	}
	return Spread;
}

void UBoardWakeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const bool bShow = WaterFx::IsEnabled();
	WaterFx::SetPoolVisible(FoamInstances, bShow);
	WaterFx::SetPoolVisible(SprayInstances, bShow);
	if (!bShow)
	{
		return;
	}
	Simulate(DeltaTime);
	UpdateInstances();
}

void UBoardWakeComponent::Simulate(float DeltaTime)
{
	if (!BoardMovement && GetOwner())
	{
		BoardMovement = GetOwner()->FindComponentByClass<UBoardMovementComponent>();
	}

	// Age out what is already on the water or in the air.
	for (int32 Index = FoamPatches.Num() - 1; Index >= 0; --Index)
	{
		FFoamPatch& Patch = FoamPatches[Index];
		Patch.Age += DeltaTime;
		Patch.Position += Patch.Velocity * DeltaTime;
		// The arms slow as they spread, so the V's edges curve in a little and the wake closes.
		Patch.Velocity *= FMath::Exp(-0.35f * DeltaTime);
		if (Patch.Age >= Patch.Lifetime)
		{
			FoamPatches.RemoveAtSwap(Index, EAllowShrinking::No);
		}
	}
	const float SprayDrag = FMath::Exp(-SprayDragPerSec * DeltaTime);
	for (int32 Index = SprayDrops.Num() - 1; Index >= 0; --Index)
	{
		FSprayDrop& Drop = SprayDrops[Index];
		Drop.Age += DeltaTime;
		Drop.Velocity *= SprayDrag;
		Drop.Velocity.Z += SprayGravityCmS2 * DeltaTime;
		Drop.Position += Drop.Velocity * DeltaTime;
		if (Drop.Age >= Drop.Lifetime)
		{
			SprayDrops.RemoveAtSwap(Index, EAllowShrinking::No);
		}
	}

	const AActor* Owner = GetOwner();
	if (!Owner || !BoardMovement || DeltaTime <= 0.0f)
	{
		return;
	}

	const FVector Velocity = BoardMovement->Velocity;
	const float Speed = Velocity.Size2D();
	const bool bOnWater = BoardMovement->GetBoardState() != EBoardState::Airborne && !BoardMovement->IsCrashing();
	if (!bOnWater || Speed < MinWakeSpeedCmS)
	{
		DistanceSinceFoamCm = 0.0f;
		TimeSinceFoam = 0.0f;
		SprayDebt = 0.0f;
		return;
	}

	const FVector BoardLocation = Owner->GetActorLocation();
	const FVector Forward = Owner->GetActorForwardVector().GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	// The wake trails along the way the board travels, which is not quite the way it points.
	const FVector Travel = Velocity.GetSafeNormal2D();
	const FVector2D TravelRight(-Travel.Y, Travel.X);
	const float TravelYawDeg = FMath::RadiansToDegrees(FMath::Atan2(Travel.Y, Travel.X));
	const float SpeedFactor = FMath::Clamp(Speed / FullSpraySpeedCmS, 0.0f, 1.5f);
	const float EdgeInput = BoardMovement->GetEdgeInput();

	// Foam: at the tail, a patch of core and one for each arm for every FoamSpacingCm travelled, and
	// no more often than FoamMinInterval, so a fast board lays longer patches rather than more.
	DistanceSinceFoamCm += Speed * DeltaTime;
	TimeSinceFoam += DeltaTime;
	if (DistanceSinceFoamCm >= FoamSpacingCm && TimeSinceFoam >= FoamMinInterval)
	{
		const float LaidCm = DistanceSinceFoamCm;
		DistanceSinceFoamCm = 0.0f;
		TimeSinceFoam = 0.0f;

		const FVector2D Tail(BoardLocation - Travel * (BoardMovement->BoardLengthCm * 0.5f + LaidCm * 0.5f));
		const float Strength = FMath::Clamp(SpeedFactor, 0.35f, 1.0f);
		// Patches overlap their neighbours well, so the trail has no gaps and no beads.
		const float LengthCm = FMath::Max(LaidCm * 2.6f, 260.0f);
		const float SpreadCmS = Speed * FMath::Tan(FMath::DegreesToRadians(GetWakeHalfAngleDeg(EdgeInput)));
		const float HalfBoardCm = BoardMovement->BoardWidthCm * 0.5f;

		// The core: churned water straight behind the tail, wide at once and gone soon.
		AddFoamPatch(Tail + TravelRight * Random.FRandRange(-8.0f, 8.0f), FVector2D::ZeroVector, TravelYawDeg,
			CoreLifetime * Random.FRandRange(0.8f, 1.15f), Strength, LengthCm, HalfBoardCm * 2.2f, HalfBoardCm * 7.0f, 0);
		// The arms: thin lines of foam that leave the rails and drift apart.
		for (const int8 Side : { int8(-1), int8(1) })
		{
			AddFoamPatch(Tail + TravelRight * (Side * HalfBoardCm), TravelRight * (Side * SpreadCmS * Random.FRandRange(0.9f, 1.1f)), TravelYawDeg,
				FoamLifetime * Random.FRandRange(0.8f, 1.0f), Strength * 0.7f, LengthCm, 50.0f, 170.0f, Side);
		}
	}

	// Spray: a sheet thrown up and out from the rail the board is pushing against, more of it when
	// the board is loaded (sliding sideways or held on an edge). It leaves low along the back half
	// of the rail, so it stays behind and below the rider.
	const float LateralSpeed = FVector::DotProduct(Velocity, Right);
	const float Load = FMath::Clamp(FMath::Abs(LateralSpeed) / 200.0f + FMath::Abs(EdgeInput), 0.0f, 1.0f);
	const float SpraySide = LateralSpeed >= 0.0f ? 1.0f : -1.0f;
	// Capped at the 20 kn rate: beyond it the puffs fly further, and the pool is sized for this many.
	SprayDebt += SprayRatePerSec * FMath::Min(SpeedFactor, 1.0f) * (0.4f + 0.6f * Load) * DeltaTime;
	while (SprayDebt >= 1.0f)
	{
		SprayDebt -= 1.0f;
		const float AlongRail = Random.FRandRange(-0.5f, 0.05f);
		const FVector Start = BoardLocation
			+ Forward * AlongRail * BoardMovement->BoardLengthCm
			+ Right * SpraySide * BoardMovement->BoardWidthCm * 0.5f;
		// A fan: flatter and faster towards the tail, where the water leaves the rail.
		const float Fan = Random.FRandRange(0.6f, 1.0f) * FMath::Clamp(SpeedFactor, 0.5f, 1.2f);
		const FVector Kick = Right * SpraySide * Random.FRandRange(160.0f, 340.0f) * Fan
			+ Forward * Random.FRandRange(0.15f, 0.45f) * Speed
			+ FVector::UpVector * Random.FRandRange(140.0f, 330.0f) * Fan;
		AddSprayDrop(Start, Kick);
	}
}

void UBoardWakeComponent::AddFoamPatch(const FVector2D& Position, const FVector2D& Velocity, float YawDeg, float Lifetime, float Strength, float LengthCm, float StartWidthCm, float EndWidthCm, int8 Side)
{
	if (FoamPatches.Num() >= MaxFoamPatches)
	{
		return;
	}
	FFoamPatch& Patch = FoamPatches.AddDefaulted_GetRef();
	Patch.Position = Position;
	Patch.Velocity = Velocity;
	Patch.YawDeg = YawDeg;
	Patch.Age = 0.0f;
	Patch.Lifetime = Lifetime;
	Patch.Strength = Strength;
	Patch.LengthCm = LengthCm;
	Patch.StartWidthCm = StartWidthCm;
	Patch.EndWidthCm = EndWidthCm;
	Patch.Side = Side;
}

void UBoardWakeComponent::AddSprayDrop(const FVector& Position, const FVector& Velocity)
{
	if (SprayDrops.Num() >= MaxSprayDrops)
	{
		return;
	}
	FSprayDrop& Drop = SprayDrops.AddDefaulted_GetRef();
	Drop.Position = Position;
	Drop.Velocity = Velocity;
	Drop.Age = 0.0f;
	Drop.Lifetime = Random.FRandRange(0.45f, 0.8f);
	// Soft puffs big enough to overlap their neighbours: a sheet of spray, not a string of beads.
	Drop.SizeCm = Random.FRandRange(11.0f, 20.0f);
}

void UBoardWakeComponent::UpdateInstances()
{
	const FTransform HiddenTransform = WaterFx::HiddenTransform();

	if (FoamInstances)
	{
		const int32 Count = FoamInstances->GetInstanceCount();
		TArray<FTransform> Transforms;
		Transforms.Init(HiddenTransform, Count);
		for (int32 Index = 0; Index < FMath::Min(Count, FoamPatches.Num()); ++Index)
		{
			const FFoamPatch& Patch = FoamPatches[Index];
			const float Life = FMath::Clamp(Patch.Age / Patch.Lifetime, 0.0f, 1.0f);
			const float WidthCm = FMath::Lerp(Patch.StartWidthCm, Patch.EndWidthCm, FMath::Sqrt(Life));
			// Ride the swell: the patch takes the water's height and tilt where it lies.
			Transforms[Index] = WaterFx::FoamTransform(BoardMovement, Patch.Position, Patch.YawDeg, Patch.LengthCm, WidthCm);
			FoamInstances->SetCustomDataValue(Index, 0, FoamOpacity * Patch.Strength * (1.0f - Life), false);
			// Breaks up as it ages: the core from the start, the arms later.
			FoamInstances->SetCustomDataValue(Index, 1, Patch.Side == 0 ? 0.1f + 0.9f * Life : 0.2f + 0.8f * Life, false);
			FoamInstances->SetCustomDataValue(Index, 2, 0.0f, false);
		}
		FoamInstances->BatchUpdateInstancesTransforms(0, Transforms, true, true, false);
	}

	if (SprayInstances)
	{
		const int32 Count = SprayInstances->GetInstanceCount();
		TArray<FTransform> Transforms;
		Transforms.Init(HiddenTransform, Count);
		for (int32 Index = 0; Index < FMath::Min(Count, SprayDrops.Num()); ++Index)
		{
			const FSprayDrop& Drop = SprayDrops[Index];
			const float Life = FMath::Clamp(Drop.Age / Drop.Lifetime, 0.0f, 1.0f);
			Transforms[Index] = WaterFx::PuffTransform(Drop.Position, Drop.Velocity, Drop.SizeCm * (1.0f + 1.1f * Life), 0.006f, 4.0f, 2.2f);
			// In at once, out slowly: no pop at either end.
			SprayInstances->SetCustomDataValue(Index, 0, SprayOpacity * FMath::Min(Life * 8.0f, 1.0f) * FMath::Square(1.0f - Life), false);
		}
		SprayInstances->BatchUpdateInstancesTransforms(0, Transforms, true, true, false);
	}
}
