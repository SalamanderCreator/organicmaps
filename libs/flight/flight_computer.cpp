#include "flight/flight_computer.hpp"

#include "flight/xcsoar_core.hpp"
#include "flight/xcsoar_internal.hpp"

#include "Computer/BasicComputer.hpp"
#include "Computer/GlideComputer.hpp"
#include "Computer/GlideComputerInterface.hpp"
#include "Computer/Settings.hpp"
#include "Engine/Airspace/Airspaces.hpp"
#include "Engine/Task/TaskBehaviour.hpp"
#include "Engine/Task/TaskManager.hpp"
#include "Engine/Waypoint/Waypoints.hpp"
#include "NMEA/Derived.hpp"
#include "NMEA/MoreData.hpp"
#include "Task/ProtectedTaskManager.hpp"
#include "time/BrokenDateTime.hpp"

#include <chrono>
#include <cmath>
#include <optional>

#include <fmt/format.h>

namespace flight
{
namespace
{
// ProcessIdle() does the slower work (statistics, contest, trace); XCSoar runs it about every 0.5-1 s of
// GPS time, so every second fix at 1 Hz is enough.
unsigned constexpr kIdleEveryFixes = 2;

std::chrono::system_clock::time_point ToTimePoint(double timestamp)
{
  return std::chrono::system_clock::time_point(
      std::chrono::duration_cast<std::chrono::system_clock::duration>(std::chrono::duration<double>(timestamp)));
}

double ToSeconds(TimeStamp t)
{
  return t.ToDuration().count();
}
}  // namespace

// The objects XCSoar's CalculationThread works with, set up as XCSoar's test/src/RunAnalysis.cpp does it,
// without terrain (package E3) and without a task.
struct FlightComputer::Impl
{
  Impl()
  {
    m_settings.SetDefaults();
    if (auto const polar = MakeGlidePolar(kDefaultPolar))
      m_settings.polar.glide_polar_task = *polar;
    m_taskBehaviour.SetDefaults();

    m_taskManager.SetGlidePolar(m_settings.polar.glide_polar_task);
    m_taskManager.SetTaskEvents(m_taskEvents);
    m_taskEvents.SetComputer(m_glideComputer);

    m_glideComputer.ReadComputerSettings(m_settings);
    m_glideComputer.SetContestIncremental(false);
    m_glideComputer.Initialise();
  }

  void Reset()
  {
    m_glideComputer.ResetFlight(true /* full */);
    m_basicComputer = {};
    m_basic.Reset();
    m_last.Reset();
    m_lastGps.Reset();
    m_lastTimestamp = 0.0;
    m_dayStart = 0.0;
    m_fixCount = 0;
    m_lastCircleTrack.reset();
    m_circleTurn = 0.0;
    m_circles = 0;
  }

  void Process(FlightFix const & fix)
  {
    // A replay restarts in the past: start over instead of feeding XCSoar a jump back in time.
    if (fix.m_timestamp < m_lastTimestamp)
      Reset();
    m_lastTimestamp = fix.m_timestamp;

    // As XCSoar's Android sensor glue (Device/SmartDeviceSensors.cpp): time of day plus date.
    BrokenDateTime const dateTime(ToTimePoint(fix.m_timestamp));
    if (m_dayStart == 0.0 || fix.m_timestamp - m_dayStart >= 24 * 3600)
      m_dayStart = fix.m_timestamp - (dateTime.hour * 3600 + dateTime.minute * 60 + dateTime.second);
    // Seconds keep counting past midnight within one flight, as XCSoar expects of a continuous log.
    m_basic.time = TimeStamp{FloatDuration{fix.m_timestamp - m_dayStart}};

    // XCSoar's clock drives the expiry of values; the fix time keeps that right for replays at any speed.
    // It must stay small and positive: Validity keeps it as uint32 in 1/64 s (about 2 years), and ARM
    // saturates the conversion of epoch seconds, so every value looked unchanged (no circling wind).
    m_basic.clock = TimeStamp{FloatDuration{fix.m_timestamp - m_dayStart + 1.0}};
    m_basic.alive.Update(m_basic.clock);
    m_basic.time_available.Update(m_basic.clock);
    m_basic.date_time_utc = dateTime;

    m_basic.gps.real = true;
    m_basic.gps.nonexpiring_internal_gps = true;
    m_basic.gps.fix_quality = FixQuality::GPS;
    m_basic.gps.fix_quality_available.Update(m_basic.clock);
    // XCSoar keeps Android's accuracy in metres in hdop, too.
    m_basic.gps.hdop = fix.m_horizontalAccuracy;

    m_basic.location = GeoPoint(Angle::Degrees(fix.m_lon), Angle::Degrees(fix.m_lat));
    m_basic.location_available.Update(m_basic.clock);

    if (fix.m_altitudeMsl)
    {
      m_basic.gps_altitude = *fix.m_altitudeMsl;
      m_basic.gps_altitude_available.Update(m_basic.clock);
    }
    else
    {
      m_basic.gps_altitude_available.Clear();
    }
    m_basic.gps_ellipsoid_altitude_available.Clear();

    // Without speed or bearing XCSoar derives them from the last two positions.
    if (fix.m_speed >= 0.0)
    {
      m_basic.ground_speed = fix.m_speed;
      m_basic.ground_speed_available.Update(m_basic.clock);
    }
    else
    {
      m_basic.ground_speed_available.Clear();
    }
    if (fix.m_bearing >= 0.0)
    {
      m_basic.track = Angle::Degrees(fix.m_bearing);
      m_basic.track_available.Update(m_basic.clock);
    }
    else
    {
      m_basic.track_available.Clear();
    }

    // XCSoar's MergeThread, then its CalculationThread.
    m_basicComputer.Fill(m_basic, m_settings);
    m_basicComputer.Compute(m_basic, m_last, m_lastGps, m_glideComputer.Calculated(), m_settings);
    m_last = m_basic;
    m_lastGps = m_basic;

    m_glideComputer.ReadBlackboard(m_basic);
    m_glideComputer.ProcessGPS();
    CountCircles();
    if (++m_fixCount % kIdleEveryFixes == 0)
      m_glideComputer.ProcessIdle();
  }

