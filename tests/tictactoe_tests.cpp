#include <catch2/catch_test_macros.hpp>
#include "tictactoe.hpp"

namespace {
Move cellMove(int cellIndex) {
    return Move{{cellIndex}};
}
}

TEST_CASE("new game starts with player 0 and is in progress") {
    TicTacToe game;
    REQUIRE(game.currentPlayer() == 0);
    REQUIRE(game.result().status == Status::InProgress);
    REQUIRE(game.cellOwner(4) == TicTacToe::kEmptyCell);
}

TEST_CASE("legal move marks the cell and passes the turn") {
    TicTacToe game;
    REQUIRE(game.apply(0, cellMove(4)));
    REQUIRE(game.cellOwner(4) == 0);
    REQUIRE(game.currentPlayer() == 1);
}

TEST_CASE("move on an occupied cell is rejected and changes nothing") {
    TicTacToe game;
    game.apply(0, cellMove(4));
    REQUIRE_FALSE(game.apply(1, cellMove(4)));
    REQUIRE(game.cellOwner(4) == 0);
    REQUIRE(game.currentPlayer() == 1);
}

TEST_CASE("move by the wrong player is rejected") {
    TicTacToe game;
    REQUIRE_FALSE(game.apply(1, cellMove(0)));
    REQUIRE(game.cellOwner(0) == TicTacToe::kEmptyCell);
}

TEST_CASE("move outside the board is rejected") {
    TicTacToe game;
    REQUIRE_FALSE(game.apply(0, cellMove(-1)));
    REQUIRE_FALSE(game.apply(0, cellMove(9)));
}

TEST_CASE("move with a wrong number of values is rejected") {
    TicTacToe game;
    REQUIRE_FALSE(game.apply(0, Move{{}}));
    REQUIRE_FALSE(game.apply(0, Move{{0, 1}}));
}

TEST_CASE("player 0 wins with a full top row") {
    TicTacToe game;
    game.apply(0, cellMove(0));
    game.apply(1, cellMove(3));
    game.apply(0, cellMove(1));
    game.apply(1, cellMove(4));
    game.apply(0, cellMove(2));
    REQUIRE(game.result().status == Status::Won);
    REQUIRE(game.result().winner == 0);
}

TEST_CASE("no move is allowed after the game ended") {
    TicTacToe game;
    game.apply(0, cellMove(0));
    game.apply(1, cellMove(3));
    game.apply(0, cellMove(1));
    game.apply(1, cellMove(4));
    game.apply(0, cellMove(2));
    REQUIRE_FALSE(game.apply(1, cellMove(8)));
    REQUIRE(game.cellOwner(8) == TicTacToe::kEmptyCell);
}

TEST_CASE("full board without a winner is a draw") {
    TicTacToe game;
    int drawSequence[9] = {0, 1, 2, 4, 3, 5, 7, 6, 8};
    int player = 0;
    for (int cellIndex : drawSequence) {
        REQUIRE(game.apply(player, cellMove(cellIndex)));
        player = 1 - player;
    }
    REQUIRE(game.result().status == Status::Draw);
    REQUIRE(game.result().winner == -1);
}
TEST_CASE("the view shows the board to everyone") {
    TicTacToe game;
    game.apply(0, cellMove(4));
    nlohmann::json playerView = game.viewFor(1);
    CHECK(playerView["board"][4] == 0);
    CHECK(playerView["board"][0] == TicTacToe::kEmptyCell);
    CHECK(game.viewFor(-1) == playerView);
}

namespace {
TicTacToe playCells(std::initializer_list<int> cells) {
    TicTacToe game;
    for (int cellIndex : cells) game.apply(game.currentPlayer(), cellMove(cellIndex));
    return game;
}
}

TEST_CASE("the hard computer takes a winning move") {
    TicTacToe game = playCells({0, 3, 1, 4});
    std::mt19937 randomEngine(1);
    auto move = game.computerMove(ComputerLevel::Hard, randomEngine);
    REQUIRE(move.has_value());
    CHECK(move->values == std::vector<int>{2});
}

TEST_CASE("the hard computer blocks the opponent") {
    TicTacToe game = playCells({0, 4, 1});
    std::mt19937 randomEngine(1);
    auto move = game.computerMove(ComputerLevel::Hard, randomEngine);
    REQUIRE(move.has_value());
    CHECK(move->values == std::vector<int>{2});
}

TEST_CASE("two hard computers always draw") {
    TicTacToe game;
    std::mt19937 randomEngine(1);
    while (game.result().status == Status::InProgress) {
        auto move = game.computerMove(ComputerLevel::Hard, randomEngine);
        REQUIRE(move.has_value());
        REQUIRE(game.apply(game.currentPlayer(), *move));
    }
    CHECK(game.result().status == Status::Draw);
}

TEST_CASE("easy and medium computers always choose a legal move") {
    std::mt19937 randomEngine(7);
    for (ComputerLevel level : {ComputerLevel::Easy, ComputerLevel::Medium}) {
        for (int gameNumber = 0; gameNumber < 20; ++gameNumber) {
            TicTacToe game;
            while (game.result().status == Status::InProgress) {
                auto move = game.computerMove(level, randomEngine);
                REQUIRE(move.has_value());
                REQUIRE(game.apply(game.currentPlayer(), *move));
            }
        }
    }
}

TEST_CASE("the computer has no move when the game is over") {
    TicTacToe game = playCells({0, 3, 1, 4, 2});
    std::mt19937 randomEngine(1);
    CHECK_FALSE(game.computerMove(ComputerLevel::Hard, randomEngine).has_value());
    CHECK(game.supportsComputer());
}