#pragma once
#include "Backend/IChessBackend.h"

/** FlameBot motoru: mevcut FlameBot_* C API'sinin ince sarmali (motor kodu degismedi). Tek ornek olmali (global durum). */
class FFlameBackend : public IChessBackend
{
public:
    FFlameBackend();

    const char* Name() const override { return "FlameBot"; }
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
};
