#pragma once
#include <cstdint>
#include <functional>
#include <string>

namespace port { namespace installer
{

using Progress = std::function<void(uint64_t done, uint64_t total)>;

extern const char HintName[];

bool present(const std::string& folder);
bool complete(const std::string& folder);
bool unpack(const std::string& folder, const Progress& progress, std::string& report);
bool makeHint(const std::string& pak, const std::string& folder, std::string& report);

}}
