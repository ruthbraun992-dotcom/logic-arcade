#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>
#include "room_manager.hpp"

using nlohmann::json;

namespace {
std::string createRoomText() {
    return json{{"type", "create_room"}, {"game", "tictactoe"}}.dump();
}

std::string joinRoomText(const std::string& roomId) {
    return json{{"type", "join_room"}, {"roomId", roomId}}.dump();
}

std::vector<Outgoing> createRoom(RoomManager& manager, ConnectionId connection, const std::string& accountName) {
    manager.logIn(connection, accountName);
    return manager.handleMessage(connection, createRoomText());
}

std::vector<Outgoing> joinRoom(RoomManager& manager, ConnectionId connection, const std::string& roomId,
                               const std::string& accountName) {
    manager.logIn(connection, accountName);
    return manager.handleMessage(connection, joinRoomText(roomId));
}

std::string moveText(int cell) {
    return json{{"type", "move"}, {"values", {cell}}}.dump();
}

std::string takeOverText() {
    return json{{"type", "take_over_seat"}}.dump();
}

std::string watchRoomText(const std::string& roomId) {
    return json{{"type", "watch_room"}, {"roomId", roomId}}.dump();
}

std::string playText() {
    return json{{"type", "play"}}.dump();
}

std::string typeOf(const Outgoing& message) {
    json parsed = json::parse(message.text);
    return parsed["type"].get<std::string>();
}

std::string reasonOf(const Outgoing& message) {
    json parsed = json::parse(message.text);
    return parsed["reason"].get<std::string>();
}

std::string roomIdFrom(const std::vector<Outgoing>& outgoing) {
    for (const Outgoing& message : outgoing) {
        json parsed = json::parse(message.text);
        if (parsed["type"] == "room_created") return parsed["roomId"].get<std::string>();
    }
    return "";
}

}

TEST_CASE("creating a room returns its id, the seat and the state") {
    RoomManager manager;
    std::vector<Outgoing> outgoing = createRoom(manager, 1, "Dana");

    REQUIRE(outgoing.size() == 3);
    CHECK(typeOf(outgoing[0]) == "room_created");
    CHECK(typeOf(outgoing[1]) == "joined");
    CHECK(typeOf(outgoing[2]) == "state");
    CHECK(roomIdFrom(outgoing).size() == 10);
}

TEST_CASE("two created rooms get different ids") {
    RoomManager manager;
    std::string firstId = roomIdFrom(createRoom(manager, 1, "A"));
    std::string secondId = roomIdFrom(createRoom(manager, 2, "B"));
    CHECK(firstId != secondId);
}

TEST_CASE("joining an existing room gives the second seat and updates both players") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));

    std::vector<Outgoing> outgoing = joinRoom(manager, 2, roomId, "Ron");

    REQUIRE(outgoing.size() == 3);
    CHECK(outgoing[0].target == 2);
    CHECK(typeOf(outgoing[0]) == "joined");
    CHECK(typeOf(outgoing[1]) == "state");
    CHECK(typeOf(outgoing[2]) == "state");
}

TEST_CASE("joining a missing room is rejected") {
    RoomManager manager;
    std::vector<Outgoing> outgoing = joinRoom(manager, 1, "nosuchroom", "Dana");

    REQUIRE(outgoing.size() == 1);
    CHECK(reasonOf(outgoing[0]) == "room not found");
}

TEST_CASE("joining a full room makes you a spectator") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "A"));
    joinRoom(manager, 2, roomId, "B");

    std::vector<Outgoing> outgoing = joinRoom(manager, 3, roomId, "C");

    REQUIRE(outgoing.size() == 4);
    CHECK(outgoing[0].target == 3);
    CHECK(typeOf(outgoing[0]) == "spectating");
    CHECK(json::parse(outgoing[1].text)["spectatorCount"] == 1);
}

TEST_CASE("a connection cannot create or join a second room") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "A"));

    std::vector<Outgoing> createAgain = createRoom(manager, 1, "A");
    std::vector<Outgoing> joinOwn = joinRoom(manager, 1, roomId, "A");

    REQUIRE(createAgain.size() == 1);
    CHECK(reasonOf(createAgain[0]) == "already in a room");
    REQUIRE(joinOwn.size() == 1);
    CHECK(reasonOf(joinOwn[0]) == "already in a room");
}

