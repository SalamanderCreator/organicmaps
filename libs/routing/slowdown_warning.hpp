#pragma once

#include "routing/route.hpp"

#include "routing_common/maxspeed_conversion.hpp"

#include "coding/reader.hpp"

#include "geometry/point2d.hpp"
#include "geometry/polyline2d.hpp"

#include <cstdint>
#include <ctime>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace routing
{
/// Maps&Fly: what a fast car should roll out for. The values are passed to the platforms.
enum class SlowdownKind : uint8_t
{
  SpeedLimit = 0,
  Roundabout = 1,
  Stop = 2,
  GiveWay = 3,
};

/// Maps&Fly: a place ahead where a fast car should start rolling out to save fuel.
struct Slowdown
{
  SlowdownKind m_kind = SlowdownKind::SpeedLimit;
  double m_distM = 0.0;
  /// Where it is, to announce it once.
  m2::PointD m_point;
  /// The new speed limit as on the sign, for SpeedLimit only.
  SpeedInUnits m_speedLimit;
};

/// Maps&Fly: a stop or give way sign on the route.
struct SignOnRoute
{
  double m_distFromBeginM = 0.0;
  m2::PointD m_point;
  bool m_stop = false;
};

/// Maps&Fly: OpenStreetMap stop and give way signs (highway=stop|give_way) from a file next to the maps, which do
/// not contain them.
class StopSigns
{
public:
  struct Entry
  {
    m2::PointD m_point;  // Mercator.
    bool m_stop = false;
  };

  static std::string_view constexpr kFileName = "stop_signs.bin";

  StopSigns() = default;
  explicit StopSigns(std::vector<Entry> && entries);

  /// Format: "STP1", uint32 count, then per entry int32 lat/lon in 1e-7 degrees and uint8 1 for stop, 0 for give
  /// way, little endian.
  static StopSigns Read(Reader const & reader);
  /// The file of the app resources, read once; empty without the file.
  static StopSigns const & Instance();

  /// The signs on the route that apply in its direction: the route changes the road or turns soon after them, as a
  /// sign stands just before the junction. A sign of the other direction stands just after the junction.
  std::vector<SignOnRoute> FindOnRoute(m2::PolylineD const & poly, std::vector<RouteSegment> const & segments) const;
  size_t GetSize() const { return m_entries.size(); }

private:
  std::vector<Entry> m_entries;
  std::unordered_map<uint64_t, std::vector<uint32_t>> m_cells;
};

/// Finds the nearest place to announce now, when the car is at least kMinSlowdownSpeedKmph fast: a speed limit
/// at least kMinSlowdownKmph below the limit before (or the speed without one) which the car is faster than, a
/// roundabout, or a sign of |signs| (sorted by distance). The announcement distance is the distance to roll out to the
/// target speed plus a reaction time.
std::optional<Slowdown> FindSlowdownToAnnounce(m2::PolylineD const & poly, std::vector<RouteSegment> const & segments,
                                               std::vector<SignOnRoute> const & signs, size_t currentIdx,
                                               double currentDistFromBeginM, double speedMps, time_t now);
}  // namespace routing
