#include "UI/KiteSurfControlsLegend.h"
#include "Styling/CoreStyle.h"
#include "UI/KiteSurfHUDStyle.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const FKiteSurfControlBinding ControlBindings[] =
	{
		{ TEXT("Steer the kite round the window"), TEXT("Left / Right"),              TEXT("Right stick left / right") },
		{ TEXT("Bar in / out (power; unhooked: arms in / out); let go: back to the middle"), TEXT("Down / Up (hold)"), TEXT("Right stick, RT") },
		{ TEXT("Loop the kite"),                   TEXT("Keep steering towards the kite's own side"), TEXT("Keep the stick towards the kite's own side") },
		{ TEXT("Bar on the mouse"),                TEXT("Hold right button: move to steer and sheet"), TEXT("") },
		{ TEXT("Motion bar: recentre, bar in the middle"), TEXT("Home"),                  TEXT("Right stick click") },
		{ TEXT("Turn the board"),                  TEXT("A / D"),                     TEXT("Left stick left / right") },
		{ TEXT("Weight on the nose / the tail"),   TEXT("W / S"),                     TEXT("Left stick up / down") },
		{ TEXT("Hold to load the edge, let go to pop (the jump guide under the rider says when)"), TEXT("Space"),                    TEXT("Bottom face button") },
		{ TEXT("Pre-wind: hold Shift / LT and a direction while loading"), TEXT("WASD + hold Space + Shift"), TEXT("Left stick + hold bottom face button + LT") },
		{ TEXT("Air, with Shift / LT: towards your back: back roll; away: front roll; up-diagonal: spin; W / S: flip"), TEXT("A / D / W / S + Shift"), TEXT("Left stick + LT") },
		{ TEXT("Hold jump in the air: tuck"),      TEXT("Space"),                     TEXT("Bottom face button") },
		{ TEXT("Air: grab, front / back hand (hold)"), TEXT("Q / E"),                 TEXT("LB / RB") },
		{ TEXT("Grab zone: nose, toe edge, heel edge, tail"), TEXT("W / S: nose / tail; A / D towards your chest: toe edge, your back: heel edge (while grabbing)"), TEXT("Left stick, same directions") },
		{ TEXT("Air: board-off (hold both; let go to catch before landing)"), TEXT("Q + E; W: superman, S: tic tac, A / D: board pass"), TEXT("LB + RB, left stick") },
		{ TEXT("Air: back foot out (hold; back in before landing)"), TEXT("C"),          TEXT("Left stick click") },
		{ TEXT("Hook in / unhook (on the water)"), TEXT("F"),                         TEXT("Top face button") },
		{ TEXT("Unhooked air: handle pass (lines slack, back to the kite)"), TEXT("X"), TEXT("Left face button") },
		{ TEXT("Reset the rider"),                 TEXT("R"),                         TEXT("Right face button") },
		{ TEXT("Pause menu"),                      TEXT("Esc or P"),                  TEXT("Start") },
		{ TEXT("In menus: move, change, select"),  TEXT("Arrows, Enter; Esc goes back"), TEXT("D-pad or left stick, bottom face button") },
	};

	// The touch controls (UKiteSurfTouchControls) in the words of the buttons on screen; docs/tricks.md
	// section 6.3 has the same mapping beside the keys and the pad. No key names here.
	const FKiteSurfTouchNote TouchNotes[] =
	{
		{ TEXT("Fly the kite"), TEXT("Steer the kite round the wind window with the touch steering. BOARD, under your left thumb, is also the bar: slide your thumb down to pull the bar in for power, up to ease it out. In the middle, or with your thumb off, the bar rests at riding power. The number over it is how far the bar is in. Your right thumb stays free to jump.") },
		{ TEXT("Ride"), TEXT("BOARD, the ring under your left thumb, stays where it is: touch anywhere on the left half of the screen and it leans towards your thumb, further the further your thumb is from its middle. Sideways turns the board; down and up are the power. Keep the kite low and to one side to ride.") },
		{ TEXT("Jump"), TEXT("Hold JUMP to load the edge (you lean back on the tail as you do), steer the kite up, and let go to pop. Your left thumb works the power all the way: while you load, through the pop and in the air, whenever you put it down. The jump guide under your rider says when: BUILD, SEND, POP (Settings: JUMP GUIDE). A quick tap is a small hop. Hold JUMP in the air to tuck. Bring the kite forward to land.") },
		{ TEXT("Rotate"), TEXT("In the air, lift your left thumb and put it down again: BOARD lights up as TRICK and turns you. Sideways towards your back: back roll; away: front roll. Up and down is still the power. Put it down while you hold JUMP and push sideways to wind the rotation up before the pop. A thumb kept down from the water through the pop keeps the jump straight.") },
		{ TEXT("Grabs"), TEXT("In the air GRAB F and GRAB B appear round JUMP: hold one to grab with that hand, and slide your left thumb sideways to pick the zone: in the middle the toe edge, towards your back the heel edge, towards your chest the nose (GRAB F) or the tail (GRAB B). Up and down is still the power. 1 FOOT takes the back foot out while you hold it; let go before you land.") },
		{ TEXT("Board-off"), TEXT("Press between the two grabs (BOTH), or roll your thumb from one grab on to the gap: both hands take the board off your feet. Your left thumb picks the style, sideways: towards your chest superman, towards your back board pass. Lift your thumb, or roll back on to one grab, to catch the board before you land.") },
		{ TEXT("Unhooked"), TEXT("On the water, hold UNHOOK for a moment to unhook, and HOOK IN to hook back in. Unhooked, PASS appears in the air for the handle pass (lines slack, back to the kite), and on the water while you ride blind or toeside.") },
		{ TEXT("Pause"), TEXT("The pause button opens the menu: restart, change gear, settings, or go back to the main menu.") },
		{ TEXT("Learn step by step"), TEXT("SCHOOL teaches every move in short lessons, from the first ride to kite loops.") },
	};

	const float ActionColumnWidth = 290.0f;
	const float KeyboardColumnWidth = 390.0f;
	const float GamepadColumnWidth = 220.0f;

	TSharedRef<SWidget> MakeCell(const TCHAR* Text, float Width, const FSlateFontInfo& Font, const FLinearColor& Color)
	{
		return SNew(SBox)
			.WidthOverride(Width)
			.Padding(FMargin(0.0f, 3.0f, 12.0f, 3.0f))
			[
				SNew(STextBlock)
				.Text(FText::FromString(Text))
				.Font(Font)
				.ColorAndOpacity(Color)
				.AutoWrapText(true)
			];
	}

	TSharedRef<SWidget> MakeRow(const TCHAR* Action, const TCHAR* Keyboard, const TCHAR* Gamepad, const FSlateFontInfo& Font, const FLinearColor& ActionColor, const FLinearColor& KeyColor)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[MakeCell(Action, ActionColumnWidth, Font, ActionColor)]
			+ SHorizontalBox::Slot().AutoWidth()[MakeCell(Keyboard, KeyboardColumnWidth, Font, KeyColor)]
			+ SHorizontalBox::Slot().AutoWidth()[MakeCell(Gamepad, GamepadColumnWidth, Font, KeyColor)];
	}
}

