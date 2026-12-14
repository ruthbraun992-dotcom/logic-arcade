#include "tictactoe.hpp"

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