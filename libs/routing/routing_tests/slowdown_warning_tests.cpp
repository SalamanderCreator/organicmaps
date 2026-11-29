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

// Segments of 100 m to the east; limitsKmph[i] == 0 means no limit is known. featureIds default to one road.
TestRoute MakeRoute(std::vector<MaxspeedType> const & limitsKmph, size_t roundaboutIdx = SIZE_MAX,
                    std::vector<uint32_t> const & featureIds = {})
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
    RouteSegment s(Segment(0, featureId, 0, true), turn, {}, {});
    s.SetDistancesAndTime(kSegmentM * (i + 1), 0, 0);
    if (limitsKmph[i] != 0)
      s.SetSpeedLimit(Maxspeed(measurement_utils::Units::Metric, limitsKmph[i], kInvalidSpeed));
    route.m_segments.push_back(std::move(s));
    route.m_poly.Add({start.x + step * (i + 1), start.y});
  }
  return route;
}

double Mps(double kmph)
{
  return measurement_utils::KmphToMps(kmph);
}

std::optional<Slowdown> Find(TestRoute const & r, size_t idx, double distM, double kmph,
                             std::vector<SignOnRoute> const & signs = {})
{
  return FindSlowdownToAnnounce(r.m_poly, r.m_segments, signs, idx, distM, Mps(kmph), kNow);
}

UNIT_TEST(Slowdown_SpeedLimitDrop)
{
  // 100 -> 70 starts 400 m ahead, rolling out takes about 470 m.
  auto const s = Find(MakeRoute({100, 100, 100, 100, 70, 70}), 0, 0, 100);
  TEST(s, ());
  TEST(s->m_kind == SlowdownKind::SpeedLimit, ());
  TEST_ALMOST_EQUAL_ABS(s->m_distM, 400.0, 1e-6, ());
  TEST_EQUAL(s->m_speedLimit.GetSpeed(), 70, ());
}

UNIT_TEST(Slowdown_TooFarOrTooSmall)
{
  // 1 km ahead is too early.
  TEST(!Find(MakeRoute({100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 70}), 0, 0, 100), ());
  // 100 -> 90 is no real slowdown.
  TEST(!Find(MakeRoute({100, 90, 90}), 0, 0, 100), ());
  // Already slow enough for the new limit.
  TEST(!Find(MakeRoute({100, 70, 70}), 0, 0, 74), ());
  // Below 70 km/h on the speedometer nothing is announced.
  TEST(!Find(MakeRoute({100, 30, 30}), 0, 0, 60), ());
}

UNIT_TEST(Slowdown_GpsSpeedBelowSpeedometer)
{
  // 90 -> 70 driven at 88 km/h GPS speed.
  auto const s = Find(MakeRoute({90, 90, 70}), 0, 0, 88);
  TEST(s, ());
  TEST_EQUAL(s->m_speedLimit.GetSpeed(), 70, ());
}

UNIT_TEST(Slowdown_TownAfterUnknownLimit)
{
  auto const s = Find(MakeRoute({0, 0, 50, 50}), 0, 50, 90);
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

UNIT_TEST(Slowdown_NearestSignWins)
{
  auto const route = MakeRoute({100, 100, 100, 100, 100, 70});
  std::vector<SignOnRoute> const signs = {{.m_distFromBeginM = 50, .m_point = {}, .m_stop = true},
                                          {.m_distFromBeginM = 300, .m_point = {}, .m_stop = false}};
  // The stop sign 50 m behind is passed, the give way sign 300 m ahead is nearer than the 70 limit.
  auto const s = Find(route, 0, 0, 100, signs);
  TEST(s, ());
  TEST(s->m_kind == SlowdownKind::Stop, ());
  auto const s2 = Find(route, 1, 100, 100, signs);
  TEST(s2, ());
  TEST(s2->m_kind == SlowdownKind::GiveWay, ());
  TEST_ALMOST_EQUAL_ABS(s2->m_distM, 200.0, 1e-6, ());
}

UNIT_TEST(StopSigns_OnlyBeforeJunction)
{
  // Road 1 for 300 m, then road 2.
  auto const route = MakeRoute({0, 0, 0, 0, 0}, SIZE_MAX, {1, 1, 1, 2, 2});
  auto const & poly = route.m_poly;
  auto const at = [&poly](double m)
  {
    auto const a = poly.GetPoint(0);
    auto const b = poly.GetPoint(1);
    return a + (b - a) * (m / kSegmentM);
  };
  // 20 m before the junction at 300 m: applies. 120 m before it and 20 m after it: other direction or no junction.
  StopSigns const signs({{at(280), true}, {at(180), false}, {at(320), false}});
  auto const found = signs.FindOnRoute(poly, route.m_segments);
  TEST_EQUAL(found.size(), 1, ());
  TEST(found[0].m_stop, ());
  TEST_ALMOST_EQUAL_ABS(found[0].m_distFromBeginM, 280.0, 0.5, ());
}
}  // namespace slowdown_warning_tests