TEST_CASE("a move without a room is rejected") {
    RoomManager manager;
    std::vector<Outgoing> outgoing = manager.handleMessage(1, moveText(0));

    REQUIRE(outgoing.size() == 1);
    CHECK(reasonOf(outgoing[0]) == "join a room before moving");
}

TEST_CASE("the old join message is rejected") {
    RoomManager manager;
    std::string text = json{{"type", "join"}, {"displayName", "Dana"}}.dump();
    std::vector<Outgoing> outgoing = manager.handleMessage(1, text);

    REQUIRE(outgoing.size() == 1);
    CHECK(reasonOf(outgoing[0]) == "create or join a room first");
}

TEST_CASE("a move in one room does not reach the other room") {
    RoomManager manager;
    std::string firstRoomId = roomIdFrom(createRoom(manager, 1, "A1"));
    joinRoom(manager, 2, firstRoomId, "A2");
    std::string secondRoomId = roomIdFrom(createRoom(manager, 3, "B1"));
    joinRoom(manager, 4, secondRoomId, "B2");

    std::vector<Outgoing> outgoing = manager.handleMessage(1, moveText(0));

    REQUIRE(outgoing.size() == 2);
    for (const Outgoing& message : outgoing) {
        CHECK((message.target == 1 || message.target == 2));
        CHECK(typeOf(message) == "state");
    }
}

TEST_CASE("disconnecting an unknown connection does nothing") {
    RoomManager manager;
    CHECK(manager.handleDisconnect(99).empty());
}

TEST_CASE("creating a room above the limit is rejected") {
    RoomManager manager;
    for (std::size_t index = 0; index < kMaxRooms; ++index) {
        createRoom(manager, static_cast<ConnectionId>(index + 1), "Player" + std::to_string(index));
    }
    ConnectionId extraConnection = static_cast<ConnectionId>(kMaxRooms + 1);

    std::vector<Outgoing> outgoing = createRoom(manager, extraConnection, "Late");

    REQUIRE(outgoing.size() == 1);
    CHECK(outgoing[0].target == extraConnection);
    CHECK(reasonOf(outgoing[0]) == "all rooms are full, please try again later");
}
TEST_CASE("a disconnected seat stays reserved until the hold duration passes") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "A"));
    joinRoom(manager, 2, roomId, "B");
    const TimePoint disconnectTime = Clock::now();
    manager.handleDisconnect(2, disconnectTime);

    std::vector<Outgoing> whileReserved = joinRoom(manager, 3, roomId, "C");
    CHECK(typeOf(whileReserved[0]) == "spectating");
    CHECK(reasonOf(manager.handleMessage(3, playText())[0]) == "room is full");

    manager.sweepExpiredSeats(disconnectTime + kSeatHoldDuration);
    std::vector<Outgoing> afterExpiry = manager.handleMessage(3, playText());
    REQUIRE(afterExpiry.size() == 3);
    CHECK(typeOf(afterExpiry[0]) == "joined");
}

TEST_CASE("a returning account gets its disconnected seat back after login") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    joinRoom(manager, 2, roomId, "Ron");
    manager.handleMessage(1, moveText(0));
    manager.handleDisconnect(1);

    manager.logIn(5, "Dana");
    std::vector<Outgoing> outgoing = manager.resumeSeat(5);
    REQUIRE(outgoing.size() == 3);
    CHECK(outgoing[0].target == 5);
    CHECK(typeOf(outgoing[0]) == "joined");
    CHECK(json::parse(outgoing[0].text)["roomId"] == roomId);
    CHECK(manager.handleMessage(2, moveText(4)).size() == 2);
}

TEST_CASE("resuming without a seat sends nothing") {
    RoomManager manager;
    manager.logIn(1, "Dana");
    CHECK(manager.resumeSeat(1).empty());
}

