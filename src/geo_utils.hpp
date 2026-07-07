#pragma once

#include <cmath>
#include <numbers>

namespace taxi::geo {

inline double GetHaversineDistance(double lat1, double lon1, double lat2,
                                   double lon2) {
  constexpr double kEarthRadiusKm = 6371.0;
  auto to_rad = [](double deg) { return deg * std::numbers::pi / 180.0; };

  double d_lat = to_rad(lat2 - lat1);
  double d_lon = to_rad(lon2 - lon1);

  double a = std::pow(std::sin(d_lat / 2), 2) +
             std::cos(to_rad(lat1)) * std::cos(to_rad(lat2)) *
                 std::pow(std::sin(d_lon / 2), 2);

  return 2 * kEarthRadiusKm * std::asin(std::sqrt(a));
}

}