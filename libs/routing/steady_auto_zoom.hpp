#pragma once

#include "routing_common/maxspeed_conversion.hpp"

namespace routing
{
/// Maps&Fly: the car navigation zooms in a few steady steps by road instead of following every change of speed,
/// and zooms in before a turn.
enum class AutoZoomStage
{
  Town,
  Rural,
  Motorway,
};

/// The stage by the speed limit, or with hysteresis by the speed where no limit is known.
AutoZoomStage GetAutoZoomStage(AutoZoomStage prev, SpeedInUnits const & speedLimit, double speedMps);

/// The speed whose zoom the map shows: of the stage, or of a town before a turn closer than |distToTurnM|
/// (< 0 for no turn).
double GetAutoZoomSpeedMps(AutoZoomStage stage, double distToTurnM, double speedMps);
}  // namespace routing
