#include "flight/igc_reader.hpp"

#include "IGC/IGCExtensions.hpp"
#include "IGC/IGCFix.hpp"
#include "IGC/IGCParser.hpp"
#include "time/BrokenDateTime.hpp"

#include <chrono>
#include <string>

namespace flight
{
namespace
{
double constexpr kSecondsPerDay = 24 * 3600;

double ToTimestamp(BrokenDate const & date, BrokenTime const & time)
{
  auto const tp = BrokenDateTime(date, time).ToTimePoint();
  return std::chrono::duration<double>(tp.time_since_epoch()).count();
}
}  // namespace

std::vector<FlightFix> ReadIgc(std::string_view content)
{
  std::vector<FlightFix> fixes;
  BrokenDate date = BrokenDate::Invalid();
  IGCExtensions extensions;
  extensions.clear();
  double dayOffset = 0.0;

  std::string line;
  while (!content.empty())
  {
    auto const end = content.find('\n');
    line.assign(content.substr(0, end));
    content.remove_prefix(end == std::string_view::npos ? content.size() : end + 1);
    if (!line.empty() && line.back() == '\r')
      line.pop_back();

    if (line.starts_with("HFDTE"))
    {
      IGCParseDateRecord(line.c_str(), date);
      continue;
    }
    if (line.starts_with('I'))
    {
      IGCParseExtensions(line.c_str(), extensions);
      continue;
    }

    IGCFix igc;
    if (!line.starts_with('B') || !date.IsPlausible() || !IGCParseFix(line.c_str(), extensions, igc) || !igc.gps_valid)
      continue;

    FlightFix fix;
    fix.m_timestamp = ToTimestamp(date, igc.time) + dayOffset;
    // B records only carry the time of day: the flight went past midnight.
    if (!fixes.empty() && fix.m_timestamp < fixes.back().m_timestamp - kSecondsPerDay / 2)
    {
      dayOffset += kSecondsPerDay;
      fix.m_timestamp += kSecondsPerDay;
    }
    if (!fixes.empty() && fix.m_timestamp <= fixes.back().m_timestamp)
      continue;

    fix.m_lat = igc.location.latitude.Degrees();
    fix.m_lon = igc.location.longitude.Degrees();
    if (igc.gps_ellipsoid_altitude != 0)
      fix.m_altitudeMsl = igc.gps_altitude;
    else if (igc.pressure_altitude != 0)
      fix.m_altitudeMsl = igc.pressure_altitude;
    fixes.push_back(fix);
  }
  return fixes;
}
}  // namespace flight
