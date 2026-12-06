#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"

class SWidget;
class UTexture2D;
struct FCareerPostcard;
struct FCareerSave;

/**
 * The career's small pieces of menu (docs/story.md section 7, CR5), shared by the career map and the kite
 * shack: the Storm Pass's row of stamp slots and a postcard (its picture, the stop's name, the Rookie's two
 * lines). Built in Slate from the save as it is; the screens rebuild when they open.
 */
namespace KiteSurfCareerArt
{
	/** The postcard's picture (FCareerPostcard::PicturePath); null when the texture is missing. */
	KITESURF_API UTexture2D* LoadPostcardPicture(const FCareerPostcard& Postcard);

	/** A brush that draws Texture at Size; with no texture, a flat dark box of that size. */
	KITESURF_API TSharedRef<FSlateBrush> MakeBrush(UTexture2D* Texture, const FVector2D& Size);

	/** "STORM PASS 1 / 2" and a slot per stop: gold when stamped, an outline's grey when not, faint when the stop is not on the road yet. */
	KITESURF_API TSharedRef<SWidget> BuildStormPass(const FCareerSave& Save, bool bTouch);

	/**
	 * A postcard: the picture PictureWidth wide (16:9) and beside it (bBeside) or under it the title and the
	 * two lines. bKept false draws the album's empty place for it instead. The caller keeps the texture alive.
	 */
	KITESURF_API TSharedRef<SWidget> BuildPostcard(const FCareerPostcard& Postcard, UTexture2D* Picture, float PictureWidth, bool bBeside, bool bKept, bool bStamp, bool bTouch);
}
