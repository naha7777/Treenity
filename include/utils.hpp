#pragma once

#include <string>
#include <cstdint>

bool hasPrefix(std::string str, std::string prefix);

void trimPrefix(std::string &str, std::string prefix);

bool isValidName(const std::string &name);

bool parseInt32(const std::string &str, std::int32_t &out);

void reply(const std::string& reply_id, const std::string& msg);
