#include "WaterFxCommon.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarKiteSurfWaterFx(
	TEXT("kitesurf.WaterFx"),
	1,
	TEXT("0 hides the water effects (wake, spray, splashes, whitecaps, wind streaks) and stops simulating them, to measure what they cost. 1 shows them."),
	ECVF_Default);

bool WaterFx::IsEnabled()
{
	return CVarKiteSurfWaterFx.GetValueOnGameThread() != 0;
}
