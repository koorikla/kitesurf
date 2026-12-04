#pragma once

#include "CoreMinimal.h"

class SWidget;

/** One row of the controls legend shown in the main menu and the pause menu. */
struct FKiteSurfControlBinding
{
	const TCHAR* Action;
	const TCHAR* Keyboard;
	const TCHAR* Gamepad;
};

/** One paragraph of the touch "How to play" note: a heading and what to do. */
struct FKiteSurfTouchNote
{
	const TCHAR* Heading;
	const TCHAR* Text;
};

namespace KiteSurfControlsLegend
{
	/** The bindings as the player sees them. Keep in step with scripts/editor/make_input_assets.py. */
	KITESURF_API TConstArrayView<FKiteSurfControlBinding> GetBindings();

	/** A three-column table (action, keyboard and mouse, gamepad) with a heading. */
	KITESURF_API TSharedRef<SWidget> Build();

	/**
	 * The touch screen's "How to play" note, shown instead of the key bindings on a phone or
	 * tablet. It describes the controls in general terms: the touch controls
	 * (UI/KiteSurfTouchControls) own the actual buttons and the tilt steering, so update the
	 * note when they settle.
	 */
	KITESURF_API TConstArrayView<FKiteSurfTouchNote> GetTouchNotes();

	/** The touch note as headings and paragraphs, wrapped at WrapWidth local units. */
	KITESURF_API TSharedRef<SWidget> BuildTouchNotes(float WrapWidth);
}
