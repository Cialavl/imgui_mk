#pragma once
#include <cstdio>

namespace mkui_native {
void frameStat(std::FILE* stream, const char* format, ...) noexcept;
}
