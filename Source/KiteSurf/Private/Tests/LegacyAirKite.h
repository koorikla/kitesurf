#pragma once

#include "KiteComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace KiteTestAir
{
	/**
	 * Puts the kite's flying with the rider in the air back to what it was before the feel epic's "big
	 * air and air loops" change (docs/physics/feel.md): no stall guard, a centred bar holds 12 in the
	 * felt wind all the way down and the kite is brought to the riding clock only after the landing, and
	 * a loop in the air flies and turns in the apparent wind alone.
	 *
	 * For tests whose scripted flight was calibrated on that kite and is about something else: the
	 * landing grades of the timed jump, the storm jump, the kite school's lesson scripts, the loop
	 * timings of the trick entries. They go with Tests/LegacyPop.h and keep measuring what they
	 * measured until the lessons and tricks are re-tuned (feel epic workstream E), when the pin goes.
	 * Tests about the flight itself (KiteSurf.Feel.*, KiteSurf.Jump.*) fly the defaults.
	 */
	inline void UsePreEpicAirKite(UKiteComponent* Kite)
	{
		if (Kite)
		{
			Kite->AirStallGuardMarginDeg = -1.0f;
			Kite->StallGuardAfterLandingSeconds = 0.0f;
			Kite->LandingApproachSeconds = 0.0f;
			Kite->AirHoldForwardDeg = 0.0f;
			Kite->AirLoopDriftWindShare = 0.0f;
			Kite->AirLoopMinSteeringFlowMS = 0.0f;
		}
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
