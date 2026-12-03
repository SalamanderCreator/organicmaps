#pragma once

#include "routing/route.hpp"
#include "routing/router.hpp"
#include "routing/track_router.hpp"
#include "routing/vehicle_mask.hpp"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace routing
{
/// Maps&Fly: a route that follows a track between two of its checkpoints, the track entry and exit, and uses the
/// roads elsewhere. The exit checkpoint must be the last track point and the entry checkpoint its first point, or the
/// current position on the track after the entry was passed. Once the exit was passed, or if the checkpoints do not
/// match, the road router builds the whole route.
class TrackSectionRouter : public IRouter
{
public:
  /// @param track the track in travel order, without stops, at least two points.
  /// @param entryIdx the index of the entry checkpoint.
  TrackSectionRouter(std::unique_ptr<IRouter> && roadRouter, VehicleType vehicleType,
                     std::shared_ptr<TrackFollowingData const> track, size_t entryIdx);

  // IRouter overrides:
  std::string GetName() const override { return "track-section-router"; }
  void ClearState() override;
  bool IsTrafficSensitive() const override { return m_roadRouter->IsTrafficSensitive(); }
  void SetGuides(GuidesTracks && guides) override { m_roadRouter->SetGuides(std::move(guides)); }
  RouterResultCode CalculateRoute(Checkpoints const & checkpoints, m2::PointD const & startDirection,
                                  bool adjustToPrevRoute, bool needAlternatives, RouterDelegate const & delegate,
                                  RoutesResult & result) override;
  bool FindClosestProjectionToRoad(m2::PointD const & point, m2::PointD const & direction, double radius,
                                   EdgeProj & proj) override
  {
    return m_roadRouter->FindClosestProjectionToRoad(point, direction, radius, proj);
  }

  /// @return whether the checkpoints still have the track leg ahead.
  static bool HasTrackLeg(TrackFollowingData const & track, size_t entryIdx, Checkpoints const & checkpoints);

  /// Joins routes whose finishes are the starts of the next ones into one route. The finish of every route
  /// but the last one becomes an intermediate stop. The first |passedCount| subroutes are empty ones of passed
  /// checkpoints.
  static void JoinRoutes(std::vector<RouteBase> const & parts, Checkpoints const & checkpoints, Route & route);

private:
  /// The track from the closest point to |position| on, not before the closest point of the last calculation.
  std::shared_ptr<TrackFollowingData const> GetRemainder(m2::PointD const & position);

  std::unique_ptr<IRouter> const m_roadRouter;
  VehicleType const m_vehicleType;
  std::shared_ptr<TrackFollowingData const> const m_track;
  size_t const m_entryIdx;
  // The track section the remainder started at last, so a round trip does not jump to its end.
  size_t m_minRemainderIdx = 0;
};
}  // namespace routing
