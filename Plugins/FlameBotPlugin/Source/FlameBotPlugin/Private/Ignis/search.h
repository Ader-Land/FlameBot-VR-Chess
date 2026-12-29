#include "types.h"
#include <atomic>
#include "IgnisTimer.h"
#include <vector>

namespace Ignis
{
    int32_t constexpr INF = 2000000000;
    int32_t constexpr MATE_VALUE = 1000000000;
    int32_t constexpr STALEMATE_VALUE = 0;

    enum RawPieceValue
    {
        PAWN_VALUE =    100,
        KNIGHT_VALUE =  310,
        BISHOP_VALUE =  330,
        ROOK_VALUE =    500,
        QUEEN_VALUE =   900,
    };

    enum TTFlag : uint8_t { TT_EXACT, TT_LOWERBOUND, TT_UPPERBOUND };

    struct TTEntry
    {
        Bitboard key   = 0;
        int32_t  score = 0;
        int32_t  depth = -1;
        TTFlag   flag  = TT_EXACT;
        BitMove  bestMove;
    };

    size_t constexpr TT_SIZE = 1ull << 20;
    Bitboard constexpr TT_MASK = TT_SIZE - 1;

    size_t  constexpr MAX_PLY     = 128;
    int32_t constexpr HISTORY_MAX = 1000000;

    struct MoveOrderKey
    {
        int32_t tier;
        int32_t score;
    };

    // FlameBot yamasi: tanitim / inceleme icin istege bagli arama kaydi. Isaretci bosken arama hic etkilenmez.
    struct SearchTrace
    {
        enum Kind : uint8_t { Searched, Cutoff, TableHit, NullCut, Leaf };
        struct Node
        {
            int32_t  parent = -1;   // -1: kok konum
            int32_t  ply = 1;
            BitMove  move;
            int32_t  score = 0;     // bu hamleyi yapan taraf acisindan
            Kind     kind = Searched;
            int32_t  legal = 0;     // bu hamleden sonraki yasal hamle sayisi
            int32_t  tried = 0;     // bunlardan bakilan (kesme olduysa legal'den az)
            uint64_t nodes = 0;     // alt agacta bakilan konum sayisi
        };
        struct Iteration
        {
            int32_t  depth = 0;
            BitMove  best;
            int32_t  score = 0;
            uint64_t nodes = 0, cutoffs = 0, tableHits = 0, nullCuts = 0;
            float    ms = 0.f;      // aramanin basindan beri
            bool     completed = false;
            std::vector<Node> tree; // ilk maxPly kat
        };
        int32_t maxPly = 3;
        std::vector<Iteration> iterations;
        int32_t current = -1;       // kaydedilen dugum; -2: kayit disi alt agac

        Iteration& it() { return iterations.back(); }
    };

    class Engine
    {
    public:
        SearchTrace* trace = nullptr;
    private:
        Color mainSide = WHITE;
        std::vector<TTEntry> tt;
        Bitboard ttMask = TT_MASK;
        std::atomic<bool> stopRequested{false}; // FlameBot yamasi: aramayi disaridan durdurma

        Time     timer;
        int      timeBudgetMs = 0;
        bool     timeUp = false;
        uint64_t nodeCount = 0;
        bool     checkTime();

        BitMove killerMoves[MAX_PLY][2];
        int32_t historyTable[COLOR_NB][PIECE_TYPE_NB][64] = {};

        PieceType     pieceTypeAt      (const BitBoard& board, Square sq) const;
        MoveOrderKey  moveOrderTier    (const BitBoard& board, const BitMove& mv, size_t ply, bool ttHit, const BitMove& ttMove) const;
        void          recordQuietCutoff(const BitBoard& board, const BitMove& mv, size_t ply, size_t depth);
        void          resetSearchTables(); // her gercek hamlede (getBestMove basinda) killer'i temizler, history'yi yariya boler

        void orderMoves(std::vector<BitMove>& moves, const BitBoard& board, size_t ply, bool ttHit, const BitMove& ttMove) const;

        // helpers
        int popcount(Bitboard b) { return popcount64(b); }
    public:
        // ttEntries 2'nin kuvveti olmali.
        explicit Engine(size_t ttEntries = TT_SIZE) : tt(ttEntries), ttMask((Bitboard)ttEntries - 1) {}
        Engine(const Engine&) = delete;
        Engine& operator=(const Engine&) = delete;

        uint64_t getNodeCount() const { return nodeCount; }
        void requestStop() { stopRequested.store(true, std::memory_order_relaxed); }
        void clearStop()   { stopRequested.store(false, std::memory_order_relaxed); }
        void clearTables() { for (auto& e : tt) e = TTEntry(); }

        BitMove getBestMove     (BitBoard& board, size_t maxDepth, int timeMs);
        int32_t search          (BitBoard& board, size_t depth, size_t ply, int32_t alpha, int32_t beta, bool allowNull = true);
        int32_t quiescence      (BitBoard& board, int32_t alpha, int32_t beta);

        int32_t mvvLva          (const BitBoard& board, const BitMove& mv) const;

        int32_t evulate        (const BitBoard& board);

        int32_t evuCentrPos    (const BitBoard& board);
        int32_t evuPiecesRaw   (const BitBoard& board);
        int32_t evuPiecesPos   (const BitBoard& board);
        int32_t evuPawnPos     (const BitBoard& board);
        int32_t evuCastling    (const BitBoard& board);
    };
}
