#include "testing/testing.hpp"

#include "routing/checkpoints.hpp"
#include "routing/route.hpp"
#include "routing/router_delegate.hpp"
#include "routing/track_section_router.hpp"

#include "geometry/mercator.hpp"
#include "geometry/point_with_altitude.hpp"

#include <memory>
#include <utility>
#include <vector>

namespace track_section_router_tests
{
using namespace routing;

using PWA = geometry::PointWithAltitude;

m2::PointD MeterPoint(double x, double y)
{
  return {mercator::MetersToMercator(x), mercator::MetersToMercator(y)};
}

// Leads straight through the checkpoints, one real segment per leg, and records its calls.
class StraightRouter final : public IRouter
{
public:
  std::string GetName() const override { return "straight"; }
  void ClearState() override {}
  void SetGuides(GuidesTracks &&) override {}
  bool FindClosestProjectionToRoad(m2::PointD const &, m2::PointD const &, double, EdgeProj &) override
  {
    return false;
  }

  RouterResultCode CalculateRoute(Checkpoints const & checkpoints, m2::PointD const &, bool, bool,
                                  RouterDelegate const &, RoutesResult & result) override
  {
    m_calls.push_back(checkpoints.GetPoints());
    auto const & points = checkpoints.GetPoints();
    std::vector<RouteSegment> segments;
    std::vector<Route::SubrouteAttrs> subroutes;
    double distM = 0;
    double distMerc = 0;
    for (size_t i = 1; i < points.size(); ++i)
    {
      distM += mercator::DistanceOnEarth(points[i - 1], points[i]);
      distMerc += points[i - 1].Length(points[i]);
      bool const last = i + 1 == points.size();
      turns::TurnItem turn(static_cast<uint32_t>(i),
                           last ? turns::CarDirection::ReachedYourDestination : turns::CarDirection::TurnRight);
      if (last)
        turn.m_pedestrianTurn = turns::PedestrianDirection::ReachedYourDestination;
      segments.emplace_back(Segment(0, 0, static_cast<uint32_t>(i - 1), true), turn, PWA(points[i], 0),
                            RouteSegment::RoadNameInfo{});
      segments.back().SetDistancesAndTime(distM, distMerc, distM);
      subroutes.emplace_back(PWA(points[i - 1], 0), PWA(points[i], 0), i - 1, i);
    }
    Route route;
    route.SetRouteSegments(std::move(segments));
    route.SetSubroutes(std::move(subroutes));
    result.MakeFrom(GetName(), std::move(route));
    return RouterResultCode::NoError;
  }

  std::vector<CheckpointsGeometry> m_calls;
};

std::shared_ptr<TrackFollowingData const> MakeTrack()
{
  auto data = std::make_shared<TrackFollowingData>();
  for (double x = 0; x <= 400; x += 100)
    data->m_points.emplace_back(MeterPoint(x, 1000), 500);
  return data;
}

Route Calculate(TrackSectionRouter & router, Checkpoints const & checkpoints)
{
  RouterDelegate delegate;
  RoutesResult result;
  TEST_EQUAL(router.CalculateRoute(checkpoints, m2::PointD::Zero(), false, false, delegate, result),
             RouterResultCode::NoError, ());
  TEST(result.IsValid(), ());
  return Route(result.GetActive());
}

UNIT_TEST(TrackSectionRouter_RoadsBeforeAndAfterTheTrack)
{
  auto const track = MakeTrack();
  auto road = std::make_unique<StraightRouter>();
  auto const * roadRaw = road.get();
  TrackSectionRouter router(std::move(road), VehicleType::Pedestrian, track, 2 /* entryIdx */);

  m2::PointD const start = MeterPoint(0, 0);
  m2::PointD const stop = MeterPoint(0, 500);
  m2::PointD const entry = track->m_points.front().GetPoint();
  m2::PointD const exit = track->m_points.back().GetPoint();
  m2::PointD const finish = MeterPoint(400, 0);
  auto const route = Calculate(router, Checkpoints({start, stop, entry, exit, finish}));

  TEST_EQUAL(roadRaw->m_calls.size(), 2, ());
  TEST_EQUAL(roadRaw->m_calls[0], CheckpointsGeometry({start, stop, entry}), ());
  TEST_EQUAL(roadRaw->m_calls[1], CheckpointsGeometry({exit, finish}), ());

  // Every checkpoint leg is a subroute: two roads, the track and the road to the finish.
  TEST_EQUAL(route.GetSubrouteCount(), 4, ());
  // 2 road segments, the zero approach and 4 track segments, 1 road segment.
  auto const & segments = route.GetRouteSegments();
  TEST_EQUAL(segments.size(), 8, ());
  for (size_t i = 0; i < segments.size(); ++i)
  {
    TEST_EQUAL(segments[i].GetTurn().m_index, i + 1, (i));
    if (i > 0)
    {
      TEST_GREATER_OR_EQUAL(segments[i].GetDistFromBeginningMeters(), segments[i - 1].GetDistFromBeginningMeters(),
                            (i));
    }
  }
  // Only the finish is reached; the end of the road to the track is a stop on the way.
  TEST(!segments[1].GetTurn().IsTurnReachedYourDestination(), ());
  TEST(segments.back().GetTurn().IsTurnReachedYourDestination(), ());
  TEST_EQUAL(route.GetSubrouteAttrs(2).GetStart().GetPoint(), entry, ());
  TEST_EQUAL(route.GetSubrouteAttrs(2).GetFinish().GetPoint(), exit, ());
  // The track keeps its heights.
  TEST_EQUAL(segments[3].GetJunction().GetAltitude(), 500, ());

  double const expectedM = mercator::DistanceOnEarth(start, stop) + mercator::DistanceOnEarth(stop, entry) +
                           mercator::DistanceOnEarth(entry, exit) + mercator::DistanceOnEarth(exit, finish);
  TEST_ALMOST_EQUAL_ABS(segments.back().GetDistFromBeginningMeters(), expectedM, 1.0, ());
  TEST_ALMOST_EQUAL_ABS(route.GetTotalDistanceMeters(), expectedM, 1.0, ());
}

UNIT_TEST(TrackSectionRouter_RebuildOnTheTrack)
{
  auto const track = MakeTrack();
  auto road = std::make_unique<StraightRouter>();
  auto const * roadRaw = road.get();
  TrackSectionRouter router(std::move(road), VehicleType::Pedestrian, track, 1 /* entryIdx */);

  m2::PointD const entry = track->m_points.front().GetPoint();
  m2::PointD const exit = track->m_points.back().GetPoint();
  m2::PointD const finish = MeterPoint(400, 0);
  Checkpoints checkpoints({MeterPoint(0, 0), entry, exit, finish});
  checkpoints.PassNextPoint();
  // On the track, 10 m beside it after 250 m.
  checkpoints.SetPointFrom(MeterPoint(250, 1010));
  auto const route = Calculate(router, checkpoints);

  // Only the road after the track.
  TEST_EQUAL(roadRaw->m_calls.size(), 1, ());
  TEST_EQUAL(route.GetSubrouteCount(), 3, ());
  TEST_EQUAL(route.GetSubrouteAttrs(0).GetSize(), 0, ("The passed leg is empty."));
  // The approach to the track, then the rest of it from 250 m on: 150 m, then 400 m of road.
  TEST_ALMOST_EQUAL_ABS(route.GetTotalDistanceMeters(), 10 + 150 + mercator::DistanceOnEarth(exit, finish), 2.0, ());
}

UNIT_TEST(TrackSectionRouter_RoadsOnlyWithoutTheTrackLeg)
{
  auto const track = MakeTrack();
  auto road = std::make_unique<StraightRouter>();
  auto const * roadRaw = road.get();
  TrackSectionRouter router(std::move(road), VehicleType::Bicycle, track, 1 /* entryIdx */);

  // A stop between entry and exit breaks the track leg.
  auto const route = Calculate(router, Checkpoints({MeterPoint(0, 0), track->m_points.front().GetPoint(),
                                                    MeterPoint(200, 500), track->m_points.back().GetPoint()}));
  TEST_EQUAL(roadRaw->m_calls.size(), 1, ());
  TEST_EQUAL(route.GetSubrouteCount(), 3, ());
}
}  // namespace track_section_router_tests
