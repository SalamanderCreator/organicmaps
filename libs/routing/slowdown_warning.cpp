#include "routing/slowdown_warning.hpp"

#include "routing/turns.hpp"

#include "platform/measurement_utils.hpp"
#include "platform/platform.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include "base/exception.hpp"
#include "base/logging.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace routing
{
namespace
{
DECLARE_EXCEPTION(StopSignsFormatException, RootException);

// 70 km/h on the speedometer, which shows a bit more than GPS.
double constexpr kMinSlowdownSpeedKmph = 65.0;
double constexpr kMinSlowdownKmph = 20.0;
// A lower limit is announced only when the car is faster than it by more than this.
double constexpr kMinOverLimitKmph = 5.0;
double constexpr kRoundaboutKmph = 30.0;
double constexpr kGiveWayKmph = 30.0;
// Rolling out to a stop ends with braking.
double constexpr kStopKmph = 20.0;
// Rolling out in gear without braking, as a van does: from 100 km/h to 70 in about 650 m, to 50 in about 900 m.
double constexpr kRollOutDecelerationMps2 = 0.35;
double constexpr kReactionSec = 3.0;

// A sign is on the route closer than this, and before a junction closer than kSignToJunctionM.
double constexpr kSignOnRouteM = 10.0;
double constexpr kSignToJunctionM = 40.0;
// Mercator units per grid cell, about 1 km.
double constexpr kCellSize = 0.01;

double AnnounceDistanceM(double speedMps, double targetKmph)
{
  double const targetMps = measurement_utils::KmphToMps(targetKmph);
  return (speedMps * speedMps - targetMps * targetMps) / (2 * kRollOutDecelerationMps2) + speedMps * kReactionSec;
}

int32_t ToCell(double coord)
{
  return static_cast<int32_t>(std::floor(coord / kCellSize));
}

uint64_t CellKey(int32_t x, int32_t y)
{
  return (static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32) | static_cast<uint32_t>(y);
}

double SegmentStartDistM(std::vector<RouteSegment> const & segments, size_t i)
{
  return i == 0 ? 0.0 : segments[i - 1].GetDistFromBeginningMeters();
}

// The route changes the road or turns within |distM| after the point |fromDistM| on segment |idx|.
bool JunctionSoonAfter(std::vector<RouteSegment> const & segments, size_t idx, double fromDistM, double distM)
{
  auto const featureId = segments[idx].GetSegment().GetFeatureId();
  for (size_t i = idx; i < segments.size() && SegmentStartDistM(segments, i) <= fromDistM + distM; ++i)
  {
    if (segments[i].GetSegment().GetFeatureId() != featureId)
      return true;
    auto const turn = segments[i].GetTurn().m_turn;
    if (segments[i].GetDistFromBeginningMeters() <= fromDistM + distM && turn != turns::CarDirection::None &&
        turn != turns::CarDirection::GoStraight)
      return true;
  }
  return false;
}
}  // namespace

// StopSigns ---------------------------------------------------------------------------------------
StopSigns::StopSigns(std::vector<Entry> && entries) : m_entries(std::move(entries))
{
  for (uint32_t i = 0; i < m_entries.size(); ++i)
    m_cells[CellKey(ToCell(m_entries[i].m_point.x), ToCell(m_entries[i].m_point.y))].push_back(i);
}

// static
StopSigns StopSigns::Read(Reader const & reader)
{
  NonOwningReaderSource src(reader);
  char magic[4];
  src.Read(magic, sizeof(magic));
  if (std::memcmp(magic, "STP1", sizeof(magic)) != 0)
    MYTHROW(StopSignsFormatException, ("Unknown stop signs file format"));

  auto const count = ReadPrimitiveFromSource<uint32_t>(src);
  size_t constexpr kEntrySize = 2 * sizeof(int32_t) + sizeof(uint8_t);
  if (src.Size() != static_cast<uint64_t>(count) * kEntrySize)
    MYTHROW(StopSignsFormatException, ("Stop signs file size does not match", count, "entries"));

  std::vector<Entry> entries(count);
  for (auto & e : entries)
  {
    auto const lat = ReadPrimitiveFromSource<int32_t>(src);
    auto const lon = ReadPrimitiveFromSource<int32_t>(src);
    e.m_point = mercator::FromLatLon(lat * 1e-7, lon * 1e-7);
    e.m_stop = ReadPrimitiveFromSource<uint8_t>(src) != 0;
  }
  return StopSigns(std::move(entries));
}

// static
StopSigns const & StopSigns::Instance()
{
  static StopSigns const instance = []
  {
    try
    {
      auto signs = Read(*GetPlatform().GetReader(std::string(kFileName)));
      LOG(LINFO, ("Stop signs loaded:", signs.GetSize()));
      return signs;
    }
    catch (RootException const & e)
    {
      LOG(LWARNING, ("No stop signs for car navigation:", e.Msg()));
      return StopSigns();
    }
  }();
  return instance;
}

std::vector<SignOnRoute> StopSigns::FindOnRoute(m2::PolylineD const & poly,
                                                std::vector<RouteSegment> const & segments) const
{
  std::vector<SignOnRoute> result;
  if (m_entries.empty() || poly.GetSize() != segments.size() + 1)
    return result;

  for (size_t i = 0; i < segments.size(); ++i)
  {
    m2::PointD const & a = poly.GetPoint(i);
    m2::PointD const & b = poly.GetPoint(i + 1);
    m2::ParametrizedSegment<m2::PointD> const segment(a, b);
    double const segmentM = mercator::DistanceOnEarth(a, b);
    for (int32_t x = ToCell(std::min(a.x, b.x)); x <= ToCell(std::max(a.x, b.x)); ++x)
    {
      for (int32_t y = ToCell(std::min(a.y, b.y)); y <= ToCell(std::max(a.y, b.y)); ++y)
      {
        auto const it = m_cells.find(CellKey(x, y));
        if (it == m_cells.cend())
          continue;
        for (uint32_t const idx : it->second)
        {
          auto const & e = m_entries[idx];
          auto const proj = segment.ClosestPointTo(e.m_point);
          if (mercator::DistanceOnEarth(proj, e.m_point) > kSignOnRouteM)
            continue;
          double const distM = SegmentStartDistM(segments, i) + std::min(mercator::DistanceOnEarth(a, proj), segmentM);
          if (JunctionSoonAfter(segments, i, distM, kSignToJunctionM))
            result.push_back({.m_distFromBeginM = distM, .m_point = e.m_point, .m_stop = e.m_stop});
        }
      }
    }
  }
  std::sort(result.begin(), result.end(),
            [](SignOnRoute const & l, SignOnRoute const & r) { return l.m_distFromBeginM < r.m_distFromBeginM; });
  return result;
}

std::optional<Slowdown> FindSlowdownToAnnounce(m2::PolylineD const & poly, std::vector<RouteSegment> const & segments,
                                               std::vector<SignOnRoute> const & signs, size_t currentIdx,
                                               double currentDistFromBeginM, double speedMps, time_t now)
{
  double const speedKmph = measurement_utils::MpsToKmph(speedMps);
  if (speedKmph < kMinSlowdownSpeedKmph || currentIdx >= segments.size())
    return {};

  std::optional<Slowdown> result;
  double const maxLookAheadM = AnnounceDistanceM(speedMps, 0.0);
  double prevLimitKmph = -1.0;
  if (auto const limit = segments[currentIdx].GetSpeedLimit(now); limit.IsNumeric())
    prevLimitKmph = limit.GetSpeedKmPH();

  for (size_t i = currentIdx; i < segments.size() && !result; ++i)
  {
    // A new limit starts at the beginning of the segment.
    double const startDistM = SegmentStartDistM(segments, i) - currentDistFromBeginM;
    if (startDistM > maxLookAheadM)
      break;

    if (i > currentIdx)
    {
      if (auto const limit = segments[i].GetSpeedLimit(now); limit.IsNumeric())
      {
        double const limitKmph = limit.GetSpeedKmPH();
        // Compared with the sign before, as GPS speeds are a bit below the speedometer; with the speed after a road
        // without a known limit.
        bool const drop = prevLimitKmph < 0 ? limitKmph <= speedKmph - kMinSlowdownKmph
                                            : limitKmph <= prevLimitKmph - kMinSlowdownKmph;
        prevLimitKmph = limitKmph;
        if (drop && limitKmph < speedKmph - kMinOverLimitKmph && startDistM <= AnnounceDistanceM(speedMps, limitKmph))
        {
          result = Slowdown{.m_kind = SlowdownKind::SpeedLimit,
                            .m_distM = startDistM,
                            .m_point = poly.GetPoint(i),
                            .m_speedLimit = limit};
          break;
        }
      }
    }

    // The turn is at the end of the segment.
    if (segments[i].GetTurn().m_turn == turns::CarDirection::EnterRoundAbout)
    {
      double const endDistM = segments[i].GetDistFromBeginningMeters() - currentDistFromBeginM;
      if (endDistM > 0 && endDistM <= AnnounceDistanceM(speedMps, kRoundaboutKmph))
        result = Slowdown{.m_kind = SlowdownKind::Roundabout, .m_distM = endDistM, .m_point = poly.GetPoint(i + 1)};
    }
  }

  // The nearest sign ahead which is not farther than the other slowdown.
  auto it = std::upper_bound(signs.cbegin(), signs.cend(), currentDistFromBeginM,
                             [](double d, SignOnRoute const & s) { return d < s.m_distFromBeginM; });
  for (; it != signs.cend(); ++it)
  {
    double const distM = it->m_distFromBeginM - currentDistFromBeginM;
    if (distM > maxLookAheadM || (result && distM >= result->m_distM))
      break;
    if (distM <= AnnounceDistanceM(speedMps, it->m_stop ? kStopKmph : kGiveWayKmph))
      return Slowdown{
          .m_kind = it->m_stop ? SlowdownKind::Stop : SlowdownKind::GiveWay, .m_distM = distM, .m_point = it->m_point};
  }
  return result;
}
}  // namespace routing