TEST_CASE("a seat connected in another tab is moved only after asking") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    joinRoom(manager, 2, roomId, "Ron");

    manager.logIn(5, "Dana");
    std::vector<Outgoing> asked = manager.resumeSeat(5);
    REQUIRE(asked.size() == 1);
    CHECK(typeOf(asked[0]) == "seat_elsewhere");

    std::vector<Outgoing> moved = manager.handleMessage(5, takeOverText());
    REQUIRE(moved.size() == 4);
    CHECK(moved[0].target == 1);
    CHECK(typeOf(moved[0]) == "moved_elsewhere");
    CHECK(moved[1].target == 5);
    CHECK(typeOf(moved[1]) == "joined");

    CHECK(reasonOf(manager.handleMessage(1, moveText(0))[0]) == "join a room before moving");
    CHECK(manager.handleMessage(5, moveText(0)).size() == 2);
    CHECK(manager.handleDisconnect(1).empty());
}

TEST_CASE("an account with a seat cannot create or join another room") {
    RoomManager manager;
    createRoom(manager, 1, "Dana");
    std::string otherRoomId = roomIdFrom(createRoom(manager, 2, "Ron"));
    manager.handleDisconnect(1);

    std::vector<Outgoing> create = createRoom(manager, 3, "Dana");
    REQUIRE(create.size() == 1);
    CHECK(reasonOf(create[0]) == "already playing in another room");

    std::vector<Outgoing> join = manager.handleMessage(3, joinRoomText(otherRoomId));
    REQUIRE(join.size() == 1);
    CHECK(reasonOf(join[0]) == "already playing in another room");
}

TEST_CASE("opening your own room link returns you to your seat even when the room is full") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    joinRoom(manager, 2, roomId, "Ron");
    manager.handleDisconnect(1);

    std::vector<Outgoing> outgoing = joinRoom(manager, 3, roomId, "Dana");
    REQUIRE(outgoing.size() == 3);
    CHECK(typeOf(outgoing[0]) == "joined");
}
TEST_CASE("a room slot is freed when its last seat expires") {
    RoomManager manager;
    for (std::size_t index = 0; index < kMaxRooms; ++index) {
                createRoom(manager, static_cast<ConnectionId>(index + 1), "Player" + std::to_string(index));
    }
    const TimePoint disconnectTime = Clock::now();
    manager.handleDisconnect(1, disconnectTime);
    manager.sweepExpiredSeats(disconnectTime + kSeatHoldDuration);
    ConnectionId extraConnection = static_cast<ConnectionId>(kMaxRooms + 1);

    std::vector<Outgoing> outgoing = createRoom(manager, extraConnection, "Late");

    REQUIRE(outgoing.size() == 3);
    CHECK(typeOf(outgoing[0]) == "room_created");
}

TEST_CASE("an empty room is deleted after all its seats expire") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "A"));
    joinRoom(manager, 2, roomId, "B");
    const TimePoint disconnectTime = Clock::now();
    manager.handleDisconnect(1, disconnectTime);
    manager.handleDisconnect(2, disconnectTime);
    manager.sweepExpiredSeats(disconnectTime + kSeatHoldDuration);

    std::vector<Outgoing> outgoing = joinRoom(manager, 3, roomId, "C");

    REQUIRE(outgoing.size() == 1);
    CHECK(reasonOf(outgoing[0]) == "room not found");
}
TEST_CASE("creating or joining a room requires login") {
    RoomManager manager;
    std::vector<Outgoing> create = manager.handleMessage(1, createRoomText());
    REQUIRE(create.size() == 1);
    CHECK(reasonOf(create[0]) == "log in first");

    std::string roomId = roomIdFrom(createRoom(manager, 2, "Dana"));
    std::vector<Outgoing> join = manager.handleMessage(3, joinRoomText(roomId));
    REQUIRE(join.size() == 1);
    CHECK(reasonOf(join[0]) == "log in first");
}

TEST_CASE("the account name becomes the display name in the room state") {
    RoomManager manager;
    std::vector<Outgoing> outgoing = createRoom(manager, 1, "Dana");
    REQUIRE(outgoing.size() == 3);
    CHECK(json::parse(outgoing[2].text)["playerNames"][0] == "Dana");
}

