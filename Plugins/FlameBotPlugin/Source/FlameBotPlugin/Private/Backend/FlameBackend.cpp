#include "Backend/FlameBackend.h"
#include "FlameBot_API.h"

FFlameBackend::FFlameBackend()
{
    FlameBot_Init();
}

void FFlameBackend::NewGame() { FlameBot_NewGame(); }

void FFlameBackend::SetPosition(const std::string& Fen) { FlameBot_SetPosition(Fen.c_str()); }

bool FFlameBackend::MakeMove(const std::string& Uci) { return FlameBot_MakeMove(Uci.c_str()) != 0; }

std::string FFlameBackend::GetFEN()
{
    char Buf[256] = {};
    FlameBot_GetFEN(Buf, sizeof(Buf));
    return std::string(Buf);
}

char FFlameBackend::GetTurn() { return FlameBot_GetTurn(); }

std::string FFlameBackend::GetLegalMoves(const std::string& Square)
{
    char Buf[512] = {};
    FlameBot_GetLegalMoves(Square.c_str(), Buf, sizeof(Buf));
    return std::string(Buf);
}

std::string FFlameBackend::GetAllLegalMoves()
{
    char Buf[4096] = {};
    FlameBot_GetAllLegalMoves(Buf, sizeof(Buf));
    return std::string(Buf);
}

std::string FFlameBackend::GetBestMove(int TimeMs, int MaxDepth)
{
    char Buf[16] = {};
    FlameBot_GetBestMoveEx(TimeMs, MaxDepth, Buf, sizeof(Buf));
    return std::string(Buf);
}

int FFlameBackend::GetGameState() { return FlameBot_GetGameState(); }

bool FFlameBackend::IsInCheck() { return FlameBot_IsInCheck() != 0; }
