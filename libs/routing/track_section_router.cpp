#include "routing/track_section_router.hpp"

#include "routing/checkpoints.hpp"
#include "routing/route.hpp"

#include "geometry/mercator.hpp"
#include "geometry/parametrized_segment.hpp"

#include "base/assert.hpp"

#include <limits>
#include <utility>

namespace routing
{
namespace
{
// Checkpoints are copies of the track points; a little more than the rounding of saved route points.
double constexpr kSamePointM = 1.0;
// A rest of the track shorter than this is not followed any more.
double constexpr kMinRemainderM = 1.0;

bool IsSamePoint(m2::PointD const & a, m2::PointD const & b)
{
  return mercator::DistanceOnEarth(a, b) <= kSamePointM;
}

bool IsSuccess(RouterResultCode code)
{
  return code == RouterResultCode::NoError || code == RouterResultCode::HasWarnings;
}
}  // namespace

TrackSectionRouter::TrackSectionRouter(std::unique_ptr<IRouter> && roadRouter, VehicleType vehicleType,
                                       std::shared_ptr<TrackFollowingData const> track, size_t entryIdx)
  : m_roadRouter(std::move(roadRouter))
  , m_vehicleType(vehicleType)
  , m_track(std::move(track))
  , m_entryIdx(entryIdx)
{
  CHECK(m_roadRouter, ());
  CHECK(m_track && m_track->m_points.size() >= 2, ());
  CHECK(m_track->m_stopPointIndexes.empty(), ());
}

void TrackSectionRouter::ClearState()
{
  m_minRemainderIdx = 0;
  m_roadRouter->ClearState();
}

// static
bool TrackSectionRouter::HasTrackLeg(TrackFollowingData const & track, size_t entryIdx, Checkpoints const & checkpoints)
{
  auto const & points = checkpoints.GetPoints();
  size_t const passed = checkpoints.GetPassedIdx();
  if (entryIdx < passed || entryIdx + 1 >= points.size())
    return false;
  // After the entry was passed, the entry checkpoint is the current position.
  return IsSamePoint(points[entryIdx + 1], track.m_points.back().GetPoint()) &&
         (entryIdx == passed || IsSamePoint(points[entryIdx], track.m_points.front().GetPoint()));
}

std::shared_ptr<TrackFollowingData const> TrackSectionRouter::GetRemainder(m2::PointD const & position)
{
  auto const & points = m_track->m_points;
  if (IsSamePoint(position, points.front().GetPoint()) && m_minRemainderIdx == 0)
    return m_track;

  size_t bestIdx = m_minRemainderIdx;
  m2::PointD bestPoint = points[bestIdx].GetPoint();
  double bestDist = std::numeric_limits<double>::max();
  for (size_t i = m_minRemainderIdx; i + 1 < points.size(); ++i)
  {
    m2::ParametrizedSegment<m2::PointD> const segment(points[i].GetPoint(), points[i + 1].GetPoint());
    double const dist = segment.SquaredDistanceToPoint(position);
    if (dist < bestDist)
    {
      bestDist = dist;
      bestIdx = i;
      bestPoint = segment.ClosestPointTo(position);
    }
  }
  m_minRemainderIdx = bestIdx;

  auto remainder = std::make_shared<TrackFollowingData>();
  remainder->m_points.emplace_back(bestPoint, points[bestIdx].GetAltitude());
  for (size_t i = bestIdx + 1; i < points.size(); ++i)
    remainder->m_points.push_back(points[i]);
  if (mercator::DistanceOnEarth(bestPoint, points.back().GetPoint()) < kMinRemainderM)
  {
    // Nothing is left of the track: straight to its end.
    remainder->m_points = {geometry::PointWithAltitude(position, points.back().GetAltitude()), points.back()};
  }
  return remainder;
}

RouterResultCode TrackSectionRouter::CalculateRoute(Checkpoints const & checkpoints, m2::PointD const & startDirection,
                                                    bool adjustToPrevRoute, bool needAlternatives,
                                                    RouterDelegate const & delegate, RoutesResult & result)
{
  if (!HasTrackLeg(*m_track, m_entryIdx, checkpoints))
  {
    return m_roadRouter->CalculateRoute(checkpoints, startDirection, adjustToPrevRoute, needAlternatives, delegate,
                                        result);
  }

  size_t const k = m_entryIdx;
  size_t const passed = checkpoints.GetPassedIdx();
  auto const & points = checkpoints.GetPoints();
  if (k > passed)
    m_minRemainderIdx = 0;

  std::vector<RouteBase> parts;
  bool hasWarnings = false;
  auto const addRoadPart = [&](size_t from, size_t to, m2::PointD const & direction)
  {
    RoutesResult partResult;
    auto const code = m_roadRouter->CalculateRoute(
        Checkpoints(CheckpointsGeometry(points.begin() + from, points.begin() + to + 1)), direction,
        false /* adjustToPrevRoute */, false /* needAlternatives */, delegate, partResult);
    if (IsSuccess(code) && partResult.IsValid())
    {
      hasWarnings = hasWarnings || code == RouterResultCode::HasWarnings;
      parts.push_back(std::move(partResult.GetActive()));
    }
    return code;
  };

  if (k > passed)
  {
    auto const code = addRoadPart(passed, k, startDirection);
    if (!IsSuccess(code))
      return code;
  }

  {
    auto const track = k == passed ? GetRemainder(points[k]) : m_track;
    TrackRouter trackRouter(m_vehicleType, track);
    RoutesResult partResult;
    auto const code =
        trackRouter.CalculateRoute(Checkpoints(points[k], points[k + 1]), m2::PointD::Zero(),
                                   false /* adjustToPrevRoute */, false /* needAlternatives */, delegate, partResult);
    if (!IsSuccess(code))
      return code;
    parts.push_back(std::move(partResult.GetActive()));
  }

  if (k + 2 < points.size())
  {
    auto const code = addRoadPart(k + 1, points.size() - 1, m2::PointD::Zero());
    if (!IsSuccess(code))
      return code;
  }

  if (delegate.IsCancelled())
    return RouterResultCode::Cancelled;

  Route route;
  JoinRoutes(parts, checkpoints, route);
  result.MakeFrom(GetName(), std::move(route));
  return hasWarnings ? RouterResultCode::HasWarnings : RouterResultCode::NoError;
}

// static
void TrackSectionRouter::JoinRoutes(std::vector<RouteBase> const & parts, Checkpoints const & checkpoints,
                                    Route & route)
{
  std::vector<RouteSegment> segments;
  std::vector<Route::SubrouteAttrs> subroutes;
  std::vector<RouteWarning> warnings;
  for (size_t i = 0; i < checkpoints.GetPassedIdx(); ++i)
  {
    subroutes.emplace_back(geometry::PointWithAltitude(checkpoints.GetPoint(i), geometry::kInvalidAltitude),
                           geometry::PointWithAltitude(checkpoints.GetPoint(i + 1), geometry::kInvalidAltitude),
                           0 /* beginSegmentIdx */, 0 /* endSegmentIdx */);
  }

  double distM = 0;
  double distMerc = 0;
  double timeS = 0;
  for (size_t p = 0; p < parts.size(); ++p)
  {
    auto const & part = parts[p];
    size_t const segmentOffset = segments.size();
    auto const & partSegments = part.GetRouteSegments();
    CHECK(!partSegments.empty(), ());
    for (auto const & partSegment : partSegments)
    {
      auto & segment = segments.emplace_back(partSegment);
      segment.SetTurnIndex(static_cast<uint32_t>(segment.GetTurn().m_index + segmentOffset));
      segment.SetDistancesAndTime(segment.GetDistFromBeginningMeters() + distM,
                                  segment.GetDistFromBeginningMerc() + distMerc,
                                  segment.GetTimeFromBeginningSec() + timeS);
    }
    // The finish of a part is a stop on the way.
    if (p + 1 < parts.size())
      segments.back().ClearTurn();

    for (auto const & subroute : part.GetSubroutes())
    {
      subroutes.emplace_back(subroute.GetStart(), subroute.GetFinish(), subroute.GetBeginSegmentIdx() + segmentOffset,
                             subroute.GetEndSegmentIdx() + segmentOffset);
    }
    warnings.insert(warnings.end(), part.GetWarnings().begin(), part.GetWarnings().end());

    distM = partSegments.back().GetDistFromBeginningMeters() + distM;
    distMerc = partSegments.back().GetDistFromBeginningMerc() + distMerc;
    timeS = partSegments.back().GetTimeFromBeginningSec() + timeS;
  }

  route.SetRouteSegments(std::move(segments));
  route.SetSubroutes(std::move(subroutes), checkpoints.GetPassedIdx());
  route.SetWarnings(std::move(warnings));
}
}  // namespace routing