TEST_CASE("a connection cannot log in twice and a disconnect clears the login") {
    RoomManager manager;
    CHECK(manager.logIn(1, "Dana"));
    CHECK_FALSE(manager.logIn(1, "Ron"));
    CHECK(manager.isLoggedIn(1));
    manager.handleDisconnect(1);
    CHECK_FALSE(manager.isLoggedIn(1));
}
TEST_CASE("a guest can watch a room without logging in") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));

    std::vector<Outgoing> outgoing = manager.handleMessage(2, watchRoomText(roomId));
    REQUIRE(outgoing.size() == 3);
    CHECK(outgoing[0].target == 2);
    CHECK(typeOf(outgoing[0]) == "spectating");
    CHECK(json::parse(outgoing[0].text)["roomId"] == roomId);

    CHECK(reasonOf(manager.handleMessage(3, watchRoomText("nosuchroom"))[0]) == "room not found");
    CHECK(reasonOf(manager.handleMessage(2, playText())[0]) == "log in first");
}

TEST_CASE("a spectator receives every move but cannot move") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    joinRoom(manager, 2, roomId, "Ron");
    manager.handleMessage(3, watchRoomText(roomId));

    std::vector<Outgoing> moved = manager.handleMessage(1, moveText(0));
    REQUIRE(moved.size() == 3);
    CHECK(moved[2].target == 3);

    std::vector<Outgoing> spectatorMove = manager.handleMessage(3, moveText(4));
    REQUIRE(spectatorMove.size() == 1);
    CHECK(reasonOf(spectatorMove[0]) == "spectators cannot move");
}

TEST_CASE("a room accepts at most ten spectators") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    for (std::size_t index = 0; index < kMaxSpectators; ++index) {
        manager.handleMessage(static_cast<ConnectionId>(100 + index), watchRoomText(roomId));
    }

    std::vector<Outgoing> outgoing = manager.handleMessage(200, watchRoomText(roomId));
    REQUIRE(outgoing.size() == 1);
    CHECK(reasonOf(outgoing[0]) == "too many spectators");
}

TEST_CASE("a spectator leaving updates the spectator count") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    manager.handleMessage(2, watchRoomText(roomId));

    std::vector<Outgoing> outgoing = manager.handleDisconnect(2);
    REQUIRE(outgoing.size() == 1);
    CHECK(outgoing[0].target == 1);
    CHECK(json::parse(outgoing[0].text)["spectatorCount"] == 0);
}

TEST_CASE("the first spectator to press play takes the free seat") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    joinRoom(manager, 2, roomId, "Ron");
    joinRoom(manager, 3, roomId, "Avi");
    joinRoom(manager, 4, roomId, "Noa");
    const TimePoint disconnectTime = Clock::now();
    manager.handleDisconnect(2, disconnectTime);
    manager.sweepExpiredSeats(disconnectTime + kSeatHoldDuration);

    std::vector<Outgoing> first = manager.handleMessage(4, playText());
    REQUIRE(first.size() == 4);
    CHECK(first[0].target == 4);
    CHECK(typeOf(first[0]) == "joined");
    CHECK(json::parse(first[1].text)["playerNames"][1] == "Noa");

    std::vector<Outgoing> second = manager.handleMessage(3, playText());
    REQUIRE(second.size() == 1);
    CHECK(reasonOf(second[0]) == "room is full");
}

TEST_CASE("a guest who logs in while watching takes a free seat") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    manager.handleMessage(2, watchRoomText(roomId));

    manager.logIn(2, "Ron");
    std::vector<Outgoing> outgoing = manager.resumeSeat(2);
    REQUIRE(outgoing.size() == 3);
    CHECK(typeOf(outgoing[0]) == "joined");
    CHECK(json::parse(outgoing[1].text)["spectatorCount"] == 0);
    CHECK(manager.handleMessage(1, moveText(0)).size() == 2);
}

TEST_CASE("a guest who logs in while watching a full room keeps watching") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    joinRoom(manager, 2, roomId, "Ron");
    manager.handleMessage(3, watchRoomText(roomId));

    manager.logIn(3, "Avi");
    CHECK(manager.resumeSeat(3).empty());
    CHECK(reasonOf(manager.handleMessage(3, moveText(0))[0]) == "spectators cannot move");
}

