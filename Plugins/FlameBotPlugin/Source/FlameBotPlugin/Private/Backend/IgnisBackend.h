#pragma once
#include "Backend/IChessBackend.h"

#include <cstdint>
#include <memory>
#include <mutex>

namespace Ignis { class BitBoard; class Engine; }

/** Ignis motoru (superroket169/Ignis, yamali kopya: Private/Ignis). Kendi tahtasi, kurallari ve aramasi vardir. */
class FIgnisBackend : public IChessBackend
{
public:
    /** TtEntries: gecis tablosu girdi sayisi (2'nin kuvveti). */
    explicit FIgnisBackend(size_t TtEntries = (size_t)1 << 20);
    ~FIgnisBackend() override;

    const char* Name() const override { return "Ignis"; }
    bool IsOk() const { return bOk; }

    void NewGame() override;
    void SetPosition(const std::string& Fen) override;
    bool MakeMove(const std::string& Uci) override;
    std::string GetFEN() override;
    char GetTurn() override;
    std::string GetLegalMoves(const std::string& Square) override;
    std::string GetAllLegalMoves() override;
    std::string GetBestMove(int TimeMs, int MaxDepth) override;
    int GetGameState() override;
    bool IsInCheck() override;
    void RequestStop() override;

    /** Gelistirme: ayni arama, ayrica kaydi JSON olarak doldurur (tanitim videosu icin). */
    std::string GetBestMoveTraced(int TimeMs, int MaxDepth, std::string& OutJson);
    /** Son aramanin bakilan konum sayisi. */
    uint64_t LastNodes() const;

private:
    bool bOk = false;
    std::mutex BoardMutex;   // tahta durumu (kisa sureli)
    std::mutex SearchMutex;  // arama + gecis tablosu (uzun sureli)
    std::unique_ptr<Ignis::BitBoard> Board;
    std::unique_ptr<Ignis::Engine> Engine;
};
