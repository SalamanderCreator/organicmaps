#include "routing/slowdown_warning.hpp"

#include "routing/turns.hpp"

#include "platform/measurement_utils.hpp"
#include "platform/platform.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include "base/assert.hpp"
#include "base/exception.hpp"
#include "base/logging.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iterator>

namespace routing
{
namespace
{
DECLARE_EXCEPTION(StopSignsFormatException, RootException);

// A slowdown is announced when the car is faster than its speed by more than this.
double constexpr kMinOverKmph = 10.0;
double constexpr kRoundaboutKmph = 30.0;
double constexpr kGiveWayKmph = 30.0;
double constexpr kLevelCrossingKmph = 30.0;
// Rolling out to a stop ends with braking.
double constexpr kStopKmph = 20.0;
// Rolling out in gear without braking, as a van does on a flat road: from 100 km/h to 70 in about 600 m, to 50 in
// about 850 m.
double constexpr kRollOutDecelerationMps2 = 0.35;
// Downhill the slope cancels the rolling out from about 4 %; then the car slows down with a bit of engine braking.
double constexpr kMinDecelerationMps2 = 0.2;
double constexpr kGravityMps2 = 9.81;
double constexpr kReactionSec = 2.0;
// Slowdowns this soon after the first one, or due at the same time, are announced together with the lowest speed.
double constexpr kGroupM = 500.0;
// Mercator distance of a place announced before.
double constexpr kAnnouncedEps = 1e-6;

// A sign is on the route's own road closer than this (geometry is simplified a bit), and before a junction closer
// than kSignToJunctionM. Signs of side roads stand some metres off it.
double constexpr kSignOnRouteM = 3.0;
double constexpr kSignToJunctionM = 40.0;
// Mercator units per grid cell, about 1 km.
double constexpr kCellSize = 0.01;

// Rolling out from |speedMps| to |targetKmph| on a road rising by |slope| (negative downhill), plus a reaction time.
double AnnounceDistanceM(double speedMps, double targetKmph, double slope)
{
  double const targetMps = measurement_utils::KmphToMps(targetKmph);
  double const deceleration = std::max(kMinDecelerationMps2, kRollOutDecelerationMps2 + kGravityMps2 * slope);
  return (speedMps * speedMps - targetMps * targetMps) / (2 * deceleration) + speedMps * kReactionSec;
}

double TargetKmph(SlowdownKind kind)
{
  switch (kind)
  {
  case SlowdownKind::Roundabout: return kRoundaboutKmph;
  case SlowdownKind::Stop: return kStopKmph;
  case SlowdownKind::GiveWay: return kGiveWayKmph;
  case SlowdownKind::LevelCrossing: return kLevelCrossingKmph;
  case SlowdownKind::SpeedLimit: break;
  }
  UNREACHABLE();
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

// The altitude of the route |distFromBeginM| from its start, if known.
std::optional<double> AltitudeAt(std::vector<RouteSegment> const & segments, double distFromBeginM)
{
  auto const it = std::lower_bound(segments.cbegin(), segments.cend(), distFromBeginM,
                                   [](RouteSegment const & s, double d) { return s.GetDistFromBeginningMeters() < d; });
  if (it == segments.cend())
    return {};
  auto const end = it->GetJunction().GetAltitude();
  if (end == geometry::kInvalidAltitude)
    return {};
  if (it == segments.cbegin())
    return end;
  auto const start = std::prev(it)->GetJunction().GetAltitude();
  double const startDistM = std::prev(it)->GetDistFromBeginningMeters();
  double const lengthM = it->GetDistFromBeginningMeters() - startDistM;
  if (start == geometry::kInvalidAltitude || lengthM <= 0)
    return end;
  return start + (end - start) * (distFromBeginM - startDistM) / lengthM;
}

struct Candidate
{
  SlowdownKind m_kind;
  double m_distM;
  m2::PointD m_point;
  double m_targetKmph;
  SpeedInUnits m_speedLimit;
};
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
    switch (ReadPrimitiveFromSource<uint8_t>(src))
    {
    case 0: e.m_kind = SlowdownKind::GiveWay; break;
    case 1: e.m_kind = SlowdownKind::Stop; break;
    default: e.m_kind = SlowdownKind::LevelCrossing; break;
    }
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
          if (e.m_kind == SlowdownKind::LevelCrossing || JunctionSoonAfter(segments, i, distM, kSignToJunctionM))
            result.push_back({.m_distFromBeginM = distM, .m_point = e.m_point, .m_kind = e.m_kind});
        }
      }
    }
  }
  std::sort(result.begin(), result.end(),
            [](SignOnRoute const & l, SignOnRoute const & r) { return l.m_distFromBeginM < r.m_distFromBeginM; });
  return result;
}

std::optional<Slowdown> FindSlowdownToAnnounce(SlowdownRoute const & route, size_t currentIdx,
                                               double currentDistFromBeginM, double speedMps, time_t now,
                                               std::vector<m2::PointD> const & announced)
{
  auto const & segments = route.m_segments;
  double const speedKmph = measurement_utils::MpsToKmph(speedMps);
  // Nothing to roll out for below the lowest target speed.
  if (speedKmph <= kStopKmph + kMinOverKmph || currentIdx >= segments.size())
    return {};

  auto const isAnnounced = [&announced](m2::PointD const & p)
  {
    return std::any_of(announced.cbegin(), announced.cend(),
                       [&p](auto const & a) { return a.EqualDxDy(p, kAnnouncedEps); });
  };

  // The places ahead the car is too fast for, nearest first, up to the farthest possible announcement and a group.
  double const maxLookAheadM = AnnounceDistanceM(speedMps, 0.0, -1.0) + kGroupM;
  std::vector<Candidate> candidates;
  auto const add = [&](Candidate && c)
  {
    if (c.m_distM > 0 && speedKmph > c.m_targetKmph + kMinOverKmph && !isAnnounced(c.m_point))
      candidates.push_back(std::move(c));
  };

  std::optional<MaxspeedType> prevLimitKmph;
  if (auto const limit = segments[currentIdx].GetSpeedLimit(now); limit.IsNumeric())
    prevLimitKmph = limit.GetSpeedKmPH();
  for (size_t i = currentIdx; i < segments.size(); ++i)
  {
    // A new limit starts at the beginning of the segment.
    double const startDistM = SegmentStartDistM(segments, i) - currentDistFromBeginM;
    if (startDistM > maxLookAheadM)
      break;

    if (i > currentIdx)
    {
      if (auto const limit = segments[i].GetSpeedLimit(now); limit.IsNumeric())
      {
        if (prevLimitKmph != limit.GetSpeedKmPH())
        {
          add({.m_kind = SlowdownKind::SpeedLimit,
               .m_distM = startDistM,
               .m_point = route.m_poly.GetPoint(i),
               .m_targetKmph = static_cast<double>(limit.GetSpeedKmPH()),
               .m_speedLimit = limit});
        }
        prevLimitKmph = limit.GetSpeedKmPH();
      }
    }

    // The turn is at the end of the segment.
    if (segments[i].GetTurn().m_turn == turns::CarDirection::EnterRoundAbout)
    {
      add({.m_kind = SlowdownKind::Roundabout,
           .m_distM = segments[i].GetDistFromBeginningMeters() - currentDistFromBeginM,
           .m_point = route.m_poly.GetPoint(i + 1),
           .m_targetKmph = kRoundaboutKmph});
    }
  }

  auto it = std::upper_bound(route.m_signs.cbegin(), route.m_signs.cend(), currentDistFromBeginM,
                             [](double d, SignOnRoute const & s) { return d < s.m_distFromBeginM; });
  for (; it != route.m_signs.cend() && it->m_distFromBeginM - currentDistFromBeginM <= maxLookAheadM; ++it)
  {
    add({.m_kind = it->m_kind,
         .m_distM = it->m_distFromBeginM - currentDistFromBeginM,
         .m_point = it->m_point,
         .m_targetKmph = TargetKmph(it->m_kind)});
  }

  std::sort(candidates.begin(), candidates.end(),
            [](Candidate const & l, Candidate const & r) { return l.m_distM < r.m_distM; });

  auto const currentAltitude = AltitudeAt(segments, currentDistFromBeginM);
  auto const isDue = [&](Candidate const & c)
  {
    double slope = 0.0;
    if (auto const altitude = AltitudeAt(segments, currentDistFromBeginM + c.m_distM); altitude && currentAltitude)
      slope = (*altitude - *currentAltitude) / c.m_distM;
    return c.m_distM <= AnnounceDistanceM(speedMps, c.m_targetKmph, slope);
  };
  auto const due = std::find_if(candidates.cbegin(), candidates.cend(), isDue);
  if (due == candidates.cend())
    return {};

  // The lowest of the places soon after, the nearest of equal ones.
  auto lowest = due;
  Slowdown result;
  for (auto c = due; c != candidates.cend(); ++c)
  {
    // Also the later ones due now, which would be spoken right after.
    if (c->m_distM > due->m_distM + kGroupM && !isDue(*c))
      continue;
    result.m_covered.push_back(c->m_point);
    if (c->m_targetKmph < lowest->m_targetKmph)
      lowest = c;
  }
  result.m_kind = lowest->m_kind;
  result.m_distM = lowest->m_distM;
  result.m_point = lowest->m_point;
  result.m_speedLimit = lowest->m_speedLimit;
  return result;
}

std::vector<SpeedLimitSign> CollectSpeedLimitSigns(std::vector<RouteSegment> const & segments, time_t now)
{
  std::vector<SpeedLimitSign> signs;
  std::optional<MaxspeedType> prevKmph;
  for (size_t i = 0; i < segments.size(); ++i)
  {
    auto const limit = segments[i].GetSpeedLimit(now);
    if (!limit.IsNumeric())
      continue;
    // The first limit is shown by the speed widget; a new one starts at the end of the previous segment.
    if (prevKmph && *prevKmph != limit.GetSpeedKmPH())
      signs.push_back({segments[i - 1].GetJunction().GetPoint(), limit});
    prevKmph = limit.GetSpeedKmPH();
  }
  return signs;
}
}  // namespace routing
