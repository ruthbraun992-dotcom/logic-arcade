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