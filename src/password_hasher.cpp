#include "password_hasher.hpp"
#include <argon2.h>
#include <array>
#include <cstdint>
#include <random>
#include <stdexcept>

namespace {
const std::uint32_t kTimeCost = 3;
const std::uint32_t kMemoryCostKibibytes = 65536;
const std::uint32_t kParallelism = 1;
const size_t kSaltLength = 16;
const size_t kHashLength = 32;
const size_t kEncodedBufferSize = 256;

std::array<unsigned char, kSaltLength> generateSalt() {
    std::random_device randomSource;
    std::uniform_int_distribution<int> pickByte(0, 255);
    std::array<unsigned char, kSaltLength> salt;
    for (unsigned char& saltByte : salt) {
        saltByte = static_cast<unsigned char>(pickByte(randomSource));
    }
    return salt;
}
}

std::string hashPassword(const std::string& password) {
    const std::array<unsigned char, kSaltLength> salt = generateSalt();
    std::array<char, kEncodedBufferSize> encoded{};
    const int resultCode = argon2id_hash_encoded(
        kTimeCost, kMemoryCostKibibytes, kParallelism,
        password.data(), password.size(),
        salt.data(), salt.size(),
        kHashLength, encoded.data(), encoded.size());
    if (resultCode != ARGON2_OK) {
        throw std::runtime_error(std::string("password hashing failed: ") + argon2_error_message(resultCode));
    }
    return std::string(encoded.data());
}

bool verifyPassword(const std::string& password, const std::string& encodedHash) {
    return argon2id_verify(encodedHash.c_str(), password.data(), password.size()) == ARGON2_OK;
}