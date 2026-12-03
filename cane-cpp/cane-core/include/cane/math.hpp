#pragma once

#include <array>
#include <optional>

namespace cane {

inline constexpr double pi = 3.14159265358979323846;
inline constexpr double deg = pi / 180;
inline constexpr double rad = 180 / pi;
enum class Inherit { normal, translation, no_rotation_or_reflection, no_scale, no_scale_or_reflection };
enum BoneChannel { x, y, rotation, scale_x, scale_y, shear_x, shear_y, inherit };
using Point = std::array<double, 2>;
using Matrix = std::array<double, 6>;
using LocalPose = std::array<double, 8>;

double wrap_angle(double value);
double hypot(double x, double y);
Point local_to_world(const double* world, int bone, double x, double y);
std::optional<Point> world_to_local(const double* world, int bone, double x, double y);
std::optional<LocalPose> bone_local_for_world(const Matrix* parent, const Matrix& world, const LocalPose& reference);

// Pose: 8 doubles/bone; world: column-major [a,b,c,d,x,y]; cached local basis: 9 doubles/bone.
void update_bone(int bone, int parent, const double* pose, double* world, double* bases,
                 double scale_x = 1, double scale_y = 1, double x = 0, double y = 0);
void sync_bone(int bone, int parent, double* pose, const double* world,
               double scale_x = 1, double scale_y = 1, double x = 0, double y = 0);

}
