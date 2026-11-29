package app.organicmaps.sdk.bookmarks.data;

public enum RoadWarningMarkType
{
  // The order must match the native RoadWarningMarkType enum (libs/map/routing_mark.hpp).
  TOLL,
  FERRY,
  DIRTY,
  STEPS,
  GATE,
  LIFT_GATE,
  // Maps&Fly: a clearance lower than the vehicle.
  LOW_CLEARANCE,
  UNKNOWN
}