TConstArrayView<FKiteSurfControlBinding> KiteSurfControlsLegend::GetBindings()
{
	return ControlBindings;
}

TConstArrayView<FKiteSurfTouchNote> KiteSurfControlsLegend::GetTouchNotes()
{
	return TouchNotes;
}

TSharedRef<SWidget> KiteSurfControlsLegend::BuildTouchNotes(float WrapWidth)
{
	const FLinearColor HeadingColor = KiteHUDPalette::Gold;
	const FLinearColor TextColor = KiteHUDPalette::Ink;
	TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
	for (const FKiteSurfTouchNote& Note : TouchNotes)
	{
		List->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 8.0f, 0.0f, 2.0f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Note.Heading))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 17))
			.ColorAndOpacity(HeadingColor)
		];
		List->AddSlot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 6.0f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Note.Text))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 15))
			.ColorAndOpacity(TextColor)
			.WrapTextAt(WrapWidth)
		];
	}
	return List;
}

TSharedRef<SWidget> KiteSurfControlsLegend::Build()
{
	const FLinearColor HeadingColor = KiteHUDPalette::Gold;
	const FLinearColor ColumnColor = KiteHUDPalette::Accent;
	const FLinearColor ActionColor = KiteHUDPalette::InkDim;
	const FLinearColor KeyColor = KiteHUDPalette::Ink;

	TSharedRef<SVerticalBox> Table = SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 8.0f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("CONTROLS")))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
			.ColorAndOpacity(HeadingColor)
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			MakeRow(TEXT(""), TEXT("KEYBOARD / MOUSE"), TEXT("GAMEPAD"), FCoreStyle::GetDefaultFontStyle("Bold", 11), ColumnColor, ColumnColor)
		];

	for (const FKiteSurfControlBinding& Binding : ControlBindings)
	{
		Table->AddSlot()
		.AutoHeight()
		[
			MakeRow(Binding.Action, Binding.Keyboard, Binding.Gamepad, FCoreStyle::GetDefaultFontStyle("Regular", 13), ActionColor, KeyColor)
		];
	}

	return Table;
}
