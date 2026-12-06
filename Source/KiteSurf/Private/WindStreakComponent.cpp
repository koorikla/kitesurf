#include "WindStreakComponent.h"
#include "WaterFxBudget.h"
#include "WaterFxCommon.h"
#include "BoardMovementComponent.h"
#include "WindComponent.h"
#include "KiteSurfUnits.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "WaterBodyActor.h"
#include "WaterBodyComponent.h"

UWindStreakComponent::UWindStreakComponent()
{
	PrimaryComponentTick.bCanEverTick = true;

	StreakCount = WaterFxBudget::WindStreaks;
	FieldRadiusCm = 11000.0f; // 110 m
	StreakLengthCm = 450.0f;
	StreakWidthCm = 130.0f;
	DriftFraction = 0.35f;
	MaxOpacity = 0.12f;
	MinWindKnots = 4.0f;
	FullStrengthWindKnots = 18.0f;
	HeightAboveWaterCm = 8.0f;
	GustFieldSize = 48;
	GustFieldCellCm = 1000.0f; // 10 m cells: 480 m of sea, against gust cells of 60 m by 30 m
	GustFieldInterval = 0.15f;
	Random.Initialize(7919);
}

void UWindStreakComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* Owner = GetOwner();
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane"));
	if (!Owner || !Plane)
	{
		return;
	}

	// Not attached to the pawn: the streaks lie on the water in world space. M_WindStreak draws a
	// crisp line tapering to points at both ends of the plane (scripts/editor/make_water_fx_materials.py);
	// the foam material, the fallback, fades to nothing at the edge, also a soft-ended streak.
	Instances = NewObject<UInstancedStaticMeshComponent>(Owner, TEXT("WindStreakInstances"));
	Instances->SetStaticMesh(Plane);
	UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_WindStreak"));
	if (!Material)
	{
		Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_WaterFoam"));
	}
	if (Material)
	{
		// As bright as foam is under this level's sun, and no brighter.
		const float Brightness = WaterFx::FoamBrightness(Owner->GetWorld());
		if (Brightness > 0.0f)
		{
			UMaterialInstanceDynamic* Lit = UMaterialInstanceDynamic::Create(Material, Instances);
			Lit->SetScalarParameterValue(TEXT("Brightness"), Brightness);
			Material = Lit;
		}
		Instances->SetMaterial(0, Material);
	}
	Instances->SetMobility(EComponentMobility::Movable);
	Instances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Instances->SetCastShadow(false);
	Instances->SetNumCustomDataFloats(1); // opacity
	Instances->RegisterComponent();

	TArray<FTransform> Hidden;
	Hidden.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), FMath::Max(StreakCount, 1));
	Instances->AddInstances(Hidden, false, true);
}

float UWindStreakComponent::GetStrengthForWind(float WindKnots) const
{
	return FMath::Clamp((WindKnots - MinWindKnots) / FMath::Max(FullStrengthWindKnots - MinWindKnots, 1.0f), 0.0f, 1.0f);
}

void UWindStreakComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const bool bShow = WaterFx::IsEnabled();
	WaterFx::SetPoolVisible(Instances, bShow);
	UpdateGustField(bShow ? DeltaTime : -1.0f);
	if (!bShow)
	{
		return;
	}
	Simulate(DeltaTime);
	UpdateInstances();
}

