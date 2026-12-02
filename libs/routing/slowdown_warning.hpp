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
  LevelCrossing = 4,
};

/// Maps&Fly: a place ahead where a fast car should start rolling out to save fuel.
struct Slowdown
{
  SlowdownKind m_kind = SlowdownKind::SpeedLimit;
  double m_distM = 0.0;
  /// Where it is, to announce it once.
  m2::PointD m_point;
  /// The places announced with it: all slowdowns soon after it, as only the lowest of them is spoken.
  std::vector<m2::PointD> m_covered;
  /// The new speed limit as on the sign, for SpeedLimit only.
  SpeedInUnits m_speedLimit;
};

/// Maps&Fly: a stop or give way sign or a railway level crossing on the route.
struct SignOnRoute
{
  double m_distFromBeginM = 0.0;
  m2::PointD m_point;
  SlowdownKind m_kind = SlowdownKind::GiveWay;
};

/// Maps&Fly: OpenStreetMap stop and give way signs (highway=stop|give_way) and railway level crossings from a file
/// next to the maps, which do not contain them.
class StopSigns
{
public:
  struct Entry
  {
    m2::PointD m_point;  // Mercator.
    SlowdownKind m_kind = SlowdownKind::GiveWay;
  };

  static std::string_view constexpr kFileName = "stop_signs.bin";

  StopSigns() = default;
  explicit StopSigns(std::vector<Entry> && entries);

  /// Format: "STP1", uint32 count, then per entry int32 lat/lon in 1e-7 degrees and uint8 1 for stop, 0 for give
  /// way, 2 for a level crossing, little endian.
  static StopSigns Read(Reader const & reader);
  /// The file of the app resources, read once; empty without the file.
  static StopSigns const & Instance();

  /// The signs on the route's own roads that apply in its direction: the route changes the road or turns soon after
  /// them, as a sign stands just before the junction. A sign of the other direction stands just after the junction,
  /// one of a side road next to the route. Level crossings apply always.
  std::vector<SignOnRoute> FindOnRoute(m2::PolylineD const & poly, std::vector<RouteSegment> const & segments) const;
  size_t GetSize() const { return m_entries.size(); }

private:
  std::vector<Entry> m_entries;
  std::unordered_map<uint64_t, std::vector<uint32_t>> m_cells;
};

/// The route ahead for FindSlowdownToAnnounce.
struct SlowdownRoute
{
  m2::PolylineD const & m_poly;
  std::vector<RouteSegment> const & m_segments;
  std::vector<SignOnRoute> const & m_signs;
};

/// Finds the place to announce now: a lower speed limit, a roundabout or a sign of |signs| (sorted by distance) which
/// the car is more than kMinOverKmph too fast for and which comes nearer than the distance to roll out to its speed
/// plus a reaction time. Downhill the car rolls out slower, uphill faster. Of the places soon after it the lowest is
/// announced. Places in |announced| are skipped.
std::optional<Slowdown> FindSlowdownToAnnounce(SlowdownRoute const & route, size_t currentIdx,
                                               double currentDistFromBeginM, double speedMps, time_t now,
                                               std::vector<m2::PointD> const & announced);

/// A speed limit sign of the route: where a new limit starts, in the units of the sign.
struct SpeedLimitSign
{
  m2::PointD m_point;
  SpeedInUnits m_limit;
};

/// Maps&Fly: the places where the speed limit of the route changes to a new numeric one, for the map.
std::vector<SpeedLimitSign> CollectSpeedLimitSigns(std::vector<RouteSegment> const & segments, time_t now);
}  // namespace routing
