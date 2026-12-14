#pragma once
#include <array>
#include "game.hpp"

class TicTacToe : public Game {
public:
    static constexpr int kEmptyCell = -1;  

    TicTacToe() { board_.fill(kEmptyCell); }

    int playerCount() const override { return 2; }
    int currentPlayer() const override { return playerToMove_; }
    bool isLegal(int player, const Move& move) const override;
    bool apply(int player, const Move& move) override;
    Result result() const override;
    nlohmann::json viewFor(int viewer) const override;
    bool supportsComputer() const override { return true; }
    std::optional<Move> computerMove(ComputerLevel level, std::mt19937& randomEngine) const override;

    int cellOwner(int cellIndex) const { return board_[cellIndex]; }

private:
    std::array<int, 9> board_;  
    int playerToMove_ = 0;      
    int movesPlayed_ = 0;       
};