#include "game_catalog.hpp"
#include "tictactoe.hpp"

std::unique_ptr<Game> createGame(const std::string& gameName) {
    if (gameName == "tictactoe") return std::make_unique<TicTacToe>();
    return nullptr;
}

bool isKnownGame(const std::string& gameName) {
    return createGame(gameName) != nullptr;
}