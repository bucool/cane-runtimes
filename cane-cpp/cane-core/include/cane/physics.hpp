#pragma once

#include <array>

namespace cane {

enum class PhysicsMode { none, reset, update, pose };
struct PhysicsState {
  std::array<double, 4> offset{}, velocity{}, lag{};
  // Raw origin, rendered origin, rendered tip.
  std::array<double, 6> previous{};
  double remaining = 0;
  bool initialized = false;
  void reset();
  void translate(double x, double y);
  void rotate(double x, double y, double degrees);
};

}