  // Full turns flown while XCSoar is in circling mode, shown to tell "no circling" from "no wind".
  void CountCircles()
  {
    CirclingInfo const & circling = m_glideComputer.Calculated();
    MoreData const & basic = m_glideComputer.Basic();
    if (!circling.circling || !basic.track_available)
    {
      m_lastCircleTrack.reset();
      return;
    }
    if (m_lastCircleTrack)
    {
      m_circleTurn += std::abs((basic.track - *m_lastCircleTrack).AsDelta().Degrees());
      m_circles = static_cast<unsigned>(m_circleTurn / 360.0);
    }
    m_lastCircleTrack = basic.track;
  }

  FlightState MakeState() const
  {
    MoreData const & basic = m_glideComputer.Basic();
    DerivedInfo const & calculated = m_glideComputer.Calculated();

    FlightState state;
    state.m_fixCount = m_fixCount;
    state.m_hasFix = basic.location_available;
    state.m_timestamp = m_lastTimestamp;
    state.m_lat = basic.location.latitude.Degrees();
    state.m_lon = basic.location.longitude.Degrees();
    state.m_horizontalAccuracy = basic.gps.hdop;

    state.m_hasAltitude = basic.gps_altitude_available;
    state.m_altitudeMsl = basic.gps_altitude;

    state.m_hasGroundSpeed = basic.ground_speed_available;
    state.m_groundSpeed = basic.ground_speed;
    state.m_track = basic.track.Degrees();

    state.m_hasVario = basic.gps_vario_available;
    state.m_vario = basic.gps_vario;
    state.m_averageClimb = calculated.average;

    state.m_hasGlideRatio = calculated.gr > 0 && calculated.gr < 999;
    state.m_glideRatio = calculated.gr;

    state.m_hasWind = calculated.wind_available;
    state.m_windSpeed = calculated.wind.norm;
    state.m_windDirection = calculated.wind.bearing.Degrees();

    state.m_circling = calculated.circling;
    state.m_turnRate = calculated.turn_rate_smoothed.Degrees();
    state.m_circlingTime = calculated.time_circling.count();
    state.m_circles = m_circles;

    FlyingState const & flight = calculated.flight;
    state.m_flying = flight.flying;
    state.m_onGround = flight.on_ground;
    state.m_flightTime = flight.flight_time.count();
    state.m_takeoffAltitude = flight.takeoff_altitude;
    if (flight.takeoff_time.IsDefined())
      state.m_takeoffTime = m_dayStart + ToSeconds(flight.takeoff_time);
    if (flight.landing_time.IsDefined())
      state.m_landingTime = m_dayStart + ToSeconds(flight.landing_time);
    return state;
  }

