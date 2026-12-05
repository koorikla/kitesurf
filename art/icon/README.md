# App icon and logo

`kitesurf-icon.svg` is the source of truth. `scripts/make-icons.sh` renders every bitmap from
it; change the SVG, rerun the script, and commit the SVG and the regenerated files together.

## The icon: "Big Air"

A rider boosted off a foaming turquoise swell under a big coral and yellow inflatable kite,
with a bright trade-wind sky and soft cumulus. One idea (a huge jump), three big shapes (kite,
rider, wave), no text and no detail that matters below 60 px; the kite lines are deliberately
quiet. Colours come from the gear palette (cream `#FFF4E0`, coral `#FF7A59`, navy `#1D3557`,
yellow `#FFB703`) over the sea and sky family of `docs/graphics-epic.md` section 2. Shading
is one highlight and one shadow tone per shape.

The art is full-bleed and square. iOS masks it; the macOS and Linux versions get a rounded
square with a soft shadow, added by the script.

- **Dark** (iOS 18+): the same scene at dusk, restyled by `dark.css`; the rider turns cream so
  the silhouette does not sink into the sky.
- **Tinted** (iOS 18+): the dark render in greyscale; iOS applies the tint.

## Decisions

Three concepts were drawn and compared at 1024 px and 60 px on dark, light and photo
wallpapers (`concepts/preview-sheet.png`: chosen icon, its dark and tinted variants, then B
and C).

| Concept | Verdict |
| --- | --- |
| A, Big Air (chosen, refined into `kitesurf-icon.svg`) | The only one that shows the game's water and sky, and the jump. Kite, rider and wave all survive at 60 px. |
| B, Kite Loop (`concepts/concept-b-kite-loop.svg`) | The loop trail is a nice mark, but at 60 px it is a ring on teal and the rider disappears; it reads as a generic badge. |
| C, Sunset Grab (`concepts/concept-c-sunset-grab.svg`) | Strongest contrast at small size, but orange sunset is not this game's look, and it is the most clip-art of the three. A candidate for an alternate icon. |

## Where the files go

| File | Read by |
| --- | --- |
| `Build/IOS/Resources/Assets.xcassets/AppIcon.appiconset` | Xcode's `actool` when UnrealBuildTool builds the iOS app (one 1024 px image per appearance; Xcode makes the sizes) |
| `Build/Mac/Resources/Assets.xcassets` | The same, for the Mac app |
| `Build/Mac/Application.icns` | UAT staging of a Mac package (`Contents/Resources`) |
| `Content/Splash/Icon.bmp`, `EdIcon.bmp` | The engine's Linux window code (game, editor); staged loose by `Config/Linux/LinuxGame.ini` |
| `art/icon/png/kitesurf-icon-desktop-256.png` | Copied into the Linux package as `KiteSurf.png` for a desktop entry |
| `art/logo/kitesurf-logo.png` | README; icon plus the `kitesurf-wordmark.svg` wordmark, whose letters are strokes, not a font |
