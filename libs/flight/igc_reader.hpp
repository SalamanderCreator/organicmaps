#pragma once

#include "flight/flight_computer.hpp"

#include <string_view>
#include <vector>

namespace flight
{
// The valid B records of an IGC file as fixes, in time order. The GPS altitude (above the WGS84 ellipsoid
// in IGC files) is turned into MSL with XCSoar's EGM96 table; the pressure altitude is used only for
// fixes without one. Empty if the file has no date.
std::vector<FlightFix> ReadIgc(std::string_view content);
}  // namespace flight
