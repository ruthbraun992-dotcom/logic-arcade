(function () {
  const EMPTY_CELL = -1;
  const MARKS = ["X", "O"];
  let cellButtons = [];

  window.GAME_MODULES = window.GAME_MODULES || {};
  window.GAME_MODULES.tictactoe = {
    title: "Tic Tac Toe",
    supportsComputer: true,

    markFor(playerNumber) {
      return MARKS[playerNumber] || "";
    },

    createBoard(container, sendMove) {
      const grid = document.createElement("div");
      grid.className = "tictactoe-board";
      cellButtons = [];
      for (let cellIndex = 0; cellIndex < 9; cellIndex++) {
        const cellButton = document.createElement("button");
        cellButton.type = "button";
        cellButton.className = "cell";
        cellButton.addEventListener("click", () => sendMove([cellIndex]));
        grid.appendChild(cellButton);
        cellButtons.push(cellButton);
      }
      container.appendChild(grid);
    },

    render(view) {
      for (let cellIndex = 0; cellIndex < cellButtons.length; cellIndex++) {
        const cellOwner = view.board[cellIndex];
        cellButtons[cellIndex].textContent = cellOwner === EMPTY_CELL ? "" : MARKS[cellOwner];
      }
    },

    setEnabled(enabled) {
      for (const cellButton of cellButtons) {
        cellButton.disabled = !enabled;
      }
    }
  };
})();