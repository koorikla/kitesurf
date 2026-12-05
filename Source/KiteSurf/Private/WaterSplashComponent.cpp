#include "WaterSplashComponent.h"
#include "KiteSurf.h"
#include "KiteSurfUnits.h"
#include "BoardMovementComponent.h"
#include "KiteComponent.h"
#include "WaterFxBudget.h"
#include "WaterFxCommon.h"

namespace
{
	const float DropGravityCmS2 = -KiteUnits::GravityCmS2;
	// Air drag on the spray (1/s): the crown hangs for a moment at its top.
	const float DropDragPerSec = 1.2f;
}

float FSplashFoam::GetRadiusCm() const
{
	const float Life = FMath::Clamp(Age / FMath::Max(Lifetime, UE_SMALL_NUMBER), 0.0f, 1.0f);
	return FMath::Lerp(StartRadiusCm, EndRadiusCm, 1.0f - FMath::Square(1.0f - Life));
}

UWaterSplashComponent::UWaterSplashComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;

	SoftLandingG = 1.2f;
	HardLandingG = 6.0f;
	MinIntensity = 0.45f;
	MaxIntensity = 2.0f;
	DropsPerSplash = 14;
	RingLifetime = 2.6f;
	RingRadiusCm = 260.0f;
	DropOpacity = 0.4f;
	FoamOpacity = 0.7f;
	MaxDrops = WaterFxBudget::SplashDrops;
	MaxFoam = WaterFxBudget::SplashFoam;

	Random.Initialize(4242);
}

void UWaterSplashComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* Owner = GetOwner();
	ResolveBoard();
	if (BoardMovement)
	{
		// The owning pawn steps the board inside its own tick; the splash follows that.
		AddTickPrerequisiteActor(Owner);
		BoardMovement->OnBoardLanding.AddDynamic(this, &UWaterSplashComponent::HandleBoardLanding);
		BoardMovement->OnBoardTakeoff.AddDynamic(this, &UWaterSplashComponent::HandleBoardTakeoff);
		BoardMovement->OnBoardCrash.AddDynamic(this, &UWaterSplashComponent::HandleBoardCrash);
	}
	if (UKiteComponent* Kite = Owner ? Owner->FindComponentByClass<UKiteComponent>() : nullptr)
	{
		Kite->OnKiteCrashed.AddDynamic(this, &UWaterSplashComponent::HandleKiteCrashed);
	}

	DropInstances = WaterFx::CreatePool(Owner, TEXT("SplashDrops"), WaterFx::SprayMeshPath(), WaterFx::SprayMaterialPath, MaxDrops, WaterFx::SprayCustomFloats);
	FoamInstances = WaterFx::CreatePool(Owner, TEXT("SplashFoam"), WaterFx::PlaneMeshPath, WaterFx::FoamMaterialPath, MaxFoam, WaterFx::FoamCustomFloats);
}

void UWaterSplashComponent::ResolveBoard()
{
	if (!BoardMovement && GetOwner())
	{
		BoardMovement = GetOwner()->FindComponentByClass<UBoardMovementComponent>();
	}
}

void UWaterSplashComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const bool bShow = WaterFx::IsEnabled();
	WaterFx::SetPoolVisible(DropInstances, bShow);
	WaterFx::SetPoolVisible(FoamInstances, bShow);
	if (!bShow)
	{
		return;
	}
	Simulate(DeltaTime);
	UpdateInstances();
}

void UWaterSplashComponent::Simulate(float DeltaTime)
{
	const float Drag = FMath::Exp(-DropDragPerSec * DeltaTime);
	for (int32 Index = Drops.Num() - 1; Index >= 0; --Index)
	{
		FDrop& Drop = Drops[Index];
		Drop.Age += DeltaTime;
		Drop.Velocity *= Drag;
		Drop.Velocity.Z += DropGravityCmS2 * DeltaTime;
		Drop.Position += Drop.Velocity * DeltaTime;
		if (Drop.Age >= Drop.Lifetime)
		{
			Drops.RemoveAtSwap(Index, EAllowShrinking::No);
		}
	}
	for (int32 Index = Foam.Num() - 1; Index >= 0; --Index)
	{
		Foam[Index].Age += DeltaTime;
		if (Foam[Index].Age >= Foam[Index].Lifetime)
		{
			Foam.RemoveAtSwap(Index, EAllowShrinking::No);
		}
	}
}

float UWaterSplashComponent::GetIntensityForLandingG(float LandingG) const
{
	const float Alpha = FMath::Clamp((LandingG - SoftLandingG) / FMath::Max(HardLandingG - SoftLandingG, UE_KINDA_SMALL_NUMBER), 0.0f, 1.0f);
	return FMath::Lerp(MinIntensity, MaxIntensity, Alpha);
}

void UWaterSplashComponent::EmitLandingSplash(float LandingG)
{
	ResolveBoard();
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	LastLandingIntensity = GetIntensityForLandingG(LandingG);
	++NumLandingSplashes;
	const FVector Carry = BoardMovement ? FVector(BoardMovement->Velocity.X, BoardMovement->Velocity.Y, 0.0f) : FVector::ZeroVector;
	EmitSplash(Owner->GetActorLocation(), Carry, LastLandingIntensity);
	UE_LOG(LogKiteSurf, Verbose, TEXT("Landing splash: %.1f g, intensity %.2f"), LandingG, LastLandingIntensity);
}

void UWaterSplashComponent::EmitTakeoffBurst(bool bPopped)
{
	ResolveBoard();
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	++NumTakeoffBursts;

	const FVector Velocity = BoardMovement ? BoardMovement->Velocity : FVector::ZeroVector;
	const FVector Travel = Velocity.GetSafeNormal2D(UE_SMALL_NUMBER, Owner->GetActorForwardVector().GetSafeNormal2D());
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Travel);
	const float Speed = Velocity.Size2D();
	const float HalfLengthCm = BoardMovement ? BoardMovement->BoardLengthCm * 0.5f : 70.0f;
	const float Strength = bPopped ? 1.0f : 0.6f;

	float WaterHeight = Owner->GetActorLocation().Z;
	FVector WaterNormal = FVector::UpVector;
	if (BoardMovement)
	{
		BoardMovement->SampleWaterSurface(Owner->GetActorLocation(), WaterHeight, WaterNormal);
	}
	const FVector Tail = FVector(Owner->GetActorLocation().X, Owner->GetActorLocation().Y, WaterHeight) - Travel * HalfLengthCm;

	// A rooster tail: the water the tail was pushing on follows the board up and falls behind it.
	const int32 NumDrops = FMath::RoundToInt(DropsPerSplash * Strength);
	for (int32 Index = 0; Index < NumDrops; ++Index)
	{
		const FVector Kick = Travel * Speed * Random.FRandRange(0.15f, 0.55f)
			+ Right * Random.FRandRange(-170.0f, 170.0f)
			+ FVector::UpVector * Random.FRandRange(220.0f, 520.0f) * Strength;
		AddDrop(Tail + Right * Random.FRandRange(-25.0f, 25.0f) - Travel * Random.FRandRange(0.0f, 60.0f), Kick,
			Random.FRandRange(22.0f, 40.0f), Random.FRandRange(0.5f, 0.85f));
	}
	// And the patch of froth where the board left.
	AddFoam(FVector2D(Tail), 50.0f, 150.0f * (0.7f + 0.3f * Strength), RingLifetime * 0.6f, FoamOpacity * 0.8f, false);
}

void UWaterSplashComponent::EmitSplashAt(FVector Location, float Intensity)
{
	EmitSplash(Location, FVector::ZeroVector, Intensity);
}

void UWaterSplashComponent::EmitSplash(const FVector& Location, const FVector& Carry, float Intensity)
{
	ResolveBoard();
	Intensity = FMath::Clamp(Intensity, 0.1f, 3.0f);
	const float Throw = FMath::Sqrt(Intensity);

	float WaterHeight = Location.Z;
	FVector WaterNormal = FVector::UpVector;
	if (BoardMovement)
	{
		BoardMovement->SampleWaterSurface(Location, WaterHeight, WaterNormal);
	}
	const FVector Centre(Location.X, Location.Y, WaterHeight);

	// The crown: spray thrown out and up all round, carried along with the board. It starts at the
	// water and tops out about knee height in a soft landing, so the rider stays readable above it.
	const int32 NumDrops = FMath::Clamp(FMath::RoundToInt(DropsPerSplash * Intensity), 6, MaxDrops / 2);
	for (int32 Index = 0; Index < NumDrops; ++Index)
	{
		const float AngleRad = 2.0f * UE_PI * (Index + Random.FRand()) / NumDrops;
		const FVector Outward(FMath::Cos(AngleRad), FMath::Sin(AngleRad), 0.0f);
		const FVector Kick = Outward * Random.FRandRange(160.0f, 380.0f) * Throw
			+ FVector::UpVector * Random.FRandRange(230.0f, 470.0f) * Throw
			+ Carry * Random.FRandRange(0.25f, 0.5f);
		AddDrop(Centre + Outward * Random.FRandRange(20.0f, 60.0f), Kick,
			Random.FRandRange(26.0f, 46.0f) * (0.8f + 0.25f * Intensity), Random.FRandRange(0.6f, 1.0f));
	}

	// What it leaves on the surface: froth where the board came down and a ring running out from it.
	const float RadiusCm = RingRadiusCm * (0.6f + 0.4f * Intensity);
	AddFoam(FVector2D(Centre), 60.0f, RadiusCm * 0.4f, RingLifetime * 0.5f, FoamOpacity, false);
	AddFoam(FVector2D(Centre), 70.0f, RadiusCm, RingLifetime, FoamOpacity * FMath::Min(0.6f + 0.2f * Intensity, 1.0f), true);
}

