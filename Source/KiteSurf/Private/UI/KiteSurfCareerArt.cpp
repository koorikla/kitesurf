#include "UI/KiteSurfCareerArt.h"
#include "Career/CareerCards.h"
#include "Career/CareerCatalog.h"
#include "Engine/Texture2D.h"
#include "Styling/CoreStyle.h"
#include "UI/KiteSurfHUDStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

UTexture2D* KiteSurfCareerArt::LoadPostcardPicture(const FCareerPostcard& Postcard)
{
	return LoadObject<UTexture2D>(nullptr, *Postcard.PicturePath(), nullptr, LOAD_NoWarn | LOAD_Quiet);
}

TSharedRef<FSlateBrush> KiteSurfCareerArt::MakeBrush(UTexture2D* Texture, const FVector2D& Size)
{
	const TSharedRef<FSlateBrush> Brush = MakeShared<FSlateBrush>();
	Brush->ImageSize = Size;
	Brush->DrawAs = ESlateBrushDrawType::Image;
	if (Texture)
	{
		Brush->SetResourceObject(Texture);
	}
	else
	{
		*Brush = *FCoreStyle::Get().GetBrush("GenericWhiteBox");
		Brush->ImageSize = Size;
		Brush->TintColor = FSlateColor(FLinearColor(0.03f, 0.08f, 0.14f, 1.0f));
	}
	return Brush;
}

TSharedRef<SWidget> KiteSurfCareerArt::BuildStormPass(const FCareerSave& Save, bool bTouch)
{
	const FCareerData& Data = CareerCatalog::Get();
	const TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(0.0f, 0.0f, 10.0f, 0.0f)
		[
			SNew(STextBlock)
			.Text(CareerCards::PassText(Save, Data))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", bTouch ? 12 : 11))
			.ColorAndOpacity(KiteHUDPalette::InkDim)
		];
	for (const FCareerPassSlot& Slot : CareerCards::BuildPass(Save, Data))
	{
		const FLinearColor Gold = KiteHUDPalette::Gold;
		const FLinearColor Fill = Slot.bStamped ? FLinearColor(Gold.R, Gold.G, Gold.B, 0.92f) : FLinearColor(1.0f, 1.0f, 1.0f, Slot.bOnRoad ? 0.10f : 0.04f);
		const FLinearColor Ink = Slot.bStamped ? FLinearColor(0.02f, 0.05f, 0.10f, 1.0f)
			: FLinearColor(KiteHUDPalette::InkDim.R, KiteHUDPalette::InkDim.G, KiteHUDPalette::InkDim.B, Slot.bOnRoad ? 0.9f : 0.4f);
		Row->AddSlot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 5.0f, 0.0f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
				.BorderBackgroundColor(Fill)
				.Padding(FMargin(7.0f, 2.0f))
				.ToolTipText(Slot.Title)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Slot.Short))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", bTouch ? 12 : 11))
					.ColorAndOpacity(Ink)
				]
			];
	}
	return Row;
}

TSharedRef<SWidget> KiteSurfCareerArt::BuildPostcard(const FCareerPostcard& Postcard, UTexture2D* Picture, float PictureWidth, bool bBeside, bool bKept, bool bStamp, bool bTouch)
{
	const FVector2D Size(PictureWidth, PictureWidth * 9.0f / 16.0f);
	const TSharedRef<FSlateBrush> Brush = MakeBrush(bKept ? Picture : nullptr, Size);
	// The picture, with the stop's stamp in its corner once it is earned; the album's empty place is a dark card.
	const TSharedRef<SOverlay> PictureBox = SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBox)
			.WidthOverride(Size.X)
			.HeightOverride(Size.Y)
			[
				SNew(SImage)
				.Image_Lambda([Brush]() { return &Brush.Get(); })
			]
		];
	if (!bKept)
	{
		PictureBox->AddSlot()
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("?")))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 20))
				.ColorAndOpacity(FLinearColor(1.0f, 1.0f, 1.0f, 0.25f))
			];
	}
	else if (bStamp)
	{
		PictureBox->AddSlot()
			.HAlign(HAlign_Right)
			.VAlign(VAlign_Top)
			.Padding(4.0f)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
				.BorderBackgroundColor(FLinearColor(KiteHUDPalette::Gold.R, KiteHUDPalette::Gold.G, KiteHUDPalette::Gold.B, 0.92f))
				.Padding(FMargin(5.0f, 1.0f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("STAMPED")))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
					.ColorAndOpacity(FLinearColor(0.02f, 0.05f, 0.10f, 1.0f))
				]
			];
	}

	const FSlateFontInfo Hand = FCoreStyle::GetDefaultFontStyle("Italic", bTouch ? 13 : 12);
	auto Line = [&](const FText& Text, const FSlateFontInfo& Font, const FLinearColor& Ink) -> TSharedRef<SWidget>
	{
		return SNew(STextBlock)
			.Text(Text)
			.Font(Font)
			.ColorAndOpacity(Ink)
			.AutoWrapText(true)
			.Justification(bBeside ? ETextJustify::Left : ETextJustify::Center);
	};
	const TSharedRef<SVerticalBox> Words = SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			Line(Postcard.Title, FCoreStyle::GetDefaultFontStyle("Bold", bTouch ? 15 : 14), bKept ? KiteHUDPalette::Ink : KiteHUDPalette::InkDim)
		];
	if (bKept)
	{
		Words->AddSlot().AutoHeight().Padding(0.0f, 3.0f, 0.0f, 0.0f)[Line(Postcard.Note1, Hand, KiteHUDPalette::Ink)];
		Words->AddSlot().AutoHeight().Padding(0.0f, 1.0f, 0.0f, 0.0f)[Line(Postcard.Note2, Hand, KiteHUDPalette::Ink)];
	}
	else
	{
		Words->AddSlot().AutoHeight().Padding(0.0f, 3.0f, 0.0f, 0.0f)[Line(FText::FromString(TEXT("Not in the post yet")), Hand, KiteHUDPalette::InkDim)];
	}

	if (bBeside)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				PictureBox
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			.Padding(12.0f, 0.0f, 0.0f, 0.0f)
			[
				Words
			];
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.HAlign(HAlign_Center)
		[
			PictureBox
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 10.0f, 0.0f, 0.0f)
		[
			SNew(SBox)
			.WidthOverride(Size.X)
			[
				Words
			]
		];
}
