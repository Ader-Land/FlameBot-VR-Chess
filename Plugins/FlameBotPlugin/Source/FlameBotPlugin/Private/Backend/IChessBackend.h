#pragma once

#include <string>

/**
 * Satranc motoru arayuzu. Her uygulama (FlameBot, Ignis) kendi kurallarini ve aramasini tasir;
 * oyun tarafi yalnizca bu arayuzu bilir. Ayni anda tek motor etkindir (bkz. UFlameBotWrapper).
 * Hamleler UCI bicimindedir ("e2e4", terfi icin "e7e8q"). Tum fonksiyonlar is parcacigi guvenlidir.
 */
class IChessBackend
{
public:
    virtual ~IChessBackend() = default;

    virtual const char* Name() const = 0;

    virtual void NewGame() = 0;
    virtual void SetPosition(const std::string& Fen) = 0;
    /** Gecerli hamleyi uygular; gecersizse false (tahta degismez). */
    virtual bool MakeMove(const std::string& Uci) = 0;

    virtual std::string GetFEN() = 0;
    /** 'w' ya da 'b'. */
    virtual char GetTurn() = 0;
    /** Karedeki tasin gidebilecegi karelerin listesi, bosluklu ("e3 e4"). */
    virtual std::string GetLegalMoves(const std::string& Square) = 0;
    /** Siradaki tarafin tum yasal hamleleri UCI olarak, bosluklu. */
    virtual std::string GetAllLegalMoves() = 0;
    /** En iyi hamle (UCI); hamle yoksa "0000". Bloklar. Tahtayi DEGISTIRMEZ. */
    virtual std::string GetBestMove(int TimeMs, int MaxDepth) = 0;
    /** 0 = suruyor, 1 = sah mat, 2 = pat. */
    virtual int GetGameState() = 0;
    virtual bool IsInCheck() = 0;

    /** Devam eden aramayi mumkunse hemen bitirir (desteklenmiyorsa bir sey yapmaz). */
    virtual void RequestStop() {}
};

enum class EChessBackendKind : int { Ignis = 0, FlameBot = 1 };
