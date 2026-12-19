#pragma once
#include <vector>
namespace sim {
struct Scenario { const char* name; void (*fn)(); };
const std::vector<Scenario>& scenarios();
}