void UWindStreakComponent::Simulate(float DeltaTime)
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	if (!Wind)
	{
		Wind = Owner->FindComponentByClass<UWindComponent>();
	}
	if (!BoardMovement)
	{
		BoardMovement = Owner->FindComponentByClass<UBoardMovementComponent>();
	}

	const FVector OwnerLocation = Owner->GetActorLocation();
	const FVector2D Centre(OwnerLocation.X, OwnerLocation.Y);
	const FVector WindVector = Wind ? Wind->GetWindAt(OwnerLocation) : FVector::ZeroVector;
	const FVector2D Wind2D(WindVector.X, WindVector.Y);
	Strength = GetStrengthForWind(KiteUnits::CmSToKnots(Wind2D.Size()));
	if (Wind2D.SizeSquared() > 1.0f)
	{
		StreakYawDeg = FMath::RadiansToDegrees(FMath::Atan2(Wind2D.Y, Wind2D.X));
	}

	auto RandomPointInField = [this, &Centre]()
	{
		// Even over the disc's area.
		const float Radius = FieldRadiusCm * FMath::Sqrt(Random.FRand());
		return Centre + FVector2D(Radius, 0.0f).GetRotated(Random.FRandRange(0.0f, 360.0f));
	};

	if (!bSeeded || Streaks.Num() != StreakCount)
	{
		Streaks.SetNum(FMath::Max(StreakCount, 0));
		for (FWindStreak& Streak : Streaks)
		{
			Streak.Position = RandomPointInField();
			Streak.LengthScale = Random.FRandRange(0.6f, 1.5f);
		}
		bSeeded = true;
	}

	const FVector2D Drift = Wind2D * DriftFraction * DeltaTime;
	for (FWindStreak& Streak : Streaks)
	{
		Streak.Position += Drift;

		// A streak that has left the field (drifted out downwind, or left behind by the rider)
		// comes back in on the far side, where it is faded right down, so nothing pops.
		FVector2D Offset = Streak.Position - Centre;
		if (Offset.SizeSquared() > FMath::Square(FieldRadiusCm))
		{
			if (Offset.SizeSquared() > FMath::Square(2.0f * FieldRadiusCm))
			{
				Streak.Position = RandomPointInField(); // the rider was moved a long way: start again
			}
			else
			{
				Streak.Position = Centre - Offset.GetSafeNormal() * FieldRadiusCm * 0.98f;
			}
			Streak.LengthScale = Random.FRandRange(0.6f, 1.5f);
			Offset = Streak.Position - Centre;
		}

		// Full in the middle of the field, nothing at its edge.
		const float EdgeFade = 1.0f - FMath::Clamp(Offset.Size() / FMath::Max(FieldRadiusCm, 1.0f), 0.0f, 1.0f);
		Streak.Opacity = FMath::SmoothStep(0.0f, 0.35f, EdgeFade) * Strength;
	}
}

void UWindStreakComponent::UpdateInstances()
{
	if (!Instances)
	{
		return;
	}

	const int32 Count = FMath::Min(Streaks.Num(), Instances->GetInstanceCount());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FWindStreak& Streak = Streaks[Index];
		// On the water and tilted to it, like the foam: a ripple lies on the swell, it does not cut through it.
		FTransform Transform = WaterFx::FoamTransform(BoardMovement, Streak.Position, StreakYawDeg, StreakLengthCm * Streak.LengthScale, StreakWidthCm);
		Transform.AddToTranslation(FVector(0.0f, 0.0f, HeightAboveWaterCm - WaterFx::FoamLiftCm));
		Instances->UpdateInstanceTransform(Index, Transform, true, false, true);
		Instances->SetCustomDataValue(Index, 0, Streak.Opacity * MaxOpacity, false);
	}
	Instances->MarkRenderStateDirty();
}

