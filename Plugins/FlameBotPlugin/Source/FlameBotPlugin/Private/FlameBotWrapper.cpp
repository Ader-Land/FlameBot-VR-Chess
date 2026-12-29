#include "FlameBotWrapper.h"
#include "Backend/IChessBackend.h"
#include "Backend/FlameBackend.h"
#include "Backend/IgnisBackend.h"
#include "Backend/BackendDev.h"
#include "Async/Async.h"
#include "Misc/FileHelper.h"

// ─── Etkin motor (aynı anda tek örnek) ────────────────────
using FBackendPtr = TSharedPtr<IChessBackend, ESPMode::ThreadSafe>;

static FCriticalSection GBackendLock;
static FBackendPtr GBackend;
static EFlameBackend GBackendId = EFlameBackend::Ignis;

static FBackendPtr CreateBackend(EFlameBackend& InOutId)
{
    if (InOutId == EFlameBackend::Ignis)
    {
        TSharedPtr<FIgnisBackend, ESPMode::ThreadSafe> Ignis = MakeShared<FIgnisBackend, ESPMode::ThreadSafe>();
        if (Ignis->IsOk()) return Ignis;
        UE_LOG(LogTemp, Error, TEXT("FlameBot: Ignis baslatilamadi, FlameBot motoruna donuluyor."));
        InOutId = EFlameBackend::FlameBot;
    }
    return MakeShared<FFlameBackend, ESPMode::ThreadSafe>();
}

static FBackendPtr Backend()
{
    FScopeLock Lock(&GBackendLock);
    if (!GBackend) GBackend = CreateBackend(GBackendId);
    return GBackend;
}

// ─── Yardımcı Fonksiyonlar ────────────────────────────────

static FFlameSquareInfo MakeSquareInfo(int32 File, int32 Rank, 
                                        EFlameChessPiece Piece, 
                                        EFlameChessSide Side)
{
    FFlameSquareInfo Info;
    Info.File = File;
    Info.Rank = Rank;
    Info.Piece = Piece;
    Info.Side = Side;

    // Kare adı: "e2" formatında
    TCHAR FileChar = TEXT('a') + (File - 1);
    TCHAR RankChar = TEXT('1') + (Rank - 1);
    Info.SquareName = FString::Printf(TEXT("%c%c"), FileChar, RankChar);

    return Info;
}

static EFlameChessPiece CharToPiece(char c)
{
    switch (tolower(c))
    {
    case 'p': return EFlameChessPiece::Pawn;
    case 'n': return EFlameChessPiece::Knight;
    case 'b': return EFlameChessPiece::Bishop;
    case 'r': return EFlameChessPiece::Rook;
    case 'q': return EFlameChessPiece::Queen;
    case 'k': return EFlameChessPiece::King;
    default:  return EFlameChessPiece::Empty;
    }
}

static EFlameChessPiece PromoCharToPiece(TCHAR C)
{
    switch (FChar::ToLower(C))
    {
    case 'r': return EFlameChessPiece::Rook;
    case 'b': return EFlameChessPiece::Bishop;
    case 'n': return EFlameChessPiece::Knight;
    default:  return EFlameChessPiece::Queen;
    }
}

static char PieceToChar(EFlameChessPiece Piece)
{
    switch (Piece)
    {
    case EFlameChessPiece::Pawn:   return 'p';
    case EFlameChessPiece::Knight: return 'n';
    case EFlameChessPiece::Bishop: return 'b';
    case EFlameChessPiece::Rook:   return 'r';
    case EFlameChessPiece::Queen:  return 'q';
    case EFlameChessPiece::King:   return 'k';
    default:                       return 'q'; // fallback
    }
}

// FEN'deki karakter → EFlameChessSide
static EFlameChessSide CharToSide(char c)
{
    if (isupper(c)) return EFlameChessSide::White;
    if (islower(c)) return EFlameChessSide::Black;
    return EFlameChessSide::None;
}

// MoveType int → EFlameMoveType
static EFlameMoveType IntToMoveType(int t)
{
    switch (t)
    {
    case 2: return EFlameMoveType::Capture;
    case 3: return EFlameMoveType::DoublePush;
    case 4: return EFlameMoveType::EnPassant;
    case 5: return EFlameMoveType::Capture;      // PawnCapture
    case 6: return EFlameMoveType::KingsideCastling;
    case 7: return EFlameMoveType::QueensideCastling;
    case 8: return EFlameMoveType::Promotion;
    default: return EFlameMoveType::Normal;
    }
}