TEST_CASE("a spectator who logs in returns to a seat in another room") {
    RoomManager manager;
    createRoom(manager, 1, "Dana");
    std::string otherRoomId = roomIdFrom(createRoom(manager, 2, "Ron"));
    manager.handleDisconnect(1);
    manager.handleMessage(3, watchRoomText(otherRoomId));

    manager.logIn(3, "Dana");
    std::vector<Outgoing> outgoing = manager.resumeSeat(3);
    REQUIRE(outgoing.size() == 3);
    CHECK(outgoing[0].target == 2);
    CHECK(json::parse(outgoing[0].text)["spectatorCount"] == 0);
    CHECK(outgoing[1].target == 3);
    CHECK(typeOf(outgoing[1]) == "joined");
}

TEST_CASE("a player cannot press play in the room where they already have a seat") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    manager.logIn(5, "Dana");
    manager.handleMessage(5, watchRoomText(roomId));

    std::vector<Outgoing> outgoing = manager.handleMessage(5, playText());
    REQUIRE(outgoing.size() == 1);
    CHECK(reasonOf(outgoing[0]) == "already playing in this room");
}

TEST_CASE("a spectating tab can still take over its own seat") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    manager.logIn(5, "Dana");
    manager.handleMessage(5, watchRoomText(roomId));

    std::vector<Outgoing> moved = manager.handleMessage(5, takeOverText());
    REQUIRE(moved.size() == 4);
    CHECK(moved[1].target == 1);
    CHECK(typeOf(moved[1]) == "moved_elsewhere");
    CHECK(typeOf(moved[2]) == "joined");
    CHECK(json::parse(moved[3].text)["spectatorCount"] == 0);
}

TEST_CASE("spectators are told the room closed when both seats expire") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    joinRoom(manager, 2, roomId, "Ron");
    manager.handleMessage(3, watchRoomText(roomId));
    const TimePoint disconnectTime = Clock::now();
    manager.handleDisconnect(1, disconnectTime);
    manager.handleDisconnect(2, disconnectTime);

    std::vector<Outgoing> outgoing = manager.sweepExpiredSeats(disconnectTime + kSeatHoldDuration);
    REQUIRE(outgoing.size() == 2);
    CHECK(typeOf(outgoing[0]) == "state");
    CHECK(outgoing[1].target == 3);
    CHECK(typeOf(outgoing[1]) == "room_closed");
    CHECK(manager.handleDisconnect(3).empty());
    CHECK(reasonOf(manager.handleMessage(3, watchRoomText(roomId))[0]) == "room not found");
}
namespace {
std::string leaveRoomText() {
    return json{{"type", "leave_room"}}.dump();
}
}

TEST_CASE("a player who leaves frees the seat and can create a new room") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    joinRoom(manager, 2, roomId, "Ron");

    std::vector<Outgoing> outgoing = manager.handleMessage(2, leaveRoomText());
    REQUIRE(outgoing.size() == 2);
    CHECK(outgoing[0].target == 2);
    CHECK(typeOf(outgoing[0]) == "left_room");
    CHECK(outgoing[1].target == 1);
    CHECK(json::parse(outgoing[1].text)["playerNames"][1] == "");

    CHECK(typeOf(manager.handleMessage(2, createRoomText())[0]) == "room_created");
    CHECK(reasonOf(manager.handleMessage(1, moveText(0))[0]) == "waiting for an opponent");
}

TEST_CASE("the last player leaving closes the room for its spectators") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    manager.handleMessage(3, watchRoomText(roomId));

    std::vector<Outgoing> outgoing = manager.handleMessage(1, leaveRoomText());
    REQUIRE(outgoing.size() == 3);
    CHECK(typeOf(outgoing[0]) == "left_room");
    CHECK(outgoing[2].target == 3);
    CHECK(typeOf(outgoing[2]) == "room_closed");
    CHECK(reasonOf(manager.handleMessage(4, watchRoomText(roomId))[0]) == "room not found");
}

