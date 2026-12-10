#include "routing/drive_learning.hpp"

#include "platform/settings.hpp"

#include "base/string_utils.hpp"

#include <algorithm>
#include <sstream>

namespace routing
{
namespace
{
std::string_view constexpr kStatsKey = "DriveLearnStats";
}  // namespace

DriveClass GetDriveClass(HighwayType type, bool inCity, bool curvy)
{
  switch (type)
  {
  case HighwayType::HighwayMotorway:
  case HighwayType::HighwayMotorwayLink:
  case HighwayType::HighwayTrunk:
  case HighwayType::HighwayTrunkLink: return DriveClass::Motorway;
  default: break;
  }
  if (curvy)
    return DriveClass::Curvy;
  return inCity ? DriveClass::Urban : DriveClass::Rural;
}

std::string DebugPrint(DriveClass c)
{
  switch (c)
  {
  case DriveClass::Unknown: return "Unknown";
  case DriveClass::Motorway: return "Motorway";
  case DriveClass::Rural: return "Rural";
  case DriveClass::Urban: return "Urban";
  case DriveClass::Curvy: return "Curvy";
  case DriveClass::Count: break;
  }
  return "Count";
}

// DriveTimeStats ----------------------------------------------------------------------------------
void DriveTimeStats::Add(DriveClass c, double realS, double plannedS)
{
  auto const i = static_cast<size_t>(c);
  ASSERT_LESS(i, kCount, ());
  m_realS[i] += realS;
  m_plannedS[i] += plannedS;
}

double DriveTimeStats::GetFactor(DriveClass c) const
{
  auto const i = static_cast<size_t>(c);
  if (c == DriveClass::Unknown || i >= kCount)
    return 1.0;
  return std::clamp((m_realS[i] + kPriorS) / (m_plannedS[i] + kPriorS), kMinFactor, kMaxFactor);
}

std::array<double, DriveTimeStats::kCount> DriveTimeStats::GetFactors() const
{
  std::array<double, kCount> factors;
  for (size_t i = 0; i < kCount; ++i)
    factors[i] = GetFactor(static_cast<DriveClass>(i));
  return factors;
}

std::string DriveTimeStats::Serialize() const
{
  std::ostringstream out;
  for (size_t i = 0; i < kCount; ++i)
    out << (i == 0 ? "" : " ") << static_cast<int64_t>(m_realS[i]) << ' ' << static_cast<int64_t>(m_plannedS[i]);
  return out.str();
}

// static
DriveTimeStats DriveTimeStats::Deserialize(std::string const & s)
{
  DriveTimeStats stats;
  std::istringstream in(s);
  for (size_t i = 0; i < kCount; ++i)
  {
    double real = 0, planned = 0;
    if (!(in >> real >> planned))
      return {};
    stats.m_realS[i] = std::max(0.0, real);
    stats.m_plannedS[i] = std::max(0.0, planned);
  }
  return stats;
}

// static
DriveTimeStats DriveTimeStats::LoadFromSettings()
{
  std::string s;
  if (!settings::Get(kStatsKey, s))
    return {};
  return Deserialize(s);
}

void DriveTimeStats::SaveToSettings() const
{
  settings::Set(kStatsKey, Serialize());
}

// static
void DriveTimeStats::ResetSettings()
{
  settings::Delete(kStatsKey);
}

// DriveRecorder -----------------------------------------------------------------------------------
void DriveRecorder::Reset()
{
  m_lastTimeS = -1.0;
  m_stopS = 0.0;
  m_lastClass = DriveClass::Unknown;
}

void DriveRecorder::OnPosition(double timestampS, double plannedFromStartS, DriveClass c, double appliedFactor)
{
  double const dt = timestampS - m_lastTimeS;
  double const dPlanned = plannedFromStartS - m_lastPlannedS;
  bool const known = m_lastTimeS >= 0 && dt > 0 && dPlanned >= 0 && m_lastClass == c && c != DriveClass::Unknown;
  m_lastTimeS = timestampS;
  m_lastPlannedS = plannedFromStartS;
  m_lastClass = c;
  if (!known)
  {
    m_stopS = 0.0;
    return;
  }

  // Standing (traffic lights, jams) counts, a break does not. Standing phones may send fixes rarely.
  if (dPlanned < 0.2 * dt)
  {
    m_stopS += dt;
    return;
  }
  if (dt > kMaxFixGapS || dPlanned > 4 * kMaxFixGapS)
  {
    m_stopS = 0.0;
    return;
  }
  double const stopS = m_stopS <= kMaxStopS ? m_stopS : 0.0;
  m_stopS = 0.0;

  // The route was planned with the learned factor: count the plain planned time.
  m_added.Add(c, dt + stopS, dPlanned / (appliedFactor > 0 ? appliedFactor : 1.0));
  m_unsavedS += dt + stopS;
  if (m_unsavedS >= kSaveEveryS)
    Flush();
}

void DriveRecorder::Flush()
{
  if (m_unsavedS <= 0)
    return;
  auto stats = DriveTimeStats::LoadFromSettings();
  for (size_t i = 0; i < DriveTimeStats::kCount; ++i)
    stats.Add(static_cast<DriveClass>(i), m_added.m_realS[i], m_added.m_plannedS[i]);
  stats.SaveToSettings();
  m_added = {};
  m_unsavedS = 0.0;
}
}  // namespace routing
