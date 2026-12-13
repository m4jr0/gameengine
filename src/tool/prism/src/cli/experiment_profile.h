// Temporary instrumentation for Prism experiments.
#pragma once

#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace prism {
namespace {
using ProfileClock = std::chrono::steady_clock;

void PrintProfile(const char* stage, ProfileClock::time_point start) {
  if (std::getenv("PRISM_PROFILE") == nullptr) return;
  const auto elapsed{std::chrono::duration<double, std::milli>(
      ProfileClock::now() - start).count()};
  std::fprintf(stderr, "prism-profile %s %.6f\n", stage, elapsed);
}
}  // namespace
}  // namespace prism