// Tahta verisini TArray olarak çek
static TArray<FFlameSquareInfo> FetchBoardState()
{
    TArray<FFlameSquareInfo> Result;
    Result.Reserve(64);

    FString FEN = FString(UTF8_TO_TCHAR(Backend()->GetFEN().c_str()));

    // FEN'in piece placement kısmını parse et
    FString PiecePlacement = FEN.Left(FEN.Find(TEXT(" ")));

    int32 File = 1;
    int32 Rank = 8;

    for (int32 i = 0; i < PiecePlacement.Len(); i++)
    {
        TCHAR c = PiecePlacement[i];

        if (c == '/')
        {
            Rank--;
            File = 1;
        }
        else if (c >= '1' && c <= '8')
        {
            int32 EmptyCount = c - '0';
            for (int32 j = 0; j < EmptyCount; j++)
            {
                Result.Add(MakeSquareInfo(File, Rank, 
                    EFlameChessPiece::Empty, EFlameChessSide::None));
                File++;
            }
        }
        else
        {
            EFlameChessPiece Piece = CharToPiece((char)c);
            EFlameChessSide Side = CharToSide((char)c);
            Result.Add(MakeSquareInfo(File, Rank, Piece, Side));
            File++;
        }
    }

    return Result;
}

// ─── Core ─────────────────────────────────────────────────

void UFlameBotWrapper::InitEngine()
{
    // Motor ilk kullanimda (ya da SetBackend ile) kurulur; burada bir sey ayirmayiz.
}

void UFlameBotWrapper::NewGame()
{
    Backend()->NewGame();
}

// ─── Motor Seçimi ─────────────────────────────────────────

bool UFlameBotWrapper::SetBackend(EFlameBackend Id)
{
    FScopeLock Lock(&GBackendLock);
    if (GBackend && GBackendId == Id) return false;
    EFlameBackend Actual = Id;
    FBackendPtr NewBackend = CreateBackend(Actual);
    GBackend = NewBackend; // eski motor, varsa devam eden aramasi bitince serbest kalir
    GBackendId = Actual;
    return true;
}

EFlameBackend UFlameBotWrapper::GetBackend()
{
    Backend();
    FScopeLock Lock(&GBackendLock);
    return GBackendId;
}

FString UFlameBotWrapper::GetBackendName()
{
    return FString(UTF8_TO_TCHAR(Backend()->Name()));
}

void UFlameBotWrapper::ReplayGame(const TArray<FString>& UciMoves, const FString& FallbackFen)
{
    FBackendPtr B = Backend();
    B->NewGame();
    bool bOk = true;
    for (const FString& Uci : UciMoves)
    {
        if (!B->MakeMove(TCHAR_TO_UTF8(*Uci))) { bOk = false; break; }
    }
    if (FallbackFen.IsEmpty()) return;

    // Taş dizilişi ve sıra, beklenen konumla aynı mı? Değilse FEN ile kur.
    auto Key = [](const FString& Fen)
    {
        TArray<FString> P;
        Fen.ParseIntoArrayWS(P);
        return P.Num() >= 2 ? P[0] + TEXT(" ") + P[1] : Fen;
    };
    if (!bOk || Key(FString(UTF8_TO_TCHAR(B->GetFEN().c_str()))) != Key(FallbackFen))
    {
        B->SetPosition(TCHAR_TO_UTF8(*FallbackFen));
    }
}

