#include "tictactoe.hpp"
#include <algorithm>
#include <climits>

namespace {
// שמונה השורות המנצחות: 3 שורות, 3 עמודות, 2 אלכסונים (אינדקסי תאים).
const int kWinningLines[8][3] = {
    {0, 1, 2}, {3, 4, 5}, {6, 7, 8},
    {0, 3, 6}, {1, 4, 7}, {2, 5, 8},
    {0, 4, 8}, {2, 4, 6}};
}

Result TicTacToe::result() const {
    for (const auto& line : kWinningLines) {
        int firstCellOwner = board_[line[0]];
        bool lineIsOwnedByOnePlayer =
            firstCellOwner != kEmptyCell &&
            firstCellOwner == board_[line[1]] &&
            firstCellOwner == board_[line[2]];
        if (lineIsOwnedByOnePlayer) return {Status::Won, firstCellOwner};
    }
    if (movesPlayed_ == 9) return {Status::Draw, -1};
    return {};
}

bool TicTacToe::isLegal(int player, const Move& move) const {
    if (result().status != Status::InProgress) return false;  // המשחק נגמר
    if (player != playerToMove_) return false;                // לא התור שלו
    if (move.values.size() != 1) return false;                // צריך מספר אחד
    int chosenCell = move.values[0];
    if (chosenCell < 0 || chosenCell > 8) return false;       // מחוץ ללוח
    return board_[chosenCell] == kEmptyCell;                  // התא חייב להיות ריק
}

bool TicTacToe::apply(int player, const Move& move) {
    if (!isLegal(player, move)) return false;
    board_[move.values[0]] = player;
    ++movesPlayed_;
    playerToMove_ = 1 - playerToMove_;  // מחליף בין 0 ל-1
    return true;
}
nlohmann::json TicTacToe::viewFor(int) const {
    return nlohmann::json{{"board", board_}};
}

namespace {
const int kWinScore = 10;

std::vector<int> legalCells(const TicTacToe& game) {
    std::vector<int> cells;
    for (int cellIndex = 0; cellIndex < 9; ++cellIndex) {
        if (game.isLegal(game.currentPlayer(), Move{{cellIndex}})) cells.push_back(cellIndex);
    }
    return cells;
}

int minimaxScore(const TicTacToe& game, int computerPlayer, int depth) {
    Result result = game.result();
    if (result.status == Status::Won) {
        return result.winner == computerPlayer ? kWinScore - depth : depth - kWinScore;
    }
    if (result.status == Status::Draw) return 0;

    const bool computerToMove = game.currentPlayer() == computerPlayer;
    int bestScore = computerToMove ? INT_MIN : INT_MAX;
    for (int cellIndex : legalCells(game)) {
        TicTacToe nextGame = game;
        nextGame.apply(nextGame.currentPlayer(), Move{{cellIndex}});
        int score = minimaxScore(nextGame, computerPlayer, depth + 1);
        bestScore = computerToMove ? std::max(bestScore, score) : std::min(bestScore, score);
    }
    return bestScore;
}

int bestCell(const TicTacToe& game, const std::vector<int>& cells) {
    const int computerPlayer = game.currentPlayer();
    int chosenCell = cells.front();
    int bestScore = INT_MIN;
    for (int cellIndex : cells) {
        TicTacToe nextGame = game;
        nextGame.apply(computerPlayer, Move{{cellIndex}});
        int score = minimaxScore(nextGame, computerPlayer, 1);
        if (score > bestScore) {
            bestScore = score;
            chosenCell = cellIndex;
        }
    }
    return chosenCell;
}
}

std::optional<Move> TicTacToe::computerMove(ComputerLevel level, std::mt19937& randomEngine) const {
    std::vector<int> cells = legalCells(*this);
    if (cells.empty()) return std::nullopt;

    bool playBest = level == ComputerLevel::Hard;
    if (level == ComputerLevel::Medium) playBest = std::bernoulli_distribution(0.5)(randomEngine);
    if (playBest) return Move{{bestCell(*this, cells)}};

    std::uniform_int_distribution<std::size_t> pickCell(0, cells.size() - 1);
    return Move{{cells[pickCell(randomEngine)]}};
}