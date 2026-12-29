#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "FlameBotTypes.h"
#include "FlameBotWrapper.generated.h"

// Async bot hamlesi için delegate
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBotMoveReady, FFlameMove, Move);

UCLASS(BlueprintType, Blueprintable)
class FLAMEBOTPLUGIN_API UFlameBotWrapper : public UObject
{
    GENERATED_BODY()

public:

    // ─── Yaşam Döngüsü ───────────────────────────────────

    UFUNCTION(BlueprintCallable, Category="FlameBot|Core")
    static void InitEngine();

    UFUNCTION(BlueprintCallable, Category="FlameBot|Core")
    static void NewGame();

    // ─── Motor Seçimi (aynı anda tek motor etkin) ─────────

    // Etkin motoru değiştirir. Yeni motorun tahtası boş/başlangıç durumundadır; konumu ReplayGame ile kurun.
    // Zaten etkin ise false döner.
    UFUNCTION(BlueprintCallable, Category="FlameBot|Backend")
    static bool SetBackend(EFlameBackend Id);

    UFUNCTION(BlueprintCallable, Category="FlameBot|Backend")
    static EFlameBackend GetBackend();

    UFUNCTION(BlueprintCallable, Category="FlameBot|Backend")
    static FString GetBackendName();

    // Etkin motorda yeni oyun başlatıp UCI hamlelerini sırayla oynatır; uyuşmazlık olursa FallbackFen kurulur.
    UFUNCTION(BlueprintCallable, Category="FlameBot|Backend")
    static void ReplayGame(const TArray<FString>& UciMoves, const FString& FallbackFen);

    // Geliştirme aracı: arka planda çalışır, sonucu OutPath dosyasına yazar. Etkin motoru ETKİLEMEZ ama FlameBot'un
    // global durumunu kullanır; yalnız test işleminde çağırın.
    static void DevStartCrossCheck(const FString& OutPath, int32 Games, int32 Seed);
    static void DevStartMatch(const FString& OutPath, int32 TimeMs, int32 Depth, int32 Games);
    static void DevStartDepth(const FString& OutPath, bool bIgnis, int32 LimitMs);
    static FString DevTraceGame(const FString& WhiteMoves, const FString& OutDir, int32 TimeMs, int32 Depth);

    // ─── Tahta Durumu ─────────────────────────────────────

    UFUNCTION(BlueprintCallable, Category="FlameBot|Board")
    static TArray<FFlameSquareInfo> GetBoardState();

    UFUNCTION(BlueprintCallable, Category="FlameBot|Board")
    static FFlameSquareInfo GetSquareInfo(const FString& SquareName);

    UFUNCTION(BlueprintCallable, Category="FlameBot|Board")
    static EFlameChessSide GetTurn();

    UFUNCTION(BlueprintCallable, Category="FlameBot|Board")
    static EFlameGameState GetGameState();

    // Sırası gelen taraf şu an şah çekiliyor mu (mat olmasa bile)
    UFUNCTION(BlueprintCallable, Category="FlameBot|Board")
    static bool IsInCheck();

    // ─── Hamle Sistemi ────────────────────────────────────

    UFUNCTION(BlueprintCallable, Category="FlameBot|Move")
    static TArray<FString> GetLegalMovesForSquare(const FString& SquareName);

    UFUNCTION(BlueprintCallable, Category="FlameBot|Move")
    static FFlameMove MakePlayerMove(const FString& FromSquare, const FString& ToSquare);

    UFUNCTION(BlueprintCallable, Category="FlameBot|Move")
    static FFlameMove PromotePawn(const FString& FromSquare, const FString& ToSquare, EFlameChessPiece PromoteTo);

    UFUNCTION(BlueprintCallable, Category="FlameBot|Bot")
    static FFlameMove MakeBotMove(int32 MoveTimeMs = 1000, int32 MaxDepth = 64);

    // ─── Async Bot ────────────────────────────────────────

    // Async bot hamlesi — oyunu dondurmaz
    // Hamle hazır olunca OnBotMoveReady tetiklenir
    UFUNCTION(BlueprintCallable, Category="FlameBot|Bot")
    void MakeBotMoveAsync(int32 MoveTimeMs = 1000, int32 MaxDepth = 64);

    // Blueprint'te bind edilecek event
    UPROPERTY(BlueprintAssignable, Category="FlameBot|Bot")
    FOnBotMoveReady OnBotMoveReady;

    // ─── Kayıt / Yükleme ──────────────────────────────────

    UFUNCTION(BlueprintCallable, Category="FlameBot|Save")
    static FString SaveGame();

    UFUNCTION(BlueprintCallable, Category="FlameBot|Save")
    static TArray<FFlameSquareInfo> LoadGame(const FString& FEN);
};