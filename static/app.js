const PLAYER_MARKS = ["X", "O"];
const EMPTY_CELL = -1;
const SESSION_STORAGE_KEY = "gamesSessionToken";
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
  "join a room before moving": "Create or join a room first.",
  "log in first": "Log in first.",
  "already logged in": "You are already logged in.",
  "invalid username": "Username must be 3 to 20 letters, digits or underscores.",
  "invalid password": "Password must be 8 to 128 characters.",
  "wrong invite code": "The invite code is wrong.",
  "username taken": "This username is already taken.",
  "wrong username or password": "Wrong username or password.",
  "session expired": "Your login expired. Please log in again.",
  "already playing in another room": "You are already playing in another room.",
  "too many spectators": "This game already has the maximum number of spectators.",
  "spectators cannot move": "Spectators cannot make moves.",
  "watch the room first": "Open the game link first.",
  "already playing in this room": "You are already playing in this game.",
  "server error": "Something went wrong on the server."
};

const joinForm = document.getElementById("joinForm");
const authForm = document.getElementById("authForm");
const usernameInput = document.getElementById("usernameInput");
const passwordInput = document.getElementById("passwordInput");
const inviteCodeInput = document.getElementById("inviteCodeInput");
const authSubmitButton = document.getElementById("authSubmitButton");
const authModeButton = document.getElementById("authModeButton");
const spectatorBanner = document.getElementById("spectatorBanner");
const playersLine = document.getElementById("playersLine");
const statusLine = document.getElementById("statusLine");
const boardElement = document.getElementById("board");
const spectatorCountLine = document.getElementById("spectatorCountLine");
const seatFreeLine = document.getElementById("seatFreeLine");
const playButton = document.getElementById("playButton");
const errorLine = document.getElementById("errorLine");
const submitButton = document.getElementById("submitButton");
const inviteArea = document.getElementById("inviteArea");
const inviteLinkInput = document.getElementById("inviteLinkInput");
const copyButton = document.getElementById("copyButton");
const logoutButton = document.getElementById("logoutButton");
const takeOverArea = document.getElementById("takeOverArea");
const takeOverYesButton = document.getElementById("takeOverYesButton");
const takeOverNoButton = document.getElementById("takeOverNoButton");

const roomIdFromUrl = new URLSearchParams(location.search).get("room");
let roomIdToJoin = roomIdFromUrl;
let socket = null;
let myPlayerNumber = null;
let spectating = false;
let lastState = null;
let loggedInAs = null;
let authMode = "login";
let resumePending = false;
let currentRoomId = roomIdFromUrl;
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

function setCellsEnabled(enabled) {
  for (const cellButton of cellButtons) {
    cellButton.disabled = !enabled;
  }
}

