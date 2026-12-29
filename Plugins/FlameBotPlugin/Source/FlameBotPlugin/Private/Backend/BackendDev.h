#pragma once

#include "CoreMinimal.h"

/** Gelistirme araci: iki motoru dogrudan (ayri ornekler) kurup karsilastirir. Oyun yolunda kullanilmaz. */
namespace FlameBackendDev
{
    /** Perft (bilinen sayilarla) + rastgele oyunlarda yasal hamle / durum / FEN karsilastirmasi. Rapor metni dondurur. */
    FString RunCrossCheck(int32 Games, int32 Seed);

    /** Ignis - FlameBot maci (renk degisimli, kisa acilis hatlariyla). Rapor metni dondurur. */
    FString RunMatch(int32 TimeMs, int32 Depth, int32 Games);

    /** Dort konumda derinlige gore arama suresi (ortanca ms); her satir OutPath'e aninda eklenir. bIgnis: hangi motor. */
    void RunDepth(const FString& OutPath, bool bIgnis, int32 LimitMs);

    /** Beyaz'in verilen hamlelerine Ignis (Siyah) cevap verir; her cevabin arama kaydi OutDir'e JSON yazilir. */
    FString RunTraceGame(const FString& WhiteMoves, const FString& OutDir, int32 TimeMs, int32 Depth);
}
