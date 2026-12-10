#pragma once

#include "routing_common/vehicle_model.hpp"

#include <array>
#include <cstdint>
#include <string>

namespace routing
{
/// Maps&Fly: road classes for which the own driving times are learned.
enum class DriveClass : uint8_t
{
  Unknown,
  Motorway,
  Rural,
  Urban,
  Curvy,
  Count
};

DriveClass GetDriveClass(HighwayType type, bool inCity, bool curvy);
std::string DebugPrint(DriveClass c);

/// Maps&Fly: driven and planned seconds per road class, kept locally in the settings.
/// The planned seconds are those of the plain road speeds, without a learned factor.
struct DriveTimeStats
{
  static size_t constexpr kCount = static_cast<size_t>(DriveClass::Count);
  /// Planned time that counts as driven at the planned speed until real drives outweigh it.
  static double constexpr kPriorS = 600.0;
  static double constexpr kMinFactor = 0.6;
  static double constexpr kMaxFactor = 1.6;

  std::array<double, kCount> m_realS{};
  std::array<double, kCount> m_plannedS{};

  void Add(DriveClass c, double realS, double plannedS);
  /// Driven time / planned time, 1 without drives.
  double GetFactor(DriveClass c) const;
  std::array<double, kCount> GetFactors() const;

  std::string Serialize() const;
  static DriveTimeStats Deserialize(std::string const & s);

  static DriveTimeStats LoadFromSettings();
  void SaveToSettings() const;
  static void ResetSettings();
};

/// Maps&Fly: collects the driven time of a followed car route per road class.
class DriveRecorder
{
public:
  /// Long stops (breaks) are not driving time.
  static double constexpr kMaxStopS = 120.0;
  /// Fixes further apart are a lost signal.
  static double constexpr kMaxFixGapS = 10.0;
  static double constexpr kSaveEveryS = 60.0;

  void Reset();
  /// @param plannedFromStartS planned seconds from the route start to the current position.
  /// @param appliedFactor learned factor the route was planned with for |c|.
  void OnPosition(double timestampS, double plannedFromStartS, DriveClass c, double appliedFactor);
  /// Writes the collected time to the settings.
  void Flush();

private:
  DriveTimeStats m_added;
  double m_lastTimeS = -1.0;
  double m_lastPlannedS = 0.0;
  DriveClass m_lastClass = DriveClass::Unknown;
  double m_stopS = 0.0;
  double m_unsavedS = 0.0;
};
}  // namespace routing