void UFlameBotWrapper::DevStartCrossCheck(const FString& OutPath, int32 Games, int32 Seed)
{
    AsyncTask(ENamedThreads::AnyBackgroundThreadNormalTask, [OutPath, Games, Seed]()
    {
        const FString Report = FlameBackendDev::RunCrossCheck(Games, Seed);
        FFileHelper::SaveStringToFile(Report, *OutPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    });
}

void UFlameBotWrapper::DevStartDepth(const FString& OutPath, bool bIgnis, int32 LimitMs)
{
    // Bot aramasiyla ayni is parcacigi turu: gozlukte oyundaki kosulu olcer.
    AsyncTask(ENamedThreads::AnyBackgroundThreadNormalTask, [OutPath, bIgnis, LimitMs]()
    {
        FlameBackendDev::RunDepth(OutPath, bIgnis, LimitMs);
    });
}

void UFlameBotWrapper::DevStartMatch(const FString& OutPath, int32 TimeMs, int32 Depth, int32 Games)
{
    AsyncTask(ENamedThreads::AnyBackgroundThreadNormalTask, [OutPath, TimeMs, Depth, Games]()
    {
        const FString Report = FlameBackendDev::RunMatch(TimeMs, Depth, Games);
        FFileHelper::SaveStringToFile(Report, *OutPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    });
}

FString UFlameBotWrapper::DevTraceGame(const FString& WhiteMoves, const FString& OutDir, int32 TimeMs, int32 Depth)
{
    return FlameBackendDev::RunTraceGame(WhiteMoves, OutDir, TimeMs, Depth);
}

// ─── Tahta Durumu ─────────────────────────────────────────

TArray<FFlameSquareInfo> UFlameBotWrapper::GetBoardState()
{
    return FetchBoardState();
}

FFlameSquareInfo UFlameBotWrapper::GetSquareInfo(const FString& SquareName)
{
    TArray<FFlameSquareInfo> Board = FetchBoardState();
    for (const FFlameSquareInfo& Info : Board)
    {
        if (Info.SquareName == SquareName)
            return Info;
    }
    return FFlameSquareInfo();
}

EFlameChessSide UFlameBotWrapper::GetTurn()
{
    return (Backend()->GetTurn() == 'w') ? EFlameChessSide::White : EFlameChessSide::Black;
}

EFlameGameState UFlameBotWrapper::GetGameState()
{
    switch (Backend()->GetGameState())
    {
    case 1:  return EFlameGameState::Checkmate;
    case 2:  return EFlameGameState::Stalemate;
    default: return EFlameGameState::Ongoing;
    }
}

bool UFlameBotWrapper::IsInCheck()
{
    return Backend()->IsInCheck();
}

// ─── Hamle Sistemi ────────────────────────────────────────

TArray<FString> UFlameBotWrapper::GetLegalMovesForSquare(const FString& SquareName)
{
    TArray<FString> Result;
    const FString MovesStr = FString(UTF8_TO_TCHAR(Backend()->GetLegalMoves(TCHAR_TO_UTF8(*SquareName)).c_str()));
    if (MovesStr.IsEmpty()) return Result;
    MovesStr.ParseIntoArray(Result, TEXT(" "), true);
    return Result;
}

FFlameMove UFlameBotWrapper::MakePlayerMove(const FString& FromSquare, const FString& ToSquare)
{
    FFlameMove Result;
    Result.FromSquare = FromSquare;
    Result.ToSquare = ToSquare;

    const FString UCIMove = FromSquare + ToSquare;
    if (!Backend()->MakeMove(TCHAR_TO_UTF8(*UCIMove)))
    {
        Result.bIsValid = false;
        return Result;
    }

    Result.bIsValid = true;

    // Hamle tipini belirle (rok kontrolü)
    if (FromSquare == TEXT("e1") && ToSquare == TEXT("g1"))
        Result.MoveType = EFlameMoveType::KingsideCastling;
    else if (FromSquare == TEXT("e1") && ToSquare == TEXT("c1"))
        Result.MoveType = EFlameMoveType::QueensideCastling;
    else if (FromSquare == TEXT("e8") && ToSquare == TEXT("g8"))
        Result.MoveType = EFlameMoveType::KingsideCastling;
    else if (FromSquare == TEXT("e8") && ToSquare == TEXT("c8"))
        Result.MoveType = EFlameMoveType::QueensideCastling;
    else
        Result.MoveType = EFlameMoveType::Normal;

    return Result;
}

FFlameMove UFlameBotWrapper::PromotePawn(const FString& FromSquare, const FString& ToSquare, EFlameChessPiece PromoteTo)
{
    FFlameMove Result;
    Result.FromSquare = FromSquare;
    Result.ToSquare = ToSquare;

    const char promoChar = PieceToChar(PromoteTo);
    const FString UCIMove = FromSquare + ToSquare + FString::Printf(TEXT("%c"), promoChar);

    Result.bIsValid = Backend()->MakeMove(TCHAR_TO_UTF8(*UCIMove));
    Result.MoveType = EFlameMoveType::Promotion;
    Result.PromotedTo = PromoteTo;

    return Result;
}

// UCI hamlesini FFlameMove'a çevirir (uygulamadan).
static FFlameMove BotMoveFromUci(const FString& UCIMove)
{
    FFlameMove Result;
    if (UCIMove.IsEmpty() || UCIMove == TEXT("0000"))
    {
        Result.bIsValid = false;
        return Result;
    }

    Result.FromSquare = UCIMove.Left(2);
    Result.ToSquare   = UCIMove.Mid(2, 2);

    if (UCIMove.Len() >= 5)
    {
        Result.MoveType   = EFlameMoveType::Promotion;
        Result.PromotedTo = PromoCharToPiece(UCIMove[4]);
    }
    else if (Result.FromSquare == TEXT("e1") && Result.ToSquare == TEXT("g1"))
        Result.MoveType = EFlameMoveType::KingsideCastling;
    else if (Result.FromSquare == TEXT("e1") && Result.ToSquare == TEXT("c1"))
        Result.MoveType = EFlameMoveType::QueensideCastling;
    else if (Result.FromSquare == TEXT("e8") && Result.ToSquare == TEXT("g8"))
        Result.MoveType = EFlameMoveType::KingsideCastling;
    else if (Result.FromSquare == TEXT("e8") && Result.ToSquare == TEXT("c8"))
        Result.MoveType = EFlameMoveType::QueensideCastling;
    else
        Result.MoveType = EFlameMoveType::Normal;

    Result.bIsValid = true;
    return Result;
}

FFlameMove UFlameBotWrapper::MakeBotMove(int32 MoveTimeMs, int32 MaxDepth)
{
    FBackendPtr B = Backend();
    const FString UCIMove = FString(UTF8_TO_TCHAR(B->GetBestMove(MoveTimeMs, MaxDepth).c_str()));
    FFlameMove Result = BotMoveFromUci(UCIMove);
    if (Result.bIsValid) B->MakeMove(TCHAR_TO_UTF8(*UCIMove)); // hamleyi uygula
    return Result;
}

// ─── Kayıt / Yükleme ──────────────────────────────────────

FString UFlameBotWrapper::SaveGame()
{
    return FString(UTF8_TO_TCHAR(Backend()->GetFEN().c_str()));
}

TArray<FFlameSquareInfo> UFlameBotWrapper::LoadGame(const FString& FEN)
{
    Backend()->SetPosition(TCHAR_TO_UTF8(*FEN));
    return FetchBoardState();
}

void UFlameBotWrapper::MakeBotMoveAsync(int32 MoveTimeMs, int32 MaxDepth)
{
    // Parametreleri kopyala, lambda yakalar. Etkin motor paylaşımlı işaretçiyle tutulur: arama bitmeden yıkılmaz.
    const int32 CapturedTime = MoveTimeMs;
    const int32 CapturedDepth = MaxDepth;
    FBackendPtr B = Backend();
    UFlameBotWrapper* Self = this;

    AsyncTask(ENamedThreads::AnyBackgroundThreadNormalTask, [Self, B, CapturedTime, CapturedDepth]()
    {
        // Arka planda bot düşünür
        const FString UCIMove = FString(UTF8_TO_TCHAR(B->GetBestMove(CapturedTime, CapturedDepth).c_str()));

        FFlameMove Result = BotMoveFromUci(UCIMove);
        if (Result.bIsValid)
        {
            bool bStillActive;
            {
                FScopeLock Lock(&GBackendLock);
                bStillActive = (GBackend == B);
            }
            // Motor arada değiştirildiyse hamle uygulanmaz (aynı anda tek motor kuralı).
            if (bStillActive) B->MakeMove(TCHAR_TO_UTF8(*UCIMove));
            else Result.bIsValid = false;
        }

        // Game Thread'e dön, eventi tetikle
        AsyncTask(ENamedThreads::GameThread, [Self, Result]()
        {
            if (IsValid(Self))
            {
                Self->OnBotMoveReady.Broadcast(Result);
            }
        });
    });
}
