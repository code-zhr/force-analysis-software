#pragma once
#include <stdexcept>
#include <string>

// CHECK remains active when Release defines NDEBUG.
#define CHECK(expression) do { if (!(expression)) throw std::runtime_error( \
    std::string(__FILE__) + ":" + std::to_string(__LINE__) + ": " #expression); } while (false)
