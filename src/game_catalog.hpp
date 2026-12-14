#pragma once
#include <memory>
#include <string>
#include "game.hpp"

std::unique_ptr<Game> createGame(const std::string& gameName);
bool isKnownGame(const std::string& gameName);