void UWaterSplashComponent::AddDrop(const FVector& Position, const FVector& Velocity, float SizeCm, float Lifetime)
{
	if (Drops.Num() >= MaxDrops)
	{
		return;
	}
	FDrop& Drop = Drops.AddDefaulted_GetRef();
	Drop.Position = Position;
	Drop.Velocity = Velocity;
	Drop.Age = 0.0f;
	Drop.Lifetime = Lifetime;
	Drop.SizeCm = SizeCm;
}

void UWaterSplashComponent::AddFoam(const FVector2D& Position, float StartRadiusCm, float EndRadiusCm, float Lifetime, float Opacity, bool bRing)
{
	if (MaxFoam <= 0)
	{
		return;
	}
	if (Foam.Num() >= MaxFoam)
	{
		// The newest splash matters most: the oldest foam, nearly faded, gives way.
		int32 Oldest = 0;
		for (int32 Index = 1; Index < Foam.Num(); ++Index)
		{
			if (Foam[Index].Age / Foam[Index].Lifetime > Foam[Oldest].Age / Foam[Oldest].Lifetime)
			{
				Oldest = Index;
			}
		}
		Foam.RemoveAtSwap(Oldest, EAllowShrinking::No);
	}
	FSplashFoam& Patch = Foam.AddDefaulted_GetRef();
	Patch.Position = Position;
	Patch.StartRadiusCm = StartRadiusCm;
	Patch.EndRadiusCm = EndRadiusCm;
	Patch.Lifetime = Lifetime;
	Patch.Opacity = Opacity;
	Patch.bRing = bRing;
}

void UWaterSplashComponent::HandleBoardLanding(float LandingG)
{
	EmitLandingSplash(LandingG);
}

void UWaterSplashComponent::HandleBoardTakeoff(bool bPopped)
{
	EmitTakeoffBurst(bPopped);
}

void UWaterSplashComponent::HandleBoardCrash(float Intensity)
{
	if (const AActor* Owner = GetOwner())
	{
		EmitSplash(Owner->GetActorLocation(), FVector::ZeroVector, MaxIntensity * FMath::Clamp(Intensity, 0.5f, 1.25f));
	}
}

void UWaterSplashComponent::HandleKiteCrashed(FVector WaterLocation)
{
	EmitSplash(WaterLocation, FVector::ZeroVector, MaxIntensity);
}

void UWaterSplashComponent::UpdateInstances()
{
	if (DropInstances)
	{
		const int32 Count = DropInstances->GetInstanceCount();
		TArray<FTransform> Transforms;
		Transforms.Init(WaterFx::HiddenTransform(), Count);
		for (int32 Index = 0; Index < FMath::Min(Count, Drops.Num()); ++Index)
		{
			const FDrop& Drop = Drops[Index];
			const float Life = FMath::Clamp(Drop.Age / Drop.Lifetime, 0.0f, 1.0f);
			Transforms[Index] = WaterFx::PuffTransform(Drop.Position, Drop.Velocity, Drop.SizeCm * (1.0f + 1.2f * Life), 0.004f, 3.2f, 1.8f);
			DropInstances->SetCustomDataValue(Index, 0, DropOpacity * FMath::Min(Life * 10.0f, 1.0f) * FMath::Square(1.0f - Life), false);
		}
		DropInstances->BatchUpdateInstancesTransforms(0, Transforms, true, true, false);
	}

	if (FoamInstances)
	{
		const int32 Count = FoamInstances->GetInstanceCount();
		TArray<FTransform> Transforms;
		Transforms.Init(WaterFx::HiddenTransform(), Count);
		for (int32 Index = 0; Index < FMath::Min(Count, Foam.Num()); ++Index)
		{
			const FSplashFoam& Patch = Foam[Index];
			const float Life = FMath::Clamp(Patch.Age / Patch.Lifetime, 0.0f, 1.0f);
			const float DiameterCm = 2.0f * Patch.GetRadiusCm();
			Transforms[Index] = WaterFx::FoamTransform(BoardMovement, Patch.Position, 0.0f, DiameterCm, DiameterCm);
			FoamInstances->SetCustomDataValue(Index, 0, Patch.Opacity * (1.0f - Life), false);
			FoamInstances->SetCustomDataValue(Index, 1, 0.9f * Life, false);
			// The ring thins as it runs out: the hole grows from most of the way to nearly all of it.
			FoamInstances->SetCustomDataValue(Index, 2, Patch.bRing ? FMath::Lerp(0.35f, 0.7f, Life) : 0.0f, false);
		}
		FoamInstances->BatchUpdateInstancesTransforms(0, Transforms, true, true, false);
	}
}
