#include "testing/testing.hpp"

#include "routing/steady_auto_zoom.hpp"

#include "platform/measurement_utils.hpp"

namespace steady_auto_zoom_tests
{
using namespace routing;
using measurement_utils::KmphToMps;
using measurement_utils::Units;

UNIT_TEST(AutoZoomStage_ByLimit)
{
  TEST(GetAutoZoomStage(AutoZoomStage::Rural, SpeedInUnits(50, Units::Metric), KmphToMps(80)) == AutoZoomStage::Town,
       ());
  TEST(GetAutoZoomStage(AutoZoomStage::Town, SpeedInUnits(70, Units::Metric), KmphToMps(30)) == AutoZoomStage::Rural,
       ());
  TEST(GetAutoZoomStage(AutoZoomStage::Rural, SpeedInUnits(130, Units::Metric), 0) == AutoZoomStage::Motorway, ());
  TEST(GetAutoZoomStage(AutoZoomStage::Rural, SpeedInUnits(kNoneMaxSpeed, Units::Metric), 0) == AutoZoomStage::Motorway,
       ());
}

UNIT_TEST(AutoZoomStage_BySpeedWithHysteresis)
{
  SpeedInUnits const unknown;
  // 55 km/h keeps both the town and the rural stage.
  TEST(GetAutoZoomStage(AutoZoomStage::Town, unknown, KmphToMps(55)) == AutoZoomStage::Town, ());
  TEST(GetAutoZoomStage(AutoZoomStage::Rural, unknown, KmphToMps(55)) == AutoZoomStage::Rural, ());
  TEST(GetAutoZoomStage(AutoZoomStage::Town, unknown, KmphToMps(70)) == AutoZoomStage::Rural, ());
  TEST(GetAutoZoomStage(AutoZoomStage::Motorway, unknown, KmphToMps(95)) == AutoZoomStage::Motorway, ());
  TEST(GetAutoZoomStage(AutoZoomStage::Motorway, unknown, KmphToMps(80)) == AutoZoomStage::Rural, ());
}

UNIT_TEST(AutoZoomSpeed_TurnZoomsIn)
{
  double const fast = KmphToMps(100);
  double const town = KmphToMps(40);
  // The motorway zoom does not follow the speed.
  TEST_ALMOST_EQUAL_ABS(GetAutoZoomSpeedMps(AutoZoomStage::Motorway, -1, fast),
                        GetAutoZoomSpeedMps(AutoZoomStage::Motorway, -1, KmphToMps(120)), 1e-9, ());
  // 12 s at 100 km/h are 333 m.
  TEST_ALMOST_EQUAL_ABS(GetAutoZoomSpeedMps(AutoZoomStage::Motorway, 300, fast), town, 1e-9, ());
  TEST_GREATER(GetAutoZoomSpeedMps(AutoZoomStage::Motorway, 400, fast), town, ());
  // Slowly at least 250 m before the turn.
  TEST_ALMOST_EQUAL_ABS(GetAutoZoomSpeedMps(AutoZoomStage::Rural, 240, KmphToMps(30)), town, 1e-9, ());
}
}  // namespace steady_auto_zoom_tests
