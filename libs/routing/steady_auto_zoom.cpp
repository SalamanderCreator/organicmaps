#include "routing/steady_auto_zoom.hpp"

#include "platform/measurement_utils.hpp"

#include <algorithm>

namespace routing
{
namespace
{
// The speeds of the zoom table in drape_frontend/my_position_controller.cpp.
double constexpr kTownZoomKmph = 40.0;
double constexpr kRuralZoomKmph = 75.0;
double constexpr kMotorwayZoomKmph = 95.0;

// A turn is shown close up this long before it, but not later than kMinTurnZoomM.
double constexpr kTurnZoomSec = 12.0;
double constexpr kMinTurnZoomM = 250.0;
}  // namespace

AutoZoomStage GetAutoZoomStage(AutoZoomStage prev, SpeedInUnits const & speedLimit, double speedMps)
{
  if (speedLimit.IsNumeric())
  {
    auto const kmph = speedLimit.GetSpeedKmPH();
    if (kmph <= 50)
      return AutoZoomStage::Town;
    return kmph <= 100 ? AutoZoomStage::Rural : AutoZoomStage::Motorway;
  }
  if (speedLimit.GetSpeed() == kNoneMaxSpeed)
    return AutoZoomStage::Motorway;

  double const kmph = measurement_utils::MpsToKmph(std::max(speedMps, 0.0));
  switch (prev)
  {
  case AutoZoomStage::Town: return kmph > 65 ? AutoZoomStage::Rural : AutoZoomStage::Town;
  case AutoZoomStage::Rural:
    if (kmph < 40)
      return AutoZoomStage::Town;
    return kmph > 110 ? AutoZoomStage::Motorway : AutoZoomStage::Rural;
  case AutoZoomStage::Motorway: return kmph < 85 ? AutoZoomStage::Rural : AutoZoomStage::Motorway;
  }
  return prev;
}

double GetAutoZoomSpeedMps(AutoZoomStage stage, double distToTurnM, double speedMps)
{
  if (distToTurnM >= 0 && distToTurnM <= std::max(kMinTurnZoomM, speedMps * kTurnZoomSec))
    return measurement_utils::KmphToMps(kTownZoomKmph);

  switch (stage)
  {
  case AutoZoomStage::Town: return measurement_utils::KmphToMps(kTownZoomKmph);
  case AutoZoomStage::Rural: return measurement_utils::KmphToMps(kRuralZoomKmph);
  case AutoZoomStage::Motorway: return measurement_utils::KmphToMps(kMotorwayZoomKmph);
  }
  return speedMps;
}
}  // namespace routing
