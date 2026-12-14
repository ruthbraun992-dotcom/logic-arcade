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
TEST_CASE("register and login messages are parsed with all their fields") {
    auto registration = parseClientMessage(
        R"({"type":"register","username":"Dana","password":"secret-pass","inviteCode":"abc"})");
    REQUIRE(registration.has_value());
    REQUIRE(registration->registerAccount.has_value());
    CHECK(registration->registerAccount->username == "Dana");
    CHECK(registration->registerAccount->password == "secret-pass");
    CHECK(registration->registerAccount->inviteCode == "abc");

    auto login = parseClientMessage(R"({"type":"login","username":"Dana","password":"secret-pass"})");
    REQUIRE(login.has_value());
    REQUIRE(login->login.has_value());
    CHECK(login->login->username == "Dana");
}

TEST_CASE("register and login with missing or non-string fields are rejected") {
    REQUIRE_FALSE(parseClientMessage(
        R"({"type":"register","username":"Dana","password":"secret-pass"})").has_value());
    REQUIRE_FALSE(parseClientMessage(R"({"type":"login","username":"Dana","password":5})").has_value());
}

TEST_CASE("create_room needs no name and join_room needs a room id") {
    auto create = parseClientMessage(R"({"type":"create_room"})");
    REQUIRE(create.has_value());
    CHECK(create->createRoom.has_value());

    auto join = parseClientMessage(R"({"type":"join_room","roomId":"abc"})");
    REQUIRE(join.has_value());
    REQUIRE(join->joinRoom.has_value());
    CHECK(join->joinRoom->roomId == "abc");
    CHECK_FALSE(parseClientMessage(R"({"type":"join_room"})").has_value());
}
TEST_CASE("resume_session and logout are parsed with a token and rejected without one") {
    auto resume = parseClientMessage(R"({"type":"resume_session","token":"abc"})");
    REQUIRE(resume.has_value());
    REQUIRE(resume->resumeSession.has_value());
    CHECK(resume->resumeSession->token == "abc");

    auto logout = parseClientMessage(R"({"type":"logout","token":"abc"})");
    REQUIRE(logout.has_value());
    REQUIRE(logout->logout.has_value());
    CHECK(logout->logout->token == "abc");

    CHECK_FALSE(parseClientMessage(R"({"type":"resume_session"})").has_value());
    CHECK_FALSE(parseClientMessage(R"({"type":"logout","token":5})").has_value());
}

TEST_CASE("logged_in message carries the username and the session token") {
    auto parsed = nlohmann::json::parse(makeLoggedInMessage("Dana", "abc"));
    CHECK(parsed["type"] == "logged_in");
    CHECK(parsed["username"] == "Dana");
    CHECK(parsed["sessionToken"] == "abc");
}
TEST_CASE("watch_room needs a room id and play needs nothing") {
    auto watch = parseClientMessage(R"({"type":"watch_room","roomId":"abc"})");
    REQUIRE(watch.has_value());
    REQUIRE(watch->watchRoom.has_value());
    CHECK(watch->watchRoom->roomId == "abc");
    CHECK_FALSE(parseClientMessage(R"({"type":"watch_room"})").has_value());

    auto play = parseClientMessage(R"({"type":"play"})");
    REQUIRE(play.has_value());
    CHECK(play->play.has_value());
}

TEST_CASE("spectating, room_closed and the spectator count in the state") {
    auto spectating = nlohmann::json::parse(makeSpectatingMessage("abc"));
    CHECK(spectating["type"] == "spectating");
    CHECK(spectating["roomId"] == "abc");
    CHECK(nlohmann::json::parse(makeRoomClosedMessage())["type"] == "room_closed");

    std::array<int, 9> board;
    board.fill(-1);
    auto state = nlohmann::json::parse(makeStateMessage(board, 0, Result{}, {}, {true, true}, 3));
    CHECK(state["spectatorCount"] == 3);
}
TEST_CASE("rematch, swap, their declines and leave_room need no fields") {
    CHECK(parseClientMessage(R"({"type":"rematch"})")->rematch.has_value());
    CHECK(parseClientMessage(R"({"type":"swap"})")->swap.has_value());
    CHECK(parseClientMessage(R"({"type":"decline_rematch"})")->declineRematch.has_value());
    CHECK(parseClientMessage(R"({"type":"decline_swap"})")->declineSwap.has_value());
    CHECK(parseClientMessage(R"({"type":"leave_room"})")->leaveRoom.has_value());
}

TEST_CASE("the state carries the pending requests and left_room has its type") {
    std::array<int, 9> board;
    board.fill(-1);
    auto state = nlohmann::json::parse(
        makeStateMessage(board, 0, Result{}, {}, {true, true}, 0, {true, false}, {false, true}));
    CHECK(state["rematchRequested"][0] == true);
    CHECK(state["rematchRequested"][1] == false);
    CHECK(state["swapRequested"][1] == true);
    CHECK(nlohmann::json::parse(makeLeftRoomMessage())["type"] == "left_room");
}