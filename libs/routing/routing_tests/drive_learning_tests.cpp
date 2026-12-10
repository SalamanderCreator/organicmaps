#include "testing/testing.hpp"

#include "routing/drive_learning.hpp"

namespace drive_learning_tests
{
using namespace routing;

UNIT_TEST(DriveLearning_Class)
{
  TEST_EQUAL(GetDriveClass(HighwayType::HighwayMotorway, true, true), DriveClass::Motorway, ());
  TEST_EQUAL(GetDriveClass(HighwayType::HighwayTrunkLink, false, false), DriveClass::Motorway, ());
  TEST_EQUAL(GetDriveClass(HighwayType::HighwaySecondary, true, true), DriveClass::Curvy, ());
  TEST_EQUAL(GetDriveClass(HighwayType::HighwaySecondary, true, false), DriveClass::Urban, ());
  TEST_EQUAL(GetDriveClass(HighwayType::HighwayTertiary, false, false), DriveClass::Rural, ());
}

UNIT_TEST(DriveLearning_FactorAndSerialization)
{
  DriveTimeStats stats;
  TEST_EQUAL(stats.GetFactor(DriveClass::Rural), 1.0, ());
  stats.Add(DriveClass::Rural, 3000, 2400);
  TEST_ALMOST_EQUAL_ABS(stats.GetFactor(DriveClass::Rural), 3600.0 / 3000.0, 1e-9, ());
  stats.Add(DriveClass::Urban, 100000, 1000);
  TEST_EQUAL(stats.GetFactor(DriveClass::Urban), DriveTimeStats::kMaxFactor, ());

  auto const restored = DriveTimeStats::Deserialize(stats.Serialize());
  TEST_EQUAL(restored.m_realS, stats.m_realS, ());
  TEST_EQUAL(restored.m_plannedS, stats.m_plannedS, ());
  TEST_EQUAL(DriveTimeStats::Deserialize("garbage").m_realS[1], 0.0, ());
}

UNIT_TEST(DriveLearning_RecorderStopsAndBreaks)
{
  DriveTimeStats::ResetSettings();
  DriveRecorder rec;
  double t = 0, planned = 0;
  // 100 s driving, planned 80 s.
  for (int i = 0; i <= 100; ++i, ++t, planned += 0.8)
    rec.OnPosition(t, planned, DriveClass::Rural, 1.0);
  // Traffic light: 30 s standing counts.
  for (int i = 0; i < 30; ++i, ++t)
    rec.OnPosition(t, planned, DriveClass::Rural, 1.0);
  // Drive 10 s, planned 8 s.
  for (int i = 0; i < 10; ++i, ++t, planned += 0.8)
    rec.OnPosition(t, planned, DriveClass::Rural, 1.0);
  // Break: 10 min standing does not count.
  for (int i = 0; i < 600; ++i, ++t)
    rec.OnPosition(t, planned, DriveClass::Rural, 1.0);
  // Drive on with a learned factor of 2: planned time is halved back.
  for (int i = 0; i < 10; ++i, ++t, planned += 1.6)
    rec.OnPosition(t, planned, DriveClass::Rural, 2.0);
  rec.Flush();

  auto const stats = DriveTimeStats::LoadFromSettings();
  auto const r = static_cast<size_t>(DriveClass::Rural);
  // 100 s + 30 s light + 10 s + 10 s; the 600 s break is dropped.
  TEST_ALMOST_EQUAL_ABS(stats.m_realS[r], 150.0, 1.5, ());
  TEST_ALMOST_EQUAL_ABS(stats.m_plannedS[r], 80.0 + 8.0 + 8.0, 3.0, ());
  DriveTimeStats::ResetSettings();
}
}  // namespace drive_learning_tests
