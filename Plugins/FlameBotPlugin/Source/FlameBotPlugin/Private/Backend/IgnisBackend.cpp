#include "Backend/IgnisBackend.h"

#include "Ignis/types.h"
#include "Ignis/search.h"

#include <algorithm>
#include <cctype>
#include <vector>

using namespace Ignis;

namespace
{
    std::string SquareName(Square Sq)
    {
        std::string S;
        S += (char)('a' + file_of(Sq));
        S += (char)('1' + rank_of(Sq));
        return S;
    }

    char PromoChar(PromotionPiece P)
    {
        switch (P)
        {
        case PromotionPiece::Queen:  return 'q';
        case PromotionPiece::Rook:   return 'r';
        case PromotionPiece::Bishop: return 'b';
        case PromotionPiece::Knight: return 'n';
        default:                     return 0;
        }
    }

    std::string ToUci(const BitMove& Mv)
    {
        if (Mv.from == SQ_NONE) return "0000";
        std::string S = SquareName(Mv.from) + SquareName(Mv.to);
        if (Mv.type == MoveType::PROMOTION)
        {
            if (const char C = PromoChar(Mv.promotion)) S += C;
        }
        return S;
    }

    bool ParseSquare(const std::string& S, size_t Offset, Square& Out)
    {
        if (S.size() < Offset + 2) return false;
        const char F = (char)std::tolower((unsigned char)S[Offset]);
        const char R = S[Offset + 1];
        if (F < 'a' || F > 'h' || R < '1' || R > '8') return false;
        Out = filerank_square(File(F - 'a'), Rank(R - '1'));
        return true;
    }
}

FIgnisBackend::FIgnisBackend(size_t TtEntries)
{
    bOk = Ignis::Init();
    Board = std::make_unique<BitBoard>();
    Engine = std::make_unique<Ignis::Engine>(TtEntries);
}

FIgnisBackend::~FIgnisBackend()
{
    if (Engine) Engine->requestStop();
    std::lock_guard<std::mutex> SearchLock(SearchMutex); // devam eden arama bitsin
}

void FIgnisBackend::RequestStop()
{
    if (Engine) Engine->requestStop();
}

void FIgnisBackend::NewGame()
{
    Engine->requestStop();
    std::lock_guard<std::mutex> SearchLock(SearchMutex);
    std::lock_guard<std::mutex> Lock(BoardMutex);
    *Board = BitBoard();
    Engine->clearTables();
}

void FIgnisBackend::SetPosition(const std::string& Fen)
{
    std::lock_guard<std::mutex> Lock(BoardMutex);
    Board->loadFEN(Fen);
}

bool FIgnisBackend::MakeMove(const std::string& Uci)
{
    if (Uci.size() < 4) return false;
    Square From, To;
    if (!ParseSquare(Uci, 0, From) || !ParseSquare(Uci, 2, To)) return false;
    const char Promo = Uci.size() >= 5 ? (char)std::tolower((unsigned char)Uci[4]) : 0;

    std::lock_guard<std::mutex> Lock(BoardMutex);
    const std::vector<BitMove> Moves = Board->getValidMoves(Board->getTurn());
    const BitMove* Found = nullptr;
    for (const BitMove& Mv : Moves)
    {
        if (Mv.from != From || Mv.to != To) continue;
        if (Mv.type == MoveType::PROMOTION)
        {
            const char Want = Promo ? Promo : 'q';
            if (PromoChar(Mv.promotion) != Want) continue;
        }
        Found = &Mv;
        break;
    }
    if (!Found) return false;
    Board->makeMoveBlind(*Found, Found->type);
    return true;
}

std::string FIgnisBackend::GetFEN()
{
    std::lock_guard<std::mutex> Lock(BoardMutex);
    return Board->getFEN();
}

char FIgnisBackend::GetTurn()
{
    std::lock_guard<std::mutex> Lock(BoardMutex);
    return Board->getTurn() == WHITE ? 'w' : 'b';
}

std::string FIgnisBackend::GetLegalMoves(const std::string& SquareStr)
{
    Square From;
    if (!ParseSquare(SquareStr, 0, From)) return std::string();

    std::lock_guard<std::mutex> Lock(BoardMutex);
    std::string Result;
    std::vector<Square> Seen;
    for (const BitMove& Mv : Board->getValidMoves(Board->getTurn()))
    {
        if (Mv.from != From) continue;
        if (std::find(Seen.begin(), Seen.end(), Mv.to) != Seen.end()) continue; // terfide 4 varyant var
        Seen.push_back(Mv.to);
        if (!Result.empty()) Result += ' ';
        Result += SquareName(Mv.to);
    }
    return Result;
}

