#pragma once
// What win32::File asks before it opens a file: whether it is in memory. Here that is the archive (pak.h).
#include "pak.h"
namespace port { namespace preload
{
inline bool find(const std::string& path, const uint8_t** data, uint32_t* size) { return (*data = pak::memory(path, size)) != nullptr; }
inline void need(const uint8_t* from, uint32_t bytes) { pak::need(from, bytes); }
inline void drop(const std::string&) {}
}}
