const PLAYER_MARKS = ["X", "O"];
const EMPTY_CELL = -1;
const ERROR_TEXTS = {
"illegal move": "That move is not allowed.",
"waiting for an opponent": "Wait for an opponent before playing.",
"join before moving": "Join the game first.",
"already joined": "You already joined.",
"room is full": "The room is full.",
"room not found": "This room does not exist.",
"already in a room": "You are already in a room.",
"create or join a room first": "Create or join a room first.",
"invalid message": "The server did not understand the message.",
"seat not found": "Your previous seat is no longer available.",
"seat is still connected": "This seat is still connected elsewhere.",
"join a room before moving": "Create or join a room first.",
"log in first": "Log in first.",
"already logged in": "You are already logged in.",
"invalid username": "Username must be 3 to 20 letters, digits or underscores.",
"invalid password": "Password must be 8 to 128 characters.",
"wrong invite code": "The invite code is wrong.",
"username taken": "This username is already taken.",
"wrong username or password": "Wrong username or password.",
"server error": "Something went wrong on the server.",
"session expired": "Your login expired. Please log in again.",
"server error": "Something went wrong on the server."
};

const joinForm = document.getElementById("joinForm");
const authForm = document.getElementById("authForm");
const usernameInput = document.getElementById("usernameInput");
const passwordInput = document.getElementById("passwordInput");
const inviteCodeInput = document.getElementById("inviteCodeInput");
const authSubmitButton = document.getElementById("authSubmitButton");
const authModeButton = document.getElementById("authModeButton");
const playersLine = document.getElementById("playersLine");
const statusLine = document.getElementById("statusLine");
const boardElement = document.getElementById("board");
const errorLine = document.getElementById("errorLine");
const submitButton = document.getElementById("submitButton");
const inviteArea = document.getElementById("inviteArea");
const inviteLinkInput = document.getElementById("inviteLinkInput");
const copyButton = document.getElementById("copyButton");
const logoutButton = document.getElementById("logoutButton");

const roomIdFromUrl = new URLSearchParams(location.search).get("room");
let socket = null;
let myPlayerNumber = null;
let loggedInAs = null;
let authMode = "login";
const SEAT_STORAGE_KEY = "ticTacToeSeat";
const MAX_REJOIN_RETRIES = 3;
const REJOIN_RETRY_DELAY_MS = 1000;
const SESSION_STORAGE_KEY = "gamesSessionToken";
let resumePending = false;
let currentRoomId = roomIdFromUrl;
let rejoinPending = false;
let rejoinRetryCount = 0;
const cellButtons = [];

function buildBoard() {
for (let cellIndex = 0; cellIndex < 9; cellIndex++) {
    const cellButton = document.createElement("button");
    cellButton.className = "cell";
    cellButton.addEventListener("click", () => sendMove(cellIndex));
    boardElement.appendChild(cellButton);
    cellButtons.push(cellButton);
}
}

function sendToServer(message) {
if (socket && socket.readyState === WebSocket.OPEN) {
    socket.send(JSON.stringify(message));
}
}

function loadSavedSeat() {
try {
    const savedText = sessionStorage.getItem(SEAT_STORAGE_KEY);
    return savedText ? JSON.parse(savedText) : null;
} catch (storageError) {
    return null;
}
}

function saveSeat(roomId, token) {
try {
    sessionStorage.setItem(SEAT_STORAGE_KEY, JSON.stringify({ roomId: roomId, token: token }));
} catch (storageError) {
    errorLine.textContent = "Could not save your seat in this browser.";
}
}

function clearSavedSeat() {
try {
    sessionStorage.removeItem(SEAT_STORAGE_KEY);
} catch (storageError) {
    errorLine.textContent = "Could not clear the saved seat.";
}
}

function loadSessionToken() {
try {
    return localStorage.getItem(SESSION_STORAGE_KEY);
} catch (storageError) {
    return null;
}
}

function saveSessionToken(token) {
try {
    localStorage.setItem(SESSION_STORAGE_KEY, token);
} catch (storageError) {
    errorLine.textContent = "Could not remember your login in this browser.";
}
}

function clearSessionToken() {
try {
    localStorage.removeItem(SESSION_STORAGE_KEY);
} catch (storageError) {
    errorLine.textContent = "Could not clear the saved login.";
}
}

function resumeSavedSeatOrShowForm() {
const savedSeat = loadSavedSeat();
const seatMatchesPage = savedSeat && (!roomIdFromUrl || savedSeat.roomId === roomIdFromUrl);
if (seatMatchesPage) {
    joinForm.hidden = true;
    authForm.hidden = true;
    statusLine.textContent = "Reconnecting to your game...";
    sendRejoin(savedSeat);
} else {
    showJoinForm();
}
}

function showInviteLink(roomId) {
inviteLinkInput.value = location.origin + location.pathname + "?room=" + roomId;
inviteArea.hidden = false;
}

function showAuthForm() {
authForm.hidden = false;
joinForm.hidden = true;
}

function showRoomForm() {
authForm.hidden = true;
joinForm.hidden = false;
statusLine.textContent = "Logged in as " + loggedInAs + ".";
logoutButton.hidden = false;
}

function showJoinForm() {
if (loggedInAs) {
    showRoomForm();
} else {
    showAuthForm();
    setAuthMode(authMode);
}
}

function setAuthMode(mode) {
authMode = mode;
const registering = mode === "register";
inviteCodeInput.hidden = !registering;
authSubmitButton.textContent = registering ? "Register" : "Log in";
authModeButton.textContent = registering ? "Have an account? Log in" : "Need an account? Register";
passwordInput.autocomplete = registering ? "new-password" : "current-password";
statusLine.textContent = registering ? "Create an account." : "Log in to play.";
errorLine.textContent = "";
}

function sendRejoin(savedSeat) {
rejoinPending = true;
currentRoomId = savedSeat.roomId;
sendToServer({ type: "rejoin_room", roomId: savedSeat.roomId, token: savedSeat.token });
}

function handleRejoinError(reason) {
const savedSeat = loadSavedSeat();
if (reason === "seat is still connected" && savedSeat && rejoinRetryCount < MAX_REJOIN_RETRIES) {
    rejoinRetryCount++;
    setTimeout(() => sendRejoin(savedSeat), REJOIN_RETRY_DELAY_MS);
    return;
}
rejoinPending = false;
rejoinRetryCount = 0;
clearSavedSeat();
currentRoomId = roomIdFromUrl;
showJoinForm();
errorLine.textContent = ERROR_TEXTS["seat not found"];
}

function sendMove(cellIndex) {
errorLine.textContent = "";
sendToServer({ type: "move", cell: cellIndex });
}

function statusTextFor(state) {
const opponentNumber = 1 - myPlayerNumber;
const opponentName = state.playerNames[opponentNumber];
if (!opponentName) return "Waiting for an opponent to join...";
if (state.status === "won") {
    return state.winner === myPlayerNumber ? "You won!" : opponentName + " won.";
}
if (state.status === "draw") return "It's a draw.";
if (state.playersConnected && !state.playersConnected[opponentNumber]) {
    return opponentName + " disconnected. Waiting for them to return...";
}
if (state.playerToMove === myPlayerNumber) return "Your turn (" + PLAYER_MARKS[myPlayerNumber] + ")";
return "Waiting for " + opponentName + "...";
}

function playersTextFor(state) {
const firstName = state.playerNames[0];
const secondName = state.playerNames[1];
if (!firstName || !secondName) return "";
return firstName + " (X) vs " + secondName + " (O)";
}

function renderState(state) {
for (let cellIndex = 0; cellIndex < 9; cellIndex++) {
    const cellOwner = state.board[cellIndex];
    cellButtons[cellIndex].textContent = cellOwner === EMPTY_CELL ? "" : PLAYER_MARKS[cellOwner];
}
playersLine.textContent = playersTextFor(state);
statusLine.textContent = statusTextFor(state);
}

function handleServerMessage(message) {
if (message.type === "joined") {
    myPlayerNumber = message.playerNumber;
    rejoinPending = false;
    rejoinRetryCount = 0;
    saveSeat(currentRoomId, message.token);
    joinForm.hidden = true;
    boardElement.hidden = false;
    errorLine.textContent = "";
    if (!roomIdFromUrl) showInviteLink(currentRoomId);
} else if (message.type === "logged_in") {
    loggedInAs = message.username;
    resumePending = false;
    saveSessionToken(message.sessionToken);
    passwordInput.value = "";
    inviteCodeInput.value = "";
    errorLine.textContent = "";
    if (myPlayerNumber === null) resumeSavedSeatOrShowForm();
} else if (message.type === "logged_out") {
    clearSessionToken();
    clearSavedSeat();
    location.reload();
} else if (message.type === "room_created") {
    currentRoomId = message.roomId;
} else if (message.type === "state") {
    if (myPlayerNumber !== null) renderState(message);
} else if (message.type === "error") {
    if (resumePending) {
    resumePending = false;
    clearSessionToken();
    resumeSavedSeatOrShowForm();
    return;
    }
    if (rejoinPending) {
    handleRejoinError(message.reason);
    return;
    }
    errorLine.textContent = ERROR_TEXTS[message.reason] || message.reason;
}
}

function connect() {
const protocol = location.protocol === "https:" ? "wss" : "ws";
socket = new WebSocket(protocol + "://" + location.host + "/ws");
    socket.addEventListener("open", () => {
    const sessionToken = loadSessionToken();
    if (sessionToken) {
    resumePending = true;
    joinForm.hidden = true;
    authForm.hidden = true;
    statusLine.textContent = "Logging in...";
    sendToServer({ type: "resume_session", token: sessionToken });
    } else {
    resumeSavedSeatOrShowForm();
    }
});
socket.addEventListener("close", () => {
    joinForm.hidden = true;
    authForm.hidden = true;
    statusLine.textContent = "Disconnected. Refresh the page to reconnect.";
});
socket.addEventListener("message", (event) => {
    try {
    handleServerMessage(JSON.parse(event.data));
    } catch (parseError) {
    errorLine.textContent = "Received an unreadable message from the server.";
    }
});
}
authForm.addEventListener("submit", (event) => {
event.preventDefault();
const username = usernameInput.value.trim();
const password = passwordInput.value;
if (!username || !password) {
    errorLine.textContent = "Please enter a username and a password.";
    return;
}
errorLine.textContent = "";
if (authMode === "register") {
    sendToServer({ type: "register", username: username, password: password, inviteCode: inviteCodeInput.value.trim() });
} else {
    sendToServer({ type: "login", username: username, password: password });
}
});

authModeButton.addEventListener("click", () => {
setAuthMode(authMode === "login" ? "register" : "login");
});

logoutButton.addEventListener("click", () => {
const sessionToken = loadSessionToken();
if (!sessionToken || !socket || socket.readyState !== WebSocket.OPEN) {
    clearSessionToken();
    clearSavedSeat();
    location.reload();
    return;
}
sendToServer({ type: "logout", token: sessionToken });
});

joinForm.addEventListener("submit", (event) => {
event.preventDefault();
errorLine.textContent = "";
if (roomIdFromUrl) {
    sendToServer({ type: "join_room", roomId: roomIdFromUrl });
} else {
    sendToServer({ type: "create_room" });
}
});
copyButton.addEventListener("click", async () => {
try {
    await navigator.clipboard.writeText(inviteLinkInput.value);
    copyButton.textContent = "Copied";
} catch (copyError) {
    inviteLinkInput.select();
    errorLine.textContent = "Press Ctrl+C to copy the link.";
}
});

buildBoard();
setAuthMode("login");
connect();
submitButton.textContent = roomIdFromUrl ? "Join" : "Create room";