FBox2D UWindStreakComponent::FillGustField(const UWindComponent* Wind, const FVector2D& Centre, float TimeSeconds, int32 Size, float CellCm, TArray<uint8>& OutValues)
{
	Size = FMath::Max(Size, 1);
	const FVector2D Corner((FMath::FloorToFloat(Centre.X / CellCm) - Size / 2) * CellCm, (FMath::FloorToFloat(Centre.Y / CellCm) - Size / 2) * CellCm);
	OutValues.SetNumUninitialized(Size * Size);
	const float Strength = Wind ? FMath::Max(Wind->GustStrength, 0.01f) : 1.0f;
	// The outer sixth of the square fades out.
	const float FadeCells = FMath::Max(Size / 6.0f, 1.0f);
	for (int32 Row = 0; Row < Size; ++Row)
	{
		for (int32 Column = 0; Column < Size; ++Column)
		{
			float Value = 0.0f;
			if (Wind)
			{
				const FVector Place(Corner.X + (Column + 0.5f) * CellCm, Corner.Y + (Row + 0.5f) * CellCm, Wind->ReferenceHeightCm);
				const float Gust = FMath::Clamp((Wind->GetGustFactorAtTime(Place, TimeSeconds) - 1.0f) / Strength, 0.0f, 1.0f);
				const float FromEdge = FMath::Min(FMath::Min(Column, Size - 1 - Column), FMath::Min(Row, Size - 1 - Row));
				// Squared: the body of a gust shows, the mild air round it does not.
				Value = Gust * Gust * FMath::Clamp(FromEdge / FadeCells, 0.0f, 1.0f);
			}
			OutValues[Row * Size + Column] = static_cast<uint8>(FMath::RoundToInt32(Value * 255.0f));
		}
	}
	return FBox2D(Corner, Corner + FVector2D(Size * CellCm, Size * CellCm));
}

void UWindStreakComponent::UpdateGustField(float DeltaTime)
{
	const AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World || !FApp::CanEverRender())
	{
		return;
	}
	GustFieldAge += FMath::Abs(DeltaTime);
	if (GustTexture && bGustFieldBound && GustFieldAge < GustFieldInterval)
	{
		return;
	}
	GustFieldAge = 0.0f;

	// Effects off (kitesurf.WaterFx 0): a field with no wind in it, so the sea shows no patches.
	const FBox2D Square = FillGustField(DeltaTime < 0.0f ? nullptr : Wind.Get(), FVector2D(Owner->GetActorLocation()), World->GetTimeSeconds(), GustFieldSize, GustFieldCellCm, GustValues);
	if (!GustTexture || GustTexture->GetSizeX() != GustFieldSize)
	{
		GustTexture = UTexture2D::CreateTransient(GustFieldSize, GustFieldSize, PF_G8, TEXT("GustField"));
		if (!GustTexture)
		{
			return;
		}
		GustTexture->SRGB = false;
		GustTexture->Filter = TF_Bilinear;
		GustTexture->AddressX = TA_Clamp;
		GustTexture->AddressY = TA_Clamp;
		GustTexture->UpdateResource();
		bGustFieldBound = false;
	}
	// The render thread reads the copy after this function has returned; it frees it when done.
	const int32 Size = GustFieldSize;
	uint8* Copy = static_cast<uint8*>(FMemory::Malloc(GustValues.Num()));
	FMemory::Memcpy(Copy, GustValues.GetData(), GustValues.Num());
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Size, Size);
	GustTexture->UpdateTextureRegions(0, 1, Region, Size, 1, Copy, [](uint8* Data, const FUpdateTextureRegion2D* Regions)
	{
		FMemory::Free(Data);
		delete Regions;
	});

	// The sea's own material instances (the Water plugin makes them and sets its parameters on them).
	const FLinearColor Rect(Square.Min.X, Square.Min.Y, 1.0f / FMath::Max(Square.GetSize().X, 1.0f), 0.0f);
	for (TActorIterator<AWaterBody> It(World); It; ++It)
	{
		UWaterBodyComponent* Body = It->GetWaterBodyComponent();
		if (!Body)
		{
			continue;
		}
		for (UMaterialInstanceDynamic* Material : { Body->GetWaterMaterialInstance(), Body->GetWaterLODMaterialInstance() })
		{
			if (Material)
			{
				Material->SetTextureParameterValue(TEXT("GustField"), GustTexture);
				Material->SetVectorParameterValue(TEXT("GustRect"), Rect);
				bGustFieldBound = true;
			}
		}
	}
}