  ComputerSettings m_settings;
  TaskBehaviour m_taskBehaviour;
  Waypoints m_waypoints;
  Airspaces m_airspaces;
  TaskManager m_taskManager{m_taskBehaviour, m_waypoints};
  GlideComputerTaskEvents m_taskEvents;
  ProtectedTaskManager m_protectedTaskManager{m_taskManager, m_taskBehaviour};
  GlideComputer m_glideComputer{m_settings, m_waypoints, m_airspaces, m_protectedTaskManager, m_taskEvents};
  BasicComputer m_basicComputer;
  std::optional<Angle> m_lastCircleTrack;
  double m_circleTurn = 0.0;
  unsigned m_circles = 0;

  MoreData m_basic;
  MoreData m_last;
  MoreData m_lastGps;
  double m_lastTimestamp = 0.0;
  double m_dayStart = 0.0;
  unsigned m_fixCount = 0;
};

FlightComputer::FlightComputer() : m_impl(std::make_unique<Impl>())
{
  m_impl->Reset();
}

FlightComputer::~FlightComputer() = default;

void FlightComputer::OnFix(FlightFix const & fix)
{
  m_impl->Process(fix);
  auto state = m_impl->MakeState();
  std::lock_guard lock(m_stateMutex);
  m_state = std::move(state);
}

void FlightComputer::Reset()
{
  m_impl->Reset();
  std::lock_guard lock(m_stateMutex);
  m_state = {};
}

FlightState FlightComputer::GetState() const
{
  std::lock_guard lock(m_stateMutex);
  return m_state;
}

std::vector<std::string> FormatFlightState(FlightState const & state)
{
  std::vector<std::string> lines;
  if (!state.m_hasFix)
  {
    lines.emplace_back("Noch keine Position");
    return lines;
  }

  auto const clock = [](double timestamp)
  {
    BrokenDateTime const t(ToTimePoint(timestamp));
    return fmt::format("{:02}:{:02}:{:02} UTC", t.hour, t.minute, t.second);
  };

  lines.push_back(fmt::format(
      "Fix {} um {}, Genauigkeit {}", state.m_fixCount, clock(state.m_timestamp),
      state.m_horizontalAccuracy >= 0 ? fmt::format("{:.0f} m", state.m_horizontalAccuracy) : std::string("?")));
  lines.push_back(state.m_hasAltitude ? fmt::format("Höhe {:.0f} m MSL", state.m_altitudeMsl)
                                      : std::string("Höhe: keine"));
  lines.push_back(state.m_hasGroundSpeed
                      ? fmt::format("Grund {:.1f} km/h, Kurs {:.0f}°", state.m_groundSpeed * 3.6, state.m_track)
                      : std::string("Grundgeschwindigkeit: keine"));
  lines.push_back(state.m_hasVario ? fmt::format("GPS-Vario {:+.1f} m/s, Mittel 30 s {:+.1f} m/s", state.m_vario,
                                                 state.m_averageClimb)
                                   : std::string("GPS-Vario: noch keiner"));
  lines.push_back(state.m_hasGlideRatio ? fmt::format("Gleitzahl {:.1f}", state.m_glideRatio)
                                        : std::string("Gleitzahl: -"));
  lines.push_back(state.m_hasWind
                      ? fmt::format("Wind {:.0f} km/h aus {:.0f}°", state.m_windSpeed * 3.6, state.m_windDirection)
                      : std::string("Wind: noch keiner (kommt beim Kreisen)"));
  // The momentary rate swings with wind and replay speed; the average over the circles is the steady figure.
  double const averageTurnRate = state.m_circlingTime > 0 ? state.m_circles * 360.0 / state.m_circlingTime : 0.0;
  lines.push_back(fmt::format("Kreisen: {}, {} Kreise in {:.0f} s (Ø {:.0f}°/s, jetzt {:.0f}°/s)",
                              state.m_circling ? "ja" : "nein", state.m_circles, state.m_circlingTime,
                              averageTurnRate, std::abs(state.m_turnRate)));

  std::string status = state.m_flying ? "fliegt" : (state.m_onGround ? "am Boden" : "unklar");
  if (state.m_flying)
    status += fmt::format(" seit {:.0f} min", state.m_flightTime / 60.0);
  if (state.m_takeoffTime >= 0)
    status += fmt::format(", Start {} auf {:.0f} m", clock(state.m_takeoffTime), state.m_takeoffAltitude);
  if (!state.m_flying && state.m_landingTime >= 0)
    status += fmt::format(", Landung {}", clock(state.m_landingTime));
  lines.push_back("Status: " + status);
  return lines;
}
}  // namespace flight
