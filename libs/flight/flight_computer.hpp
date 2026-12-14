#pragma once

#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace flight
{
// One position of the phone (or of a replayed IGC file) as XCSoar gets it.
struct FlightFix
{
  double m_timestamp = 0.0;  // seconds since 1970, UTC
  double m_lat = 0.0;
  double m_lon = 0.0;
  std::optional<double> m_altitudeMsl;  // metres above mean sea level (geoid), never snapped to terrain
  double m_horizontalAccuracy = -1.0;   // metres, negative if unknown
  double m_speed = -1.0;                // ground speed in m/s, negative if unknown
  double m_bearing = -1.0;              // track in degrees from true north, negative if unknown
};

// What XCSoar computed from the fixes so far. Values are only meaningful while their flag is set.
struct FlightState
{
  bool m_hasFix = false;
  double m_timestamp = 0.0;
  double m_lat = 0.0;
  double m_lon = 0.0;
  double m_horizontalAccuracy = -1.0;

  bool m_hasAltitude = false;
  double m_altitudeMsl = 0.0;

  bool m_hasGroundSpeed = false;
  double m_groundSpeed = 0.0;  // m/s
  double m_track = 0.0;        // degrees

  bool m_hasVario = false;
  double m_vario = 0.0;         // GPS vario, m/s
  double m_averageClimb = 0.0;  // 30 s average, m/s

  bool m_hasGlideRatio = false;
  double m_glideRatio = 0.0;

  bool m_hasWind = false;
  double m_windSpeed = 0.0;      // m/s
  double m_windDirection = 0.0;  // degrees the wind blows from

  bool m_circling = false;      // XCSoar circling mode, needed for the wind
  double m_turnRate = 0.0;      // smoothed turn rate, degrees per second
  double m_circlingTime = 0.0;  // seconds spent circling in this flight
  unsigned m_circles = 0;       // full circles flown in this flight

  bool m_flying = false;
  bool m_onGround = false;
  double m_flightTime = 0.0;    // seconds since takeoff, or the last flight's duration after landing
  double m_takeoffTime = -1.0;  // seconds since 1970 of the last takeoff, negative if none
  double m_landingTime = -1.0;  // seconds since 1970 of the last landing, negative if none
  double m_takeoffAltitude = 0.0;

  unsigned m_fixCount = 0;
};

// XCSoar's glide computer (flight detection, GPS vario, climb average, glide ratio, circling wind) fed with
// positions. OnFix() and Reset() must be called from one thread; GetState() may be called from any thread.
class FlightComputer
{
public:
  FlightComputer();
  ~FlightComputer();

  void OnFix(FlightFix const & fix);
  // Forgets the flight, e.g. before an IGC replay so it starts on the ground.
  void Reset();

  FlightState GetState() const;

private:
  struct Impl;
  std::unique_ptr<Impl> m_impl;

  mutable std::mutex m_stateMutex;
  FlightState m_state;
};

// German lines for the developer view of the flight computer.
std::vector<std::string> FormatFlightState(FlightState const & state);
}  // namespace flight