std::string FIgnisBackend::GetAllLegalMoves()
{
    std::lock_guard<std::mutex> Lock(BoardMutex);
    std::string Result;
    for (const BitMove& Mv : Board->getValidMoves(Board->getTurn()))
    {
        if (!Result.empty()) Result += ' ';
        Result += ToUci(Mv);
    }
    return Result;
}

std::string FIgnisBackend::GetBestMove(int TimeMs, int MaxDepth)
{
    if (MaxDepth < 1) MaxDepth = 1;
    if (MaxDepth > 64) MaxDepth = 64;
    if (TimeMs < 10) TimeMs = 10;

    std::lock_guard<std::mutex> SearchLock(SearchMutex);

    // Arama boyunca BoardMutex tutulmaz: tahta kopyalanir, sorgular (GetFEN vb.) bot dusunurken de cevap verir.
    BitBoard Copy;
    {
        std::lock_guard<std::mutex> Lock(BoardMutex);
        Copy = *Board;
    }

    Engine->clearStop();
    const BitMove Best = Engine->getBestMove(Copy, (size_t)MaxDepth, TimeMs);
    return ToUci(Best);
}

int FIgnisBackend::GetGameState()
{
    std::lock_guard<std::mutex> Lock(BoardMutex);
    const Color Side = Board->getTurn();
    if (!Board->getValidMoves(Side).empty()) return 0;
    return Board->isKingInCheck(Side) ? 1 : 2;
}

bool FIgnisBackend::IsInCheck()
{
    std::lock_guard<std::mutex> Lock(BoardMutex);
    return Board->isKingInCheck(Board->getTurn());
}

uint64_t FIgnisBackend::LastNodes() const
{
    return Engine->getNodeCount();
}

std::string FIgnisBackend::GetBestMoveTraced(int TimeMs, int MaxDepth, std::string& OutJson)
{
    std::lock_guard<std::mutex> SearchLock(SearchMutex);
    BitBoard Copy;
    {
        std::lock_guard<std::mutex> Lock(BoardMutex);
        Copy = *Board;
    }
    const std::string Fen = Copy.getFEN();
    const size_t RootMoves = Copy.getValidMoves(Copy.getTurn()).size();
    const int Material = Engine->evuPiecesRaw(Copy);
    const int Position = Engine->evuPiecesPos(Copy);

    SearchTrace Trace;
    Engine->clearStop();
    Engine->trace = &Trace;
    const BitMove Best = Engine->getBestMove(Copy, (size_t)MaxDepth, TimeMs);
    Engine->trace = nullptr;

    auto Num = [](auto V) { return std::to_string(V); };
    std::string& J = OutJson;
    J = "{\"fen\":\"" + Fen + "\",\"best\":\"" + ToUci(Best) + "\",\"rootMoves\":" + Num(RootMoves)
        + ",\"material\":" + Num(Material) + ",\"position\":" + Num(Position) + ",\"iterations\":[";
    for (size_t i = 0; i < Trace.iterations.size(); ++i)
    {
        const SearchTrace::Iteration& It = Trace.iterations[i];
        if (i) J += ",";
        J += "\n{\"depth\":" + Num(It.depth) + ",\"completed\":" + (It.completed ? "true" : "false") + ",\"best\":\"" + ToUci(It.best)
            + "\",\"score\":" + Num(It.score) + ",\"nodes\":" + Num(It.nodes) + ",\"cutoffs\":" + Num(It.cutoffs)
            + ",\"tableHits\":" + Num(It.tableHits) + ",\"nullCuts\":" + Num(It.nullCuts) + ",\"ms\":" + Num(It.ms) + ",\"tree\":[";
        for (size_t k = 0; k < It.tree.size(); ++k)
        {
            const SearchTrace::Node& N = It.tree[k];
            if (k) J += ",";
            J += "[" + Num(N.parent) + "," + Num(N.ply) + ",\"" + ToUci(N.move) + "\"," + Num(N.score) + "," + Num((int)N.kind) + ","
                + Num(N.legal) + "," + Num(N.tried) + "," + Num(N.nodes) + "]";
        }
        J += "]}";
    }
    J += "]}\n";
    return ToUci(Best);
}
