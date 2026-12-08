#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include "protocol.hpp"

TEST_CASE("valid join message is parsed with its display name") {
    auto message = parseClientMessage(R"({"type":"join","displayName":"Dad"})");
    REQUIRE(message.has_value());
    REQUIRE(message->join.has_value());
    REQUIRE(message->join->displayName == "Dad");
}

TEST_CASE("join with empty or too long name is rejected") {
    REQUIRE_FALSE(parseClientMessage(R"({"type":"join","displayName":""})").has_value());
    std::string longName(21, 'a');
    REQUIRE_FALSE(parseClientMessage(R"({"type":"join","displayName":")" + longName + R"("})").has_value());
}

TEST_CASE("valid move message is parsed into a one-value move") {
    auto message = parseClientMessage(R"({"type":"move","cell":4})");
    REQUIRE(message.has_value());
    REQUIRE(message->move.has_value());
    REQUIRE(message->move->move.values == std::vector<int>{4});
}

TEST_CASE("broken or unknown messages are rejected") {
    REQUIRE_FALSE(parseClientMessage("not json").has_value());
    REQUIRE_FALSE(parseClientMessage(R"({"cell":4})").has_value());
    REQUIRE_FALSE(parseClientMessage(R"({"type":"move","cell":"four"})").has_value());
    REQUIRE_FALSE(parseClientMessage(R"({"type":"dance"})").has_value());
}

TEST_CASE("state message contains board, turn and status") {
    std::array<int, 9> board;
    board.fill(-1);
    board[4] = 0;
    auto parsed = nlohmann::json::parse(makeStateMessage(board, 1, Result{}));
    REQUIRE(parsed["type"] == "state");
    REQUIRE(parsed["board"][4] == 0);
    REQUIRE(parsed["playerToMove"] == 1);
    REQUIRE(parsed["status"] == "inProgress");
}