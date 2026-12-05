#pragma once

#include "BoardMovementComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace KiteTestPop
{
	/**
	 * Puts a board's take-off back to what it was before the feel epic's "no lofts, reliable pop"
	 * change (docs/physics/feel.md): any upward pull over the rider's weight lifts an unloaded rider,
	 * and the pop is the legs alone, with no edge release, no speed bonus and no late pop.
	 *
	 * For tests whose scripted ride was calibrated on that take-off and is about something else: the
	 * kite and the landing of the 10.7 m timed jump in 30 kn, the kite school's lesson scripts, the
	 * raley's swing. They keep measuring what they measured until the airborne kite, the landings and
	 * the lessons are re-tuned to the bigger jump (feel epic workstreams C and E), when the pin goes.
	 * Tests about the take-off itself (KiteSurf.Jump.*, KiteSurf.Feel.*) fly the defaults.
	 */
	inline void UsePreEpicTakeoff(UBoardMovementComponent* Board)
	{
		if (Board)
		{
			Board->LiftoffWeightFactor = 1.0f;
			Board->EdgeHoldPerBodyWeight = 0.0f;
			Board->EdgeReleaseSeconds = 0.0f;
			Board->PopSpeedBonus = 0.0f;
			Board->LatePopSeconds = 0.0f;
		}
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
