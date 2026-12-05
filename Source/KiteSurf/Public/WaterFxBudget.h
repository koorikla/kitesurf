#pragma once

#include "CoreMinimal.h"

/**
 * The water effects' share of the frame (docs/graphics-budget.md): at most 400 live effect instances
 * between the wake, the spray, the splashes, the crest foam and the wind streaks. Each component's
 * pool takes its default size from here, and KiteSurf.WaterFx.EffectCaps holds them to it.
 */
namespace WaterFxBudget
{
	constexpr int32 MaxLiveInstances = 400;

	/** UBoardWakeComponent: the V of foam behind the board. */
	constexpr int32 WakeFoam = 110;
	/** UBoardWakeComponent: the sheet of spray off the rail. */
	constexpr int32 WakeSpray = 70;
	/** UWaterSplashComponent: the drops of a take-off burst or a landing splash. */
	constexpr int32 SplashDrops = 60;
	/** UWaterSplashComponent: the rings and patches of foam a splash leaves on the surface. */
	constexpr int32 SplashFoam = 10;
	/** UWaveFoamComponent: whitecaps on the crests round the rider. */
	constexpr int32 CrestFoam = 90;
	/** UWindStreakComponent: gust ripples. */
	constexpr int32 WindStreaks = 60;

	static_assert(WakeFoam + WakeSpray + SplashDrops + SplashFoam + CrestFoam + WindStreaks <= MaxLiveInstances,
		"The water effects' pools add up to more than the frame budget allows");
}
