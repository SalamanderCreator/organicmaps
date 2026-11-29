#include "testing/testing.hpp"

#include "routing/slowdown_warning.hpp"

#include "platform/measurement_utils.hpp"

#include <vector>

namespace slowdown_warning_tests
{
using namespace routing;

// Segments of 100 m; limitsKmph[i] == 0 means no limit is known.
std::vector<RouteSegment> MakeRoute(std::vector<MaxspeedType> const & limitsKmph, size_t roundaboutIdx = SIZE_MAX)
{
  std::vector<RouteSegment> segments;
  for (size_t i = 0; i < limitsKmph.size(); ++i)
  {
    turns::TurnItem turn;
    if (i == roundaboutIdx)
      turn.m_turn = turns::CarDirection::EnterRoundAbout;
    RouteSegment s(Segment(0, 0, 0, true), turn, {}, {});
    s.SetDistancesAndTime(100.0 * (i + 1), 0, 0);
    if (limitsKmph[i] != 0)
      s.SetSpeedLimit(Maxspeed(measurement_utils::Units::Metric, limitsKmph[i], kInvalidSpeed));
    segments.push_back(std::move(s));
  }
  return segments;
}

time_t constexpr kNow = 1700000000;

double Mps(double kmph)
{
  return measurement_utils::KmphToMps(kmph);
}

UNIT_TEST(Slowdown_SpeedLimitDrop)
{
  // 100 -> 70 starts 400 m ahead, rolling out takes about 470 m.
  auto const route = MakeRoute({100, 100, 100, 100, 70, 70});
  auto const s = FindSlowdownToAnnounce(route, 0, 0, Mps(100), kNow);
  TEST(s, ());
  TEST(!s->m_roundabout, ());
  TEST_EQUAL(s->m_segmentIdx, 4, ());
  TEST_ALMOST_EQUAL_ABS(s->m_distM, 400.0, 1e-6, ());
  TEST_EQUAL(s->m_speedLimit.GetSpeed(), 70, ());
}

UNIT_TEST(Slowdown_TooFarOrTooSmall)
{
  // 1 km ahead is too early.
  auto const far = MakeRoute({100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 70});
  TEST(!FindSlowdownToAnnounce(far, 0, 0, Mps(100), kNow), ());
  // 100 -> 90 is no real slowdown.
  TEST(!FindSlowdownToAnnounce(MakeRoute({100, 90, 90}), 0, 0, Mps(100), kNow), ());
  // Already slow enough for the new limit.
  TEST(!FindSlowdownToAnnounce(MakeRoute({100, 70, 70}), 0, 0, Mps(80), kNow), ());
  // Below 70 km/h nothing is announced.
  TEST(!FindSlowdownToAnnounce(MakeRoute({100, 30, 30}), 0, 0, Mps(65), kNow), ());
}

UNIT_TEST(Slowdown_TownAfterUnknownLimit)
{
  auto const s = FindSlowdownToAnnounce(MakeRoute({0, 0, 50, 50}), 0, 50, Mps(90), kNow);
  TEST(s, ());
  TEST_EQUAL(s->m_segmentIdx, 2, ());
  TEST_ALMOST_EQUAL_ABS(s->m_distM, 150.0, 1e-6, ());
}

UNIT_TEST(Slowdown_SameLimitIsNotRepeated)
{
  // After passing the start of the 50 zone the next 50 segments are no new slowdown.
  TEST(!FindSlowdownToAnnounce(MakeRoute({100, 50, 50, 50}), 1, 150, Mps(90), kNow), ());
}

UNIT_TEST(Slowdown_Roundabout)
{
  // The roundabout is at the end of segment 3, 400 m ahead.
  auto const s = FindSlowdownToAnnounce(MakeRoute({0, 0, 0, 0, 0}, 3), 0, 0, Mps(90), kNow);
  TEST(s, ());
  TEST(s->m_roundabout, ());
  TEST_EQUAL(s->m_segmentIdx, 3, ());
  TEST_ALMOST_EQUAL_ABS(s->m_distM, 400.0, 1e-6, ());
}
}  // namespace slowdown_warning_tests
