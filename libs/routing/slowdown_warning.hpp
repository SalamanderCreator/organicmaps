#pragma once

#include "routing/route.hpp"

#include "routing_common/maxspeed_conversion.hpp"

#include <ctime>
#include <optional>
#include <vector>

namespace routing
{
/// Maps&Fly: a place ahead where a fast car should start rolling out to save fuel.
struct Slowdown
{
  /// Index of the first route segment with the lower speed limit, or of the segment that ends at the roundabout.
  size_t m_segmentIdx = 0;
  double m_distM = 0.0;
  /// The new speed limit as on the sign; unset for a roundabout.
  SpeedInUnits m_speedLimit;
  bool m_roundabout = false;
};

/// Finds the nearest speed limit drop of at least kMinSlowdownKmph below the current speed, or a roundabout,
/// which has to be announced now, when the car is at least kMinSlowdownSpeedKmph fast. The announcement
/// distance is the distance to roll out to the new speed plus a reaction time.
std::optional<Slowdown> FindSlowdownToAnnounce(std::vector<RouteSegment> const & segments, size_t currentIdx,
                                               double currentDistFromBeginM, double speedMps, time_t now);
}  // namespace routing
