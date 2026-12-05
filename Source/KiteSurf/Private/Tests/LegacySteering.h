#pragma once

#include "KiteComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace KiteTestSteering
{
	/**
	 * Puts a kite's steering back to what it was before the feel epic's "kite answers and holds"
	 * change (docs/physics/feel.md): 0.15 s of dead time with the bar right in and up to 0.3 s more
	 * over the whole throw, the turn rate falling to 0.45 right out, the slower follow of the nose, no
	 * floor on the flow a nose-down turn counts, any bar towards the kite's side looping it on the
	 * water, and a centred bar after a landing holding the kite wherever it was left.
	 *
	 * For tests whose scripted ride was calibrated on that steering and is about something else: a
	 * few kite school lesson scripts and a trick's timed ride. They keep measuring what they measured
	 * until the lessons and tricks are re-tuned to the quicker kite (feel epic workstream E), when the
	 * pin goes. bParkHoldAssist is left alone: the lessons set it, and other tests choose. Tests about
	 * the steering itself (KiteSurf.Kite.*, KiteSurf.Steering.*, KiteSurf.Feel.*) fly the defaults.
	 */
	inline void UsePreEpicSteering(UKiteComponent* Kite)
	{
		if (Kite)
		{
			Kite->TurnResponse = 9.0f;
			Kite->SteeringDeadTimeSeconds = 0.15f;
			Kite->DepoweredDeadTimeExtraSeconds = 0.3f;
			Kite->DepoweredTurnRateFactor = 0.45f;
			Kite->FullSteeringSheet = 1.0f;
			Kite->MinSteeringFlowMS = 0.0f;
			Kite->WaterLoopFullBarThreshold = 0.0f;
			Kite->LandingParkClockDeg = 0.0f;
		}
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
