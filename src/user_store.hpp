#pragma once
#include <cstdint>
#include <optional>
#include <string>

struct sqlite3;

struct UserRecord {
    std::int64_t id;
    std::string username;
    std::string passwordHash;
};

class UserStore {
public:
    explicit UserStore(const std::string& databasePath);
    ~UserStore();
    UserStore(const UserStore&) = delete;
    UserStore& operator=(const UserStore&) = delete;

    std::optional<std::int64_t> createUser(const std::string& username, const std::string& passwordHash);
    std::optional<UserRecord> findByUsername(const std::string& username);
    std::optional<UserRecord> findById(std::int64_t userId);

private:
    sqlite3* database_ = nullptr;
};