function sendToServer(message) {
  if (socket && socket.readyState === WebSocket.OPEN) {
    socket.send(JSON.stringify(message));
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

function showInviteLink(roomId) {
  inviteLinkInput.value = location.origin + location.pathname + "?room=" + roomId;
  copyButton.textContent = "Copy";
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
  if (!spectating) {
    statusLine.textContent = registering ? "Create an account." : "Log in to play.";
  }
  errorLine.textContent = "";
}

function hideSpectatorControls() {
  spectatorBanner.hidden = true;
  seatFreeLine.hidden = true;
  playButton.hidden = true;
}

function watchRoom(roomId) {
  statusLine.textContent = "Loading the game...";
  sendToServer({ type: "watch_room", roomId: roomId });
}

function showTakeOverQuestion() {
  joinForm.hidden = true;
  takeOverArea.hidden = false;
  statusLine.textContent = "";
}

function showMovedElsewhere() {
  myPlayerNumber = null;
  spectating = false;
  lastState = null;
  hideSpectatorControls();
  boardElement.hidden = true;
  inviteArea.hidden = true;
  playersLine.textContent = "";
  spectatorCountLine.textContent = "";
  statusLine.textContent = "Your game moved to another tab.";
}

function showRoomClosed() {
  spectating = false;
  lastState = null;
  currentRoomId = null;
  roomIdToJoin = null;
  submitButton.textContent = "Create room";
  hideSpectatorControls();
  boardElement.hidden = true;
  inviteArea.hidden = true;
  playersLine.textContent = "";
  spectatorCountLine.textContent = "";
  showJoinForm();
  statusLine.textContent = "The game ended.";
}

function sendMove(cellIndex) {
  errorLine.textContent = "";
  sendToServer({ type: "move", cell: cellIndex });
}

function hasFreeSeat(state) {
  return !state.playerNames[0] || !state.playerNames[1];
}

function isOneOfPlayers(state, accountName) {
  const lowerName = accountName.toLowerCase();
  return state.playerNames.some((playerName) => playerName && playerName.toLowerCase() === lowerName);
}

function disconnectedPlayerOf(state) {
  if (!state.playersConnected) return -1;
  return state.playersConnected.findIndex((connected) => !connected);
}

function playerStatusTextFor(state) {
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

function spectatorStatusTextFor(state) {
  if (hasFreeSeat(state)) return "Waiting for players to join...";
  if (state.status === "won") return state.playerNames[state.winner] + " won.";
  if (state.status === "draw") return "It's a draw.";
  const disconnectedPlayer = disconnectedPlayerOf(state);
  if (disconnectedPlayer !== -1) {
    return state.playerNames[disconnectedPlayer] + " disconnected. Waiting for them to return...";
  }
  return state.playerNames[state.playerToMove] + "'s turn (" + PLAYER_MARKS[state.playerToMove] + ")";
}

function playersTextFor(state) {
  const firstName = state.playerNames[0];
  const secondName = state.playerNames[1];
  if (!firstName && !secondName) return "";
  return (firstName || "?") + " (X) vs " + (secondName || "?") + " (O)";
}

function spectatorCountTextFor(state) {
  const spectatorCount = state.spectatorCount || 0;
  if (spectatorCount === 0) return "";
  return spectatorCount === 1 ? "1 person watching" : spectatorCount + " people watching";
}

function updateSpectatorControls(state) {
  const seatIsFree = hasFreeSeat(state);
  seatFreeLine.hidden = !(seatIsFree && !loggedInAs);
  playButton.hidden = !(seatIsFree && loggedInAs && !isOneOfPlayers(state, loggedInAs));
}

function renderState(state) {
  for (let cellIndex = 0; cellIndex < 9; cellIndex++) {
    const cellOwner = state.board[cellIndex];
    cellButtons[cellIndex].textContent = cellOwner === EMPTY_CELL ? "" : PLAYER_MARKS[cellOwner];
  }
  playersLine.textContent = playersTextFor(state);
  spectatorCountLine.textContent = spectatorCountTextFor(state);
  if (spectating) {
    statusLine.textContent = spectatorStatusTextFor(state);
    updateSpectatorControls(state);
  } else {
    statusLine.textContent = playerStatusTextFor(state);
  }
}

function handleJoined(message) {
  myPlayerNumber = message.playerNumber;
  currentRoomId = message.roomId;
  spectating = false;
  hideSpectatorControls();
  setCellsEnabled(true);
  joinForm.hidden = true;
  authForm.hidden = true;
  takeOverArea.hidden = true;
  boardElement.hidden = false;
  logoutButton.hidden = !loggedInAs;
  errorLine.textContent = "";
  showInviteLink(currentRoomId);
}

function handleSpectating(message) {
  myPlayerNumber = null;
  spectating = true;
  currentRoomId = message.roomId;
  setCellsEnabled(false);
  joinForm.hidden = true;
  takeOverArea.hidden = true;
  spectatorBanner.hidden = false;
  boardElement.hidden = false;
  errorLine.textContent = "";
  if (loggedInAs) {
    authForm.hidden = true;
  } else {
    showAuthForm();
    setAuthMode(authMode);
  }
  showInviteLink(currentRoomId);
}

function handleLoggedIn(message) {
  loggedInAs = message.username;
  resumePending = false;
  saveSessionToken(message.sessionToken);
  passwordInput.value = "";
  inviteCodeInput.value = "";
  errorLine.textContent = "";
  if (spectating) {
    authForm.hidden = true;
    logoutButton.hidden = false;
    if (lastState) renderState(lastState);
  } else if (myPlayerNumber === null) {
    showJoinForm();
  }
}

function handleServerMessage(message) {
  if (message.type === "joined") {
    handleJoined(message);
  } else if (message.type === "spectating") {
    handleSpectating(message);
  } else if (message.type === "room_closed") {
    showRoomClosed();
  } else if (message.type === "logged_in") {
    handleLoggedIn(message);
  } else if (message.type === "logged_out") {
    clearSessionToken();
    location.reload();
  } else if (message.type === "room_created") {
    currentRoomId = message.roomId;
  } else if (message.type === "seat_elsewhere") {
    currentRoomId = message.roomId || currentRoomId;
    showTakeOverQuestion();
  } else if (message.type === "moved_elsewhere") {
    showMovedElsewhere();
  } else if (message.type === "state") {
    if (myPlayerNumber !== null || spectating) {
      lastState = message;
      renderState(message);
    }
  } else if (message.type === "error") {
    if (resumePending) {
      resumePending = false;
      clearSessionToken();
      showJoinForm();
      if (roomIdToJoin) watchRoom(roomIdToJoin);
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
      showJoinForm();
      if (roomIdToJoin) watchRoom(roomIdToJoin);
    }
  });
  socket.addEventListener("close", () => {
    joinForm.hidden = true;
    authForm.hidden = true;
    takeOverArea.hidden = true;
    hideSpectatorControls();
    setCellsEnabled(false);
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
    location.reload();
    return;
  }
  sendToServer({ type: "logout", token: sessionToken });
});

playButton.addEventListener("click", () => {
  errorLine.textContent = "";
  sendToServer({ type: "play" });
});

takeOverYesButton.addEventListener("click", () => {
  takeOverArea.hidden = true;
  errorLine.textContent = "";
  sendToServer({ type: "take_over_seat" });
});

takeOverNoButton.addEventListener("click", () => {
  takeOverArea.hidden = true;
  errorLine.textContent = "";
  if (currentRoomId) watchRoom(currentRoomId);
});

joinForm.addEventListener("submit", (event) => {
  event.preventDefault();
  errorLine.textContent = "";
  if (roomIdToJoin) {
    sendToServer({ type: "join_room", roomId: roomIdToJoin });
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
submitButton.textContent = roomIdToJoin ? "Join" : "Create room";