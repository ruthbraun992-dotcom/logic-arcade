#pragma once
#include <optional>
#include <random>
#include <vector>
#include <nlohmann/json.hpp>

// מהלך כללי: רשימת מספרים. באיקס עיגול: {אינדקס תא 0..8}.
struct Move {
    std::vector<int> values;
};

enum class Status { InProgress, Won, Draw };

// winner: מספר השחקן המנצח (0 או 1), או -1 אם אין מנצח.
struct Result {
    Status status = Status::InProgress;
    int winner = -1;
};

enum class ComputerLevel { Easy, Medium, Hard };

// ממשק משותף לכל המשחקים. השרת ידבר רק איתו.
class Game {
public:
    virtual ~Game() = default;
    virtual int playerCount() const = 0;
    virtual int currentPlayer() const = 0;
    virtual bool isLegal(int player, const Move& move) const = 0;
    // מבצע את המהלך אם הוא חוקי ומחזיר true. אחרת לא משנה כלום ומחזיר false.
    virtual bool apply(int player, const Move& move) = 0;
    virtual Result result() const = 0;
    virtual nlohmann::json viewFor(int viewer) const = 0;
    virtual bool supportsComputer() const { return false; }
    virtual std::optional<Move> computerMove(ComputerLevel, std::mt19937&) const { return std::nullopt; }
};