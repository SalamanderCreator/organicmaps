#include "routing/slowdown_warning.hpp"

#include "routing/turns.hpp"

#include "platform/measurement_utils.hpp"

namespace routing
{
namespace
{
double constexpr kMinSlowdownSpeedKmph = 70.0;
double constexpr kMinSlowdownKmph = 20.0;
double constexpr kRoundaboutKmph = 30.0;
// Rolling out in gear without braking.
double constexpr kRollOutDecelerationMps2 = 0.5;
double constexpr kReactionSec = 3.0;

double AnnounceDistanceM(double speedMps, double targetKmph)
{
  double const targetMps = measurement_utils::KmphToMps(targetKmph);
  return (speedMps * speedMps - targetMps * targetMps) / (2 * kRollOutDecelerationMps2) + speedMps * kReactionSec;
}
}  // namespace

std::optional<Slowdown> FindSlowdownToAnnounce(std::vector<RouteSegment> const & segments, size_t currentIdx,
                                               double currentDistFromBeginM, double speedMps, time_t now)
{
  double const speedKmph = measurement_utils::MpsToKmph(speedMps);
  if (speedKmph < kMinSlowdownSpeedKmph || currentIdx >= segments.size())
    return {};

  double const maxLookAheadM = AnnounceDistanceM(speedMps, 0.0);
  double prevLimitKmph = -1.0;
  if (auto const limit = segments[currentIdx].GetSpeedLimit(now); limit.IsNumeric())
    prevLimitKmph = limit.GetSpeedKmPH();

  for (size_t i = currentIdx; i < segments.size(); ++i)
  {
    // A new limit starts at the beginning of the segment.
    double const startDistM = (i == 0 ? 0.0 : segments[i - 1].GetDistFromBeginningMeters()) - currentDistFromBeginM;
    if (startDistM > maxLookAheadM)
      break;

    if (i > currentIdx)
    {
      if (auto const limit = segments[i].GetSpeedLimit(now); limit.IsNumeric())
      {
        double const limitKmph = limit.GetSpeedKmPH();
        bool const drop = prevLimitKmph < 0 || limitKmph < prevLimitKmph;
        prevLimitKmph = limitKmph;
        if (drop && limitKmph <= speedKmph - kMinSlowdownKmph && startDistM <= AnnounceDistanceM(speedMps, limitKmph))
          return Slowdown{.m_segmentIdx = i, .m_distM = startDistM, .m_speedLimit = limit};
      }
    }

    // The turn is at the end of the segment.
    if (segments[i].GetTurn().m_turn == turns::CarDirection::EnterRoundAbout)
    {
      double const endDistM = segments[i].GetDistFromBeginningMeters() - currentDistFromBeginM;
      if (endDistM > 0 && endDistM <= AnnounceDistanceM(speedMps, kRoundaboutKmph))
        return Slowdown{.m_segmentIdx = i, .m_distM = endDistM, .m_roundabout = true};
    }
  }
  return {};
}
}  // namespace routing
