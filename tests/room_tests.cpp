#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include "room.hpp"

namespace {
using nlohmann::json;

std::string joinText(const std::string& displayName) {
    return json{{"type", "join"}, {"displayName", displayName}}.dump();
}

std::string moveText(int cellIndex) {
    return json{{"type", "move"}, {"cell", cellIndex}}.dump();
}

std::vector<json> messagesTo(const std::vector<Outgoing>& outgoing, ConnectionId target) {
    std::vector<json> found;
    for (const Outgoing& message : outgoing) {
        if (message.target == target) found.push_back(json::parse(message.text));
    }
    return found;
}

const ConnectionId kDad = 10;
const ConnectionId kMom = 11;
const ConnectionId kThirdVisitor = 12;
const ConnectionId kNewDadConnection = 13;
const ConnectionId kGrandma = 14;
}

TEST_CASE("first joiner gets seat 0 and second gets seat 1 with names in state") {
    Room room;
    auto firstJoin = room.handleMessage(kDad, joinText("Dad"));
    auto toDad = messagesTo(firstJoin, kDad);
    REQUIRE(toDad.size() == 2);
    REQUIRE(toDad[0]["type"] == "joined");
    REQUIRE(toDad[0]["playerNumber"] == 0);
    REQUIRE(toDad[1]["type"] == "state");

    auto secondJoin = room.handleMessage(kMom, joinText("Mom"));
    auto toMom = messagesTo(secondJoin, kMom);
    REQUIRE(toMom[0]["type"] == "joined");
    REQUIRE(toMom[0]["playerNumber"] == 1);
    auto stateToDad = messagesTo(secondJoin, kDad);
    REQUIRE(stateToDad.size() == 1);
    REQUIRE(stateToDad[0]["playerNames"][0] == "Dad");
    REQUIRE(stateToDad[0]["playerNames"][1] == "Mom");
}

TEST_CASE("third joiner is rejected and a repeated join is rejected") {
    Room room;
    room.handleMessage(kDad, joinText("Dad"));
    auto repeated = room.handleMessage(kDad, joinText("Dad"));
    REQUIRE(messagesTo(repeated, kDad)[0]["reason"] == "already joined");

    room.handleMessage(kMom, joinText("Mom"));
    auto third = room.handleMessage(kThirdVisitor, joinText("Guest"));
    REQUIRE(third.size() == 1);
    REQUIRE(messagesTo(third, kThirdVisitor)[0]["reason"] == "room is full");
}

TEST_CASE("move is rejected before joining and before an opponent arrives") {
    Room room;
    auto beforeJoin = room.handleMessage(kDad, moveText(4));
    REQUIRE(messagesTo(beforeJoin, kDad)[0]["reason"] == "join before moving");

    room.handleMessage(kDad, joinText("Dad"));
    auto alone = room.handleMessage(kDad, moveText(4));
    REQUIRE(messagesTo(alone, kDad)[0]["reason"] == "waiting for an opponent");
}

TEST_CASE("legal move sends the new state to both players") {
    Room room;
    room.handleMessage(kDad, joinText("Dad"));
    room.handleMessage(kMom, joinText("Mom"));
    auto outgoing = room.handleMessage(kDad, moveText(4));
    REQUIRE(outgoing.size() == 2);
    for (ConnectionId player : {kDad, kMom}) {
        auto messages = messagesTo(outgoing, player);
        REQUIRE(messages.size() == 1);
        REQUIRE(messages[0]["board"][4] == 0);
        REQUIRE(messages[0]["playerToMove"] == 1);
    }
}

TEST_CASE("illegal moves are answered only to the sender") {
    Room room;
    room.handleMessage(kDad, joinText("Dad"));
    room.handleMessage(kMom, joinText("Mom"));

    auto wrongTurn = room.handleMessage(kMom, moveText(0));
    REQUIRE(wrongTurn.size() == 1);
    REQUIRE(messagesTo(wrongTurn, kMom)[0]["reason"] == "illegal move");

    room.handleMessage(kDad, moveText(4));
    auto occupiedCell = room.handleMessage(kMom, moveText(4));
    REQUIRE(occupiedCell.size() == 1);
    REQUIRE(messagesTo(occupiedCell, kMom)[0]["reason"] == "illegal move");
}

TEST_CASE("garbage text gets an invalid message error") {
    Room room;
    auto outgoing = room.handleMessage(kDad, "garbage");
    REQUIRE(messagesTo(outgoing, kDad)[0]["reason"] == "invalid message");
}

TEST_CASE("disconnect keeps the seat and the game and notifies the opponent") {
    Room room;
    room.handleMessage(kDad, joinText("Dad"));
    room.handleMessage(kMom, joinText("Mom"));
    room.handleMessage(kDad, moveText(4));

    auto outgoing = room.handleDisconnect(kDad);
    REQUIRE(outgoing.size() == 1);
    auto stateToMom = messagesTo(outgoing, kMom)[0];
    REQUIRE(stateToMom["board"][4] == 0);
    REQUIRE(stateToMom["playerNames"][0] == "Dad");
    REQUIRE(stateToMom["playersConnected"][0] == false);

    auto guestJoin = room.handleMessage(kThirdVisitor, joinText("Guest"));
    REQUIRE(messagesTo(guestJoin, kThirdVisitor)[0]["reason"] == "room is full");
}

TEST_CASE("reconnecting by account restores the seat and the game") {
    Room room;
    room.handleMessage(kDad, joinText("Dad"));
    room.handleMessage(kMom, joinText("Mom"));
    room.handleMessage(kDad, moveText(4));
    room.handleDisconnect(kDad);
    CHECK(room.hasSeatFor("Dad"));
    CHECK_FALSE(room.connectionOfAccount("Dad").has_value());

    auto outgoing = room.reconnectAccount(kNewDadConnection, "Dad");
    auto toDad = messagesTo(outgoing, kNewDadConnection);
    REQUIRE(toDad.size() == 2);
    REQUIRE(toDad[0]["type"] == "joined");
    REQUIRE(toDad[0]["playerNumber"] == 0);
    REQUIRE(toDad[1]["board"][4] == 0);
    REQUIRE(messagesTo(outgoing, kMom)[0]["playersConnected"][0] == true);
    CHECK(room.connectionOfAccount("Dad") == kNewDadConnection);
}

TEST_CASE("an account without a seat cannot reconnect") {
    Room room;
    room.handleMessage(kDad, joinText("Dad"));
    CHECK_FALSE(room.hasSeatFor("Guest"));

    auto outgoing = room.reconnectAccount(kThirdVisitor, "Guest");
    REQUIRE(messagesTo(outgoing, kThirdVisitor)[0]["reason"] == "seat not found");
}

TEST_CASE("a seat is released only after the hold duration and the game is reset") {
    Room room;
    room.handleMessage(kDad, joinText("Dad"));
    room.handleMessage(kMom, joinText("Mom"));
    room.handleMessage(kDad, moveText(4));
    const TimePoint disconnectTime = Clock::now();
    room.handleDisconnect(kDad, disconnectTime);

    CHECK(room.releaseExpiredSeats(disconnectTime + kSeatHoldDuration - std::chrono::seconds(1)).empty());

    auto outgoing = room.releaseExpiredSeats(disconnectTime + kSeatHoldDuration);
    REQUIRE(outgoing.size() == 1);
    auto stateToMom = messagesTo(outgoing, kMom)[0];
    CHECK(stateToMom["board"][4] == -1);
    CHECK(stateToMom["playerNames"][0] == "");

    auto newJoin = room.handleMessage(kThirdVisitor, joinText("Guest"));
    REQUIRE(messagesTo(newJoin, kThirdVisitor)[0]["playerNumber"] == 0);
}
TEST_CASE("a spectator gets the state and the players see the spectator count") {
    Room room("abc");
    room.handleMessage(kDad, joinText("Dad"));
    room.handleMessage(kMom, joinText("Mom"));

    auto outgoing = room.addSpectator(kGrandma);
    auto toGrandma = messagesTo(outgoing, kGrandma);
    REQUIRE(toGrandma.size() == 2);
    CHECK(toGrandma[0]["type"] == "spectating");
    CHECK(toGrandma[0]["roomId"] == "abc");
    CHECK(toGrandma[1]["playerNames"][1] == "Mom");
    CHECK(messagesTo(outgoing, kDad)[0]["spectatorCount"] == 1);
    CHECK(room.hasSpectator(kGrandma));
}

TEST_CASE("a spectator cannot move and a repeated watch is rejected") {
    Room room;
    room.handleMessage(kDad, joinText("Dad"));
    room.handleMessage(kMom, joinText("Mom"));
    room.addSpectator(kGrandma);

    CHECK(messagesTo(room.handleMove(kGrandma, MoveRequest{Move{{4}}}), kGrandma)[0]["reason"] ==
          "spectators cannot move");
    CHECK(messagesTo(room.addSpectator(kGrandma), kGrandma)[0]["reason"] == "already joined");
    CHECK(messagesTo(room.addSpectator(kDad), kDad)[0]["reason"] == "already joined");
}

TEST_CASE("a disconnected spectator is removed and the count drops") {
    Room room;
    room.handleMessage(kDad, joinText("Dad"));
    room.addSpectator(kGrandma);

    auto outgoing = room.handleDisconnect(kGrandma);
    REQUIRE(outgoing.size() == 1);
    CHECK(messagesTo(outgoing, kDad)[0]["spectatorCount"] == 0);
    CHECK_FALSE(room.hasSpectator(kGrandma));
}

TEST_CASE("a spectator takes a free seat only when one exists") {
    Room room;
    room.handleMessage(kDad, joinText("Dad"));
    room.handleMessage(kMom, joinText("Mom"));
    room.addSpectator(kGrandma);
    CHECK(messagesTo(room.seatSpectator(kGrandma, "Grandma"), kGrandma)[0]["reason"] == "room is full");

    const TimePoint disconnectTime = Clock::now();
    room.handleDisconnect(kMom, disconnectTime);
    room.releaseExpiredSeats(disconnectTime + kSeatHoldDuration);

    auto outgoing = room.seatSpectator(kGrandma, "Grandma");
    auto toGrandma = messagesTo(outgoing, kGrandma);
    REQUIRE(toGrandma[0]["type"] == "joined");
    CHECK(toGrandma[0]["playerNumber"] == 1);
    CHECK_FALSE(room.hasSpectator(kGrandma));
    CHECK(room.spectators().empty());
}