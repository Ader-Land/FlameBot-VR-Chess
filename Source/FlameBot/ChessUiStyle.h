#pragma once

#include "CoreMinimal.h"

/**
 * "Kulüp tahtası" tasarım sistemi: yeşil tahta, yayın katmanı ve gözlükteki saat plakaları için tek kaynak.
 * Renkler sRGB'dir. Tek vurgu pirinç: sırası gelen taraf ve birincil eylem. Kırmızı yalnız süre azaldığında / şahta.
 */
namespace ChessUi
{
	inline const FColor Board(0x1F, 0x4D, 0x3A);
	inline const FColor BoardDeep(0x16, 0x38, 0x29);
	inline const FColor BoardRaised(0x28, 0x5C, 0x46);
	inline const FColor Chalk(0xF2, 0xF0, 0xE4);
	inline const FColor ChalkSoft(0xA9, 0xC2, 0xB3);
	inline const FColor Brass(0xE0, 0xB0, 0x4B);
	inline const FColor Ink(0x10, 0x22, 0x1A);      // pirinç / tebeşir üstünde koyu yazı
	inline const FColor Flag(0xD9, 0x48, 0x3B);
	inline const FColor Good(0x96, 0xE6, 0xAA);
	inline const FColor Bad(0xFF, 0x8C, 0x7D);

	/** TextRender köşe rengini doğrusal okur: sRGB rengi ekranda aynı görünsün diye önceden çevrilir. */
	inline FColor ForText(const FColor& Srgb) { return FLinearColor::FromSRGBColor(Srgb).ToFColor(false); }

	inline constexpr int32 LowClockMs = 30000;

	inline const TCHAR* FontPath = TEXT("/Game/Chess/UI/F_ChessUi.F_ChessUi");
	inline const TCHAR* TextMaterialPath = TEXT("/Game/Chess/UI/M_ChessText.M_ChessText");
}

/** Saat plakası: imza öğesi. Aynı bilgi tahtada, yayında ve havadaki saatte gösterilir. */
struct FChessPlate
{
	FString Side;          // "Beyaz" / "Siyah"
	FString Name;          // oyuncu adı (boş: yalnız Side)
	FString Value;         // kalan süre; saatsiz oyunda "Sen" / motor adı
	bool bTurn = false;    // sıra bu tarafta
	bool bLow = false;     // süre azaldı (bayrak)
};
