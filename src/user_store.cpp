#include "user_store.hpp"
#include <sqlite3.h>
#include <stdexcept>

namespace {
class Statement {
public:
    Statement(sqlite3* database, const char* sqlText) {
        if (sqlite3_prepare_v2(database, sqlText, -1, &statement_, nullptr) != SQLITE_OK) {
            throw std::runtime_error(std::string("sql prepare failed: ") + sqlite3_errmsg(database));
        }
    }
    ~Statement() { sqlite3_finalize(statement_); }
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    sqlite3_stmt* get() const { return statement_; }

private:
    sqlite3_stmt* statement_ = nullptr;
};

void bindText(sqlite3_stmt* statement, int position, const std::string& value) {
    sqlite3_bind_text(statement, position, value.c_str(), static_cast<int>(value.size()), SQLITE_TRANSIENT);
}

std::string columnText(sqlite3_stmt* statement, int column) {
    const unsigned char* text = sqlite3_column_text(statement, column);
    const int length = sqlite3_column_bytes(statement, column);
    if (!text) return std::string();
     return std::string(reinterpret_cast<const char*>(text), static_cast<size_t>(length));
}

void stepToDone(sqlite3* database, Statement& statement) {
    if (sqlite3_step(statement.get()) != SQLITE_DONE) {
        throw std::runtime_error(std::string("sql step failed: ") + sqlite3_errmsg(database));
    }
}

std::optional<UserRecord> fetchOptionalUser(sqlite3* database, Statement& query) {
    const int resultCode = sqlite3_step(query.get());
    if (resultCode == SQLITE_DONE) return std::nullopt;
    if (resultCode != SQLITE_ROW) {
        throw std::runtime_error(std::string("sql step failed: ") + sqlite3_errmsg(database));
    }
    return UserRecord{sqlite3_column_int64(query.get(), 0),
                      columnText(query.get(), 1),
                      columnText(query.get(), 2)};
}
}

UserStore::UserStore(const std::string& databasePath) {
    if (sqlite3_open(databasePath.c_str(), &database_) != SQLITE_OK) {
        const std::string reason = database_ ? sqlite3_errmsg(database_) : "out of memory";
        sqlite3_close(database_);
        database_ = nullptr;
        throw std::runtime_error("could not open database: " + reason);
    }

        const char* createTableSql =
        "CREATE TABLE IF NOT EXISTS users ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "username TEXT NOT NULL UNIQUE COLLATE NOCASE,"
        "password_hash TEXT NOT NULL,"
        "created_at INTEGER NOT NULL DEFAULT (strftime('%s','now')));"
        "CREATE TABLE IF NOT EXISTS sessions ("
        "token TEXT PRIMARY KEY,"
        "user_id INTEGER NOT NULL REFERENCES users(id),"
        "expires_at INTEGER NOT NULL)";
    char* errorMessage = nullptr;
    if (sqlite3_exec(database_, createTableSql, nullptr, nullptr, &errorMessage) != SQLITE_OK) {
        const std::string reason = errorMessage ? errorMessage : "unknown error";
        sqlite3_free(errorMessage);
        sqlite3_close(database_);
        database_ = nullptr;
        throw std::runtime_error("could not create tables: " + reason);
    }
}

UserStore::~UserStore() {
    sqlite3_close(database_);
}

std::optional<std::int64_t> UserStore::createUser(const std::string& username, const std::string& passwordHash) {
    Statement insert(database_, "INSERT INTO users (username, password_hash) VALUES (?1, ?2)");
    bindText(insert.get(), 1, username);
    bindText(insert.get(), 2, passwordHash);

    const int resultCode = sqlite3_step(insert.get());
    if (resultCode == SQLITE_CONSTRAINT) return std::nullopt;
    if (resultCode != SQLITE_DONE) {
        throw std::runtime_error(std::string("sql step failed: ") + sqlite3_errmsg(database_));
    }
    return sqlite3_last_insert_rowid(database_);
}

std::optional<UserRecord> UserStore::findByUsername(const std::string& username) {
    Statement select(database_, "SELECT id, username, password_hash FROM users WHERE username = ?1");
    bindText(select.get(), 1, username);
    return fetchOptionalUser(database_, select);
}

std::optional<UserRecord> UserStore::findById(std::int64_t userId) {
    Statement select(database_, "SELECT id, username, password_hash FROM users WHERE id = ?1");
    sqlite3_bind_int64(select.get(), 1, userId);
    return fetchOptionalUser(database_, select);
}

void UserStore::createSession(const std::string& token, std::int64_t userId, std::int64_t expiresAt) {
    Statement insert(database_, "INSERT INTO sessions (token, user_id, expires_at) VALUES (?1, ?2, ?3)");
    bindText(insert.get(), 1, token);
    sqlite3_bind_int64(insert.get(), 2, userId);
    sqlite3_bind_int64(insert.get(), 3, expiresAt);
    stepToDone(database_, insert);
}

std::optional<UserRecord> UserStore::findUserBySession(const std::string& token, std::int64_t now) {
    Statement select(database_,
        "SELECT users.id, users.username, users.password_hash FROM sessions "
        "JOIN users ON users.id = sessions.user_id "
        "WHERE sessions.token = ?1 AND sessions.expires_at > ?2");
    bindText(select.get(), 1, token);
    sqlite3_bind_int64(select.get(), 2, now);
    return fetchOptionalUser(database_, select);
}

void UserStore::deleteSession(const std::string& token) {
    Statement remove(database_, "DELETE FROM sessions WHERE token = ?1");
    bindText(remove.get(), 1, token);
    stepToDone(database_, remove);
}

void UserStore::deleteExpiredSessions(std::int64_t now) {
    Statement remove(database_, "DELETE FROM sessions WHERE expires_at <= ?1");
    sqlite3_bind_int64(remove.get(), 1, now);
    stepToDone(database_, remove);
}