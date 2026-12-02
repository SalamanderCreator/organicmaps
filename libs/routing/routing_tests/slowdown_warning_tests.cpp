#include "testing/testing.hpp"

#include "routing/slowdown_warning.hpp"

#include "platform/measurement_utils.hpp"

#include "geometry/mercator.hpp"

#include <vector>

namespace slowdown_warning_tests
{
using namespace routing;

time_t constexpr kNow = 1700000000;
double constexpr kSegmentM = 100.0;

struct TestRoute
{
  m2::PolylineD m_poly;
  std::vector<RouteSegment> m_segments;
};

// Segments of 100 m to the east; limitsKmph[i] == 0 means no limit is known. featureIds default to one road,
// altitudes (of the segment ends) to none.
TestRoute MakeRoute(std::vector<MaxspeedType> const & limitsKmph, size_t roundaboutIdx = SIZE_MAX,
                    std::vector<uint32_t> const & featureIds = {},
                    std::vector<geometry::Altitude> const & altitudes = {})
{
  TestRoute route;
  auto const start = mercator::FromLatLon(50.0, 10.0);
  double const step = mercator::MetersToMercator(kSegmentM) / std::cos(math::DegToRad(50.0));
  route.m_poly.Add(start);
  for (size_t i = 0; i < limitsKmph.size(); ++i)
  {
    turns::TurnItem turn;
    if (i == roundaboutIdx)
      turn.m_turn = turns::CarDirection::EnterRoundAbout;
    uint32_t const featureId = featureIds.empty() ? 0 : featureIds[i];
    m2::PointD const end = {start.x + step * (i + 1), start.y};
    geometry::PointWithAltitude const junction(end, altitudes.empty() ? geometry::kInvalidAltitude : altitudes[i]);
    RouteSegment s(Segment(0, featureId, 0, true), turn, junction, {});
    s.SetDistancesAndTime(kSegmentM * (i + 1), 0, 0);
    if (limitsKmph[i] != 0)
      s.SetSpeedLimit(Maxspeed(measurement_utils::Units::Metric, limitsKmph[i], kInvalidSpeed));
    route.m_segments.push_back(std::move(s));
    route.m_poly.Add(end);
  }
  return route;
}

double Mps(double kmph)
{
  return measurement_utils::KmphToMps(kmph);
}

std::optional<Slowdown> Find(TestRoute const & r, size_t idx, double distM, double kmph,
                             std::vector<SignOnRoute> const & signs = {},
                             std::vector<m2::PointD> const & announced = {})
{
  return FindSlowdownToAnnounce({r.m_poly, r.m_segments, signs}, idx, distM, Mps(kmph), kNow, announced);
}

UNIT_TEST(Slowdown_SpeedLimitDrop)
{
  // 100 -> 70 starts 400 m ahead, rolling out takes about 525 m.
  auto const s = Find(MakeRoute({100, 100, 100, 100, 70, 70}), 0, 0, 100);
  TEST(s, ());
  TEST(s->m_kind == SlowdownKind::SpeedLimit, ());
  TEST_ALMOST_EQUAL_ABS(s->m_distM, 400.0, 1e-6, ());
  TEST_EQUAL(s->m_speedLimit.GetSpeed(), 70, ());
}

UNIT_TEST(Slowdown_TooFarOrSlowEnough)
{
  // 1 km ahead is too early.
  TEST(!Find(MakeRoute({100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 70}), 0, 0, 100), ());
  // Not more than 10 km/h too fast for the new limit.
  TEST(!Find(MakeRoute({100, 70, 70}), 0, 0, 80), ());
  TEST(!Find(MakeRoute({100, 90, 90}), 0, 0, 98), ());
}

UNIT_TEST(Slowdown_SmallDropsAndLowSpeeds)
{
  // 100 -> 90 at 105 km/h and 50 -> 30 at 45 km/h are announced too.
  TEST(Find(MakeRoute({100, 90, 90}), 0, 0, 105), ());
  TEST(Find(MakeRoute({50, 30, 30}), 0, 0, 45), ());
}

UNIT_TEST(Slowdown_AfterUnknownLimit)
{
  // A 70 after a road without a known limit at 82 km/h.
  auto const s = Find(MakeRoute({0, 0, 70, 70}), 0, 50, 82);
  TEST(s, ());
  TEST_ALMOST_EQUAL_ABS(s->m_distM, 150.0, 1e-6, ());
}

UNIT_TEST(Slowdown_SameLimitIsNotRepeated)
{
  // After passing the start of the 50 zone the next 50 segments are no new slowdown.
  TEST(!Find(MakeRoute({100, 50, 50, 50}), 1, 150, 90), ());
}

UNIT_TEST(Slowdown_Roundabout)
{
  // The roundabout is at the end of segment 3, 400 m ahead.
  auto const s = Find(MakeRoute({0, 0, 0, 0, 0}, 3), 0, 0, 90);
  TEST(s, ());
  TEST(s->m_kind == SlowdownKind::Roundabout, ());
  TEST_ALMOST_EQUAL_ABS(s->m_distM, 400.0, 1e-6, ());
}

UNIT_TEST(Slowdown_LowestOfCloseOnes)
{
  // 70 at 300 m and 50 at 500 m are announced as one 50.
  auto const route = MakeRoute({100, 100, 100, 70, 70, 50, 50, 50, 50, 50, 50, 50, 50, 50, 50, 50});
  auto const s = Find(route, 0, 0, 100);
  TEST(s, ());
  TEST(s->m_kind == SlowdownKind::SpeedLimit, ());
  TEST_EQUAL(s->m_speedLimit.GetSpeed(), 50, ());
  TEST_ALMOST_EQUAL_ABS(s->m_distM, 500.0, 1e-6, ());
  TEST_EQUAL(s->m_covered.size(), 2, ());
  // Once announced, they are not announced again.
  TEST(!Find(route, 0, 0, 100, {}, s->m_covered), ());

  // A stop sign at 900 m, due at the same time, wins.
  std::vector<SignOnRoute> const signs = {{.m_distFromBeginM = 900, .m_point = {1, 1}, .m_kind = SlowdownKind::Stop}};
  auto const s2 = Find(route, 0, 0, 100, signs);
  TEST(s2, ());
  TEST(s2->m_kind == SlowdownKind::Stop, ());
  TEST_EQUAL(s2->m_covered.size(), 3, ());
}

UNIT_TEST(Slowdown_NearestSignWins)
{
  auto const route = MakeRoute({100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100});
  std::vector<SignOnRoute> const signs = {
      {.m_distFromBeginM = 50, .m_point = {1, 1}, .m_kind = SlowdownKind::Stop},
      {.m_distFromBeginM = 300, .m_point = {2, 2}, .m_kind = SlowdownKind::GiveWay},
      {.m_distFromBeginM = 1100, .m_point = {3, 3}, .m_kind = SlowdownKind::LevelCrossing}};
  // The stop sign 50 m behind is passed, the give way sign comes first.
  auto const s = Find(route, 1, 100, 100, signs);
  TEST(s, ());
  TEST(s->m_kind == SlowdownKind::GiveWay, ());
  TEST_ALMOST_EQUAL_ABS(s->m_distM, 200.0, 1e-6, ());
  // After it the level crossing.
  auto const s2 = Find(route, 5, 500, 100, signs);
  TEST(s2, ());
  TEST(s2->m_kind == SlowdownKind::LevelCrossing, ());
}

UNIT_TEST(Slowdown_Downhill)
{
  // 100 -> 70 starts 700 m ahead: too early on a flat road, in time 60 m (8.6 %) downhill.
  std::vector<MaxspeedType> const limits = {100, 100, 100, 100, 100, 100, 100, 70, 70};
  TEST(!Find(MakeRoute(limits), 0, 0, 100), ());
  std::vector<geometry::Altitude> downhill;
  for (int i = 0; i < 9; ++i)
    downhill.push_back(static_cast<geometry::Altitude>(500 - 10 * (i + 1)));
  // The first segment ends at 490 m, the route starts at about 500 m.
  TEST(Find(MakeRoute(limits, SIZE_MAX, {}, downhill), 1, 100, 100), ());
  // Uphill a 70 400 m ahead comes later.
  std::vector<geometry::Altitude> uphill;
  for (int i = 0; i < 9; ++i)
    uphill.push_back(static_cast<geometry::Altitude>(500 + 10 * (i + 1)));
  TEST(!Find(MakeRoute({100, 100, 100, 100, 70, 70}, SIZE_MAX, {}, uphill), 1, 100, 100), ());
  TEST(Find(MakeRoute({100, 100, 100, 100, 70, 70}), 1, 100, 100), ());
}

UNIT_TEST(StopSigns_OnlyOwnRoadBeforeJunction)
{
  // Road 1 for 300 m, then road 2.
  auto const route = MakeRoute({0, 0, 0, 0, 0}, SIZE_MAX, {1, 1, 1, 2, 2});
  auto const & poly = route.m_poly;
  auto const at = [&poly](double m, double offsetM = 0)
  {
    auto const a = poly.GetPoint(0);
    auto const b = poly.GetPoint(1);
    return a + (b - a) * (m / kSegmentM) +
           m2::PointD(0, mercator::MetersToMercator(offsetM) / std::cos(math::DegToRad(50.0)));
  };
  // 20 m before the junction at 300 m: applies. 120 m before it and 20 m after it: other direction or no junction.
  // 8 m beside the route: a side road's sign. A level crossing applies without a junction.
  StopSigns const signs({{at(280), SlowdownKind::Stop},
                         {at(180), SlowdownKind::GiveWay},
                         {at(320), SlowdownKind::GiveWay},
                         {at(290, 8), SlowdownKind::Stop},
                         {at(150), SlowdownKind::LevelCrossing}});
  auto const found = signs.FindOnRoute(poly, route.m_segments);
  TEST_EQUAL(found.size(), 2, ());
  TEST(found[0].m_kind == SlowdownKind::LevelCrossing, ());
  TEST(found[1].m_kind == SlowdownKind::Stop, ());
  TEST_ALMOST_EQUAL_ABS(found[1].m_distFromBeginM, 280.0, 0.5, ());
}

UNIT_TEST(SpeedLimitSigns_WhereTheLimitChanges)
{
  // Unknown limits in between keep the previous one, raised limits get a sign too.
  auto const route = MakeRoute({100, 100, 70, 0, 70, 100});
  auto const signs = CollectSpeedLimitSigns(route.m_segments, kNow);
  TEST_EQUAL(signs.size(), 2, ());
  TEST(signs[0].m_point.EqualDxDy(route.m_poly.GetPoint(2), 1e-9), ());
  TEST_EQUAL(signs[0].m_limit.GetSpeed(), 70, ());
  TEST(signs[1].m_point.EqualDxDy(route.m_poly.GetPoint(5), 1e-9), ());
  TEST_EQUAL(signs[1].m_limit.GetSpeed(), 100, ());
}
}  // namespace slowdown_warning_tests