TEST_CASE("a spectator can leave and leaving without a room is rejected") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    manager.handleMessage(3, watchRoomText(roomId));

    std::vector<Outgoing> outgoing = manager.handleMessage(3, leaveRoomText());
    REQUIRE(outgoing.size() == 2);
    CHECK(typeOf(outgoing[0]) == "left_room");
    CHECK(json::parse(outgoing[1].text)["spectatorCount"] == 0);

    CHECK(reasonOf(manager.handleMessage(3, leaveRoomText())[0]) == "create or join a room first");
}

TEST_CASE("rematch and swap reach the room of the sender") {
    RoomManager manager;
    std::string roomId = roomIdFrom(createRoom(manager, 1, "Dana"));
    joinRoom(manager, 2, roomId, "Ron");
    CHECK(reasonOf(manager.handleMessage(9, json{{"type", "rematch"}}.dump())[0]) ==
          "create or join a room first");
    CHECK(reasonOf(manager.handleMessage(1, json{{"type", "rematch"}}.dump())[0]) == "game is not over");

    manager.handleMessage(1, json{{"type", "swap"}}.dump());
    std::vector<Outgoing> swapped = manager.handleMessage(2, json{{"type", "swap"}}.dump());
    REQUIRE(swapped.size() == 4);
    CHECK(swapped[0].target == 2);
    CHECK(json::parse(swapped[0].text)["playerNumber"] == 0);
    CHECK(swapped[1].target == 1);
    CHECK(json::parse(swapped[1].text)["playerNumber"] == 1);
    CHECK(manager.handleMessage(2, moveText(0)).size() == 2);
}

TEST_CASE("creating a room for an unknown game is rejected") {
    RoomManager manager;
    manager.logIn(1, "Dana");
    std::string text = json{{"type", "create_room"}, {"game", "nosuchgame"}}.dump();
    std::vector<Outgoing> outgoing = manager.handleMessage(1, text);
    REQUIRE(outgoing.size() == 1);
    CHECK(reasonOf(outgoing[0]) == "unknown game");
    CHECK(typeOf(manager.handleMessage(1, createRoomText())[0]) == "room_created");
}

namespace {
std::string computerRoomText(const std::string& level) {
    return json{{"type", "create_room"}, {"game", "tictactoe"}, {"opponent", "computer"}, {"level", level}}.dump();
}
}

TEST_CASE("a player can create a room against the computer and others can only watch") {
    RoomManager manager;
    manager.logIn(1, "Dana");
    std::vector<Outgoing> created = manager.handleMessage(1, computerRoomText("medium"));
    REQUIRE(created.size() == 3);
    CHECK(typeOf(created[0]) == "room_created");
    CHECK(json::parse(created[2].text)["playerNames"][1] == "Computer (Medium)");

    std::string roomId = roomIdFrom(created);
    std::vector<Outgoing> joined = joinRoom(manager, 2, roomId, "Ron");
    CHECK(typeOf(joined[0]) == "spectating");

    std::vector<Outgoing> moved = manager.handleMessage(1, moveText(4));
    REQUIRE(moved.size() == 2);
    CHECK(moved[1].target == 2);
}

TEST_CASE("a computer room is deleted when its player leaves") {
    RoomManager manager;
    manager.logIn(1, "Dana");
    std::string roomId = roomIdFrom(manager.handleMessage(1, computerRoomText("easy")));
    manager.handleMessage(1, json{{"type", "leave_room"}}.dump());

    CHECK(reasonOf(manager.handleMessage(3, watchRoomText(roomId))[0]) == "room not found");
}

TEST_CASE("a computer room expires like any other room") {
    RoomManager manager;
    manager.logIn(1, "Dana");
    std::string roomId = roomIdFrom(manager.handleMessage(1, computerRoomText("hard")));
    const TimePoint disconnectTime = Clock::now();
    manager.handleDisconnect(1, disconnectTime);
    manager.sweepExpiredSeats(disconnectTime + kSeatHoldDuration);

    CHECK(reasonOf(manager.handleMessage(3, watchRoomText(roomId))[0]) == "room not found");
}