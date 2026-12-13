// XCSoar functions that its UI, logger and terrain loader normally provide. The flight core calls them;
// Maps&Fly reads the computed state instead, until the packages named below fill them in.

#include "Computer/ConditionMonitor/ConditionMonitors.hpp"
#include "Input/InputQueue.hpp"
#include "Logger/Logger.hpp"
#include "Message.hpp"
#include "Terrain/RasterMap.hpp"

// Glide computer events (takeoff, landing, airspace...) for XCSoar's input event scripts: E5/E6.
bool InputEvents::processGlideComputer(unsigned)
{
  return false;
}

// Status messages shown by XCSoar's UI: E5/E6.
void Message::AddMessage(char const *, char const *) noexcept {}

// IGC logger: E7.
void Logger::LogStartEvent(NMEAInfo const &) {}
void Logger::LogFinishEvent(NMEAInfo const &) {}
void Logger::LogPoint(NMEAInfo const &) {}

// Terrain from the Organic Maps .twm files: E3. XCSoar only asks a RasterMap once a terrain is set, and
// Maps&Fly sets none before E3.
TerrainHeight RasterMap::GetHeight(GeoPoint const &) const noexcept
{
  return TerrainHeight::Invalid();
}

RasterMap::Intersection RasterMap::FirstIntersection(GeoPoint const &, int, GeoPoint const &, int, int, int,
                                                     int) const noexcept
{
  return Intersection::Invalid();
}

GeoPoint RasterMap::GroundIntersection(GeoPoint const &, int, int, GeoPoint const &, int) const noexcept
{
  return GeoPoint::Invalid();
}
