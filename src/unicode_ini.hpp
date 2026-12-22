#pragma once

#include <filesystem>

// Prepare a UTF-16 LE profile file before calling the Windows INI APIs.
void ensureUnicodeIni(const std::filesystem::path& path, const std::filesystem::path& legacy = {});
