#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include "room.hpp"

namespace {
using nlohmann::json;

std::string joinText(const std::string& displayName) {
    return json{{"type", "join"}, {"displayName", displayName}}.dump();
}

std::string moveText(int cellIndex) {
    return json{{"type", "move"}, {"values", {cellIndex}}}.dump();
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
        REQUIRE(messages[0]["view"]["board"][4] == 0);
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
    REQUIRE(stateToMom["view"]["board"][4] == 0);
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
    REQUIRE(toDad[1]["view"]["board"][4] == 0);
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
    CHECK(stateToMom["view"]["board"][4] == -1);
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
namespace {
void seatDadAndMom(Room& room) {
    room.handleMessage(kDad, joinText("Dad"));
    room.handleMessage(kMom, joinText("Mom"));
}

void playUntilDadWins(Room& room) {
    for (int cellIndex : {0, 3, 1, 4, 2}) {
        ConnectionId mover = (cellIndex == 3 || cellIndex == 4) ? kMom : kDad;
        room.handleMessage(mover, moveText(cellIndex));
    }
}
}

TEST_CASE("a rematch cannot be requested while the game is still running") {
    Room room;
    seatDadAndMom(room);
    room.handleMessage(kDad, moveText(4));
    auto outgoing = room.requestRematch(kDad);
    REQUIRE(outgoing.size() == 1);
    CHECK(messagesTo(outgoing, kDad)[0]["reason"] == "game is not over");
}

TEST_CASE("a rematch starts only when both players ask and the starting player alternates") {
    Room room;
    seatDadAndMom(room);
    playUntilDadWins(room);

    auto firstRequest = room.requestRematch(kDad);
    auto stateToMom = messagesTo(firstRequest, kMom);
    REQUIRE(stateToMom.size() == 1);
    CHECK(stateToMom[0]["rematchRequested"][0] == true);
    CHECK(stateToMom[0]["rematchRequested"][1] == false);
    CHECK(stateToMom[0]["status"] == "won");

    auto secondRequest = room.requestRematch(kMom);
    auto toDad = messagesTo(secondRequest, kDad);
    auto toMom = messagesTo(secondRequest, kMom);
    REQUIRE(toDad.size() == 2);
    REQUIRE(toMom.size() == 2);
    CHECK(toDad[0]["type"] == "joined");
    CHECK(toDad[0]["playerNumber"] == 1);
    CHECK(toMom[0]["playerNumber"] == 0);
    CHECK(toMom[1]["view"]["board"][0] == -1);
    CHECK(toMom[1]["status"] == "inProgress");
    CHECK(toMom[1]["playerNames"][0] == "Mom");
    CHECK(toMom[1]["rematchRequested"][0] == false);

    CHECK(messagesTo(room.handleMessage(kDad, moveText(0)), kDad)[0]["reason"] == "illegal move");
    CHECK(room.handleMessage(kMom, moveText(0)).size() == 2);
}

TEST_CASE("declining a rematch clears the request") {
    Room room;
    seatDadAndMom(room);
    playUntilDadWins(room);
    room.requestRematch(kDad);

    auto outgoing = room.declineRematch(kMom);
    CHECK(messagesTo(outgoing, kDad)[0]["rematchRequested"][0] == false);
    CHECK(room.declineRematch(kMom).empty());

    auto afterDecline = room.requestRematch(kMom);
    CHECK(messagesTo(afterDecline, kDad)[0]["type"] == "state");
}

TEST_CASE("a swap in the middle of a game restarts it with the seats swapped") {
    Room room;
    seatDadAndMom(room);
    room.handleMessage(kDad, moveText(4));

    auto firstRequest = room.requestSwap(kDad);
    CHECK(messagesTo(firstRequest, kMom)[0]["swapRequested"][0] == true);
    CHECK(messagesTo(firstRequest, kMom)[0]["view"]["board"][4] == 0);

    auto secondRequest = room.requestSwap(kMom);
    auto toMom = messagesTo(secondRequest, kMom);
    REQUIRE(toMom.size() == 2);
    CHECK(toMom[0]["playerNumber"] == 0);
    CHECK(toMom[1]["view"]["board"][4] == -1);
    CHECK(toMom[1]["swapRequested"][0] == false);
}

TEST_CASE("a swap after the game keeps the same player starting the next game") {
    Room room;
    seatDadAndMom(room);
    playUntilDadWins(room);
    room.requestRematch(kMom);
    room.requestSwap(kDad);

    auto outgoing = room.requestSwap(kMom);
    auto toDad = messagesTo(outgoing, kDad);
    REQUIRE(toDad.size() == 2);
    CHECK(toDad[0]["playerNumber"] == 0);
    CHECK(toDad[1]["status"] == "inProgress");
    CHECK(toDad[1]["rematchRequested"][1] == false);
}

TEST_CASE("only seated players with an opponent can ask for a rematch or a swap") {
    Room room;
    room.handleMessage(kDad, joinText("Dad"));
    CHECK(messagesTo(room.requestSwap(kDad), kDad)[0]["reason"] == "waiting for an opponent");

    room.handleMessage(kMom, joinText("Mom"));
    room.addSpectator(kGrandma);
    CHECK(messagesTo(room.requestSwap(kGrandma), kGrandma)[0]["reason"] == "only players can do that");
    CHECK(messagesTo(room.requestRematch(kGrandma), kGrandma)[0]["reason"] == "only players can do that");
    CHECK(messagesTo(room.declineSwap(kGrandma), kGrandma)[0]["reason"] == "only players can do that");
}

TEST_CASE("a rematch request waits for a disconnected opponent and is shown when they return") {
    Room room;
    seatDadAndMom(room);
    playUntilDadWins(room);
    room.handleDisconnect(kMom);
    room.requestRematch(kDad);

    auto outgoing = room.reconnectAccount(kThirdVisitor, "Mom");
    CHECK(messagesTo(outgoing, kThirdVisitor)[1]["rematchRequested"][0] == true);
}

TEST_CASE("a released seat clears the pending requests") {
    Room room;
    seatDadAndMom(room);
    playUntilDadWins(room);
    room.requestRematch(kDad);
    const TimePoint disconnectTime = Clock::now();
    room.handleDisconnect(kMom, disconnectTime);

    auto outgoing = room.releaseExpiredSeats(disconnectTime + kSeatHoldDuration);
    auto stateToDad = messagesTo(outgoing, kDad)[0];
    CHECK(stateToDad["rematchRequested"][0] == false);
    CHECK(stateToDad["playerNames"][1] == "");
    CHECK(stateToDad["status"] == "inProgress");
}

TEST_CASE("leaving a seat frees it and resets the game") {
    Room room;
    seatDadAndMom(room);
    room.handleMessage(kDad, moveText(4));

    auto outgoing = room.leaveSeat(kMom);
    auto stateToDad = messagesTo(outgoing, kDad);
    REQUIRE(stateToDad.size() == 1);
    CHECK(stateToDad[0]["playerNames"][1] == "");
    CHECK(stateToDad[0]["view"]["board"][4] == -1);
    CHECK_FALSE(room.hasSeatFor("Mom"));
    CHECK(room.leaveSeat(kMom).empty());
}

TEST_CASE("joined, spectating and state carry the game name") {
    Room room("abc", "tictactoe");
    auto joined = messagesTo(room.handleMessage(kDad, joinText("Dad")), kDad);
    CHECK(joined[0]["game"] == "tictactoe");
    CHECK(joined[1]["game"] == "tictactoe");
    CHECK(joined[1]["playerNames"].size() == 2);
    CHECK(messagesTo(room.addSpectator(kGrandma), kGrandma)[0]["game"] == "tictactoe");
    CHECK(room.gameName() == "tictactoe");
}

TEST_CASE("a room cannot be built for an unknown game") {
    CHECK_THROWS(Room("abc", "nosuchgame"));
}

namespace {
int markedCells(const json& state) {
    int count = 0;
    for (const auto& cell : state["view"]["board"]) {
        if (cell != -1) ++count;
    }
    return count;
}
}

TEST_CASE("a computer room seats the computer and answers each move at once") {
    Room room("abc", "tictactoe", ComputerLevel::Hard);
    auto joined = messagesTo(room.handleMessage(kDad, joinText("Dad")), kDad);
    REQUIRE(joined.size() == 2);
    CHECK(joined[0]["playerNumber"] == 0);
    CHECK(joined[1]["playerNames"][1] == "Computer (Hard)");
    CHECK(joined[1]["playersAreComputer"][1] == true);
    CHECK(joined[1]["playersAreComputer"][0] == false);

    auto afterMove = room.handleMessage(kDad, moveText(4));
    REQUIRE(afterMove.size() == 1);
    auto state = messagesTo(afterMove, kDad)[0];
    CHECK(markedCells(state) == 2);
    CHECK(state["playerToMove"] == 0);
}

TEST_CASE("a computer room counts as full and as empty when the human leaves") {
    Room room("abc", "tictactoe", ComputerLevel::Easy);
    room.handleMessage(kDad, joinText("Dad"));
    CHECK(room.allSeatsTaken());
    CHECK_FALSE(room.isEmpty());
    CHECK(messagesTo(room.handleMessage(kMom, joinText("Mom")), kMom)[0]["reason"] == "room is full");
    CHECK_FALSE(room.hasSeatFor("Computer (Easy)"));

    room.leaveSeat(kDad);
    CHECK(room.isEmpty());
}

TEST_CASE("the computer agrees to a swap at once and moves first when it starts") {
    Room room("abc", "tictactoe", ComputerLevel::Hard);
    room.handleMessage(kDad, joinText("Dad"));
    room.handleMessage(kDad, moveText(4));

    auto outgoing = room.requestSwap(kDad);
    auto toDad = messagesTo(outgoing, kDad);
    REQUIRE(toDad.size() == 2);
    CHECK(toDad[0]["type"] == "joined");
    CHECK(toDad[0]["playerNumber"] == 1);
    CHECK(toDad[1]["playerNames"][0] == "Computer (Hard)");
    CHECK(markedCells(toDad[1]) == 1);
    CHECK(toDad[1]["playerToMove"] == 1);
    CHECK(toDad[1]["swapRequested"][0] == false);
}

TEST_CASE("the computer agrees to a rematch at once and starts the next game") {
    Room room("abc", "tictactoe", ComputerLevel::Hard);
    auto state = messagesTo(room.handleMessage(kDad, joinText("Dad")), kDad)[1];
    while (state["status"] == "inProgress") {
        int freeCell = 0;
        while (state["view"]["board"][freeCell] != -1) ++freeCell;
        state = messagesTo(room.handleMessage(kDad, moveText(freeCell)), kDad)[0];
    }

    auto toDad = messagesTo(room.requestRematch(kDad), kDad);
    REQUIRE(toDad.size() == 2);
    CHECK(toDad[0]["playerNumber"] == 1);
    CHECK(toDad[1]["status"] == "inProgress");
    CHECK(markedCells(toDad[1]) == 1);
}

TEST_CASE("a computer room can be built for tic tac toe") {
    CHECK_NOTHROW(Room("abc", "tictactoe", ComputerLevel::Medium));
}