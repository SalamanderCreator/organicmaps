#include "testing/testing.hpp"

#include "flight/flight_computer.hpp"

#include <cmath>
#include <numbers>

namespace flight_computer_tests
{
using namespace flight;

double constexpr kStart = 1765620000.0;  // 2025-12-13 10:00:00 UTC
double constexpr kMetresPerDegreeLat = 111'320.0;

// A synthetic paraglider flight at 1 Hz: one minute at the launch, a straight glide, thermalling in a
// steady wind, a glide to the landing and two minutes standing there.
class FlightBuilder
{
public:
  explicit FlightBuilder(FlightComputer & computer) : m_computer(computer) {}

  void Stand(int seconds)
  {
    for (int i = 0; i < seconds; ++i)
      Fix(0.0, 0.0, 0.0);
  }

  void Glide(int seconds, double speed, double bearing, double sink)
  {
    for (int i = 0; i < seconds; ++i)
    {
      double const rad = bearing * std::numbers::pi / 180.0;
      Fix(speed * std::sin(rad), speed * std::cos(rad), -sink);
    }
  }

  // Circles left with a constant airspeed, drifting with a wind from the west.
  void Thermal(int seconds, double airspeed, double climb, double windFromWestSpeed)
  {
    double constexpr kTurnSeconds = 20.0;
    for (int i = 0; i < seconds; ++i)
    {
      double const heading = -2.0 * std::numbers::pi * i / kTurnSeconds;
      Fix(airspeed * std::sin(heading) + windFromWestSpeed, airspeed * std::cos(heading), climb);
    }
  }

  double Now() const { return kStart + m_seconds; }

private:
  // Moves one second with the given east/north velocity and climb, then feeds the fix.
  void Fix(double east, double north, double climb)
  {
    m_lat += north / kMetresPerDegreeLat;
    m_lon += east / (kMetresPerDegreeLat * std::cos(m_lat * std::numbers::pi / 180.0));
    m_altitude += climb;
    ++m_seconds;

    FlightFix fix;
    fix.m_timestamp = Now();
    fix.m_lat = m_lat;
    fix.m_lon = m_lon;
    fix.m_altitudeMsl = m_altitude;
    fix.m_horizontalAccuracy = 4.0;
    // Like Android: ground speed and bearing come with the fix.
    fix.m_speed = std::hypot(east, north);
    if (fix.m_speed > 0.5)
    {
      fix.m_bearing = std::atan2(east, north) * 180.0 / std::numbers::pi;
      if (fix.m_bearing < 0)
        fix.m_bearing += 360.0;
    }
    m_computer.OnFix(fix);
  }

  FlightComputer & m_computer;
  double m_lat = 47.3;
  double m_lon = 11.4;
  double m_altitude = 1800.0;
  int m_seconds = 0;
};

UNIT_TEST(FlightComputer_TakeoffAndLanding)
{
  FlightComputer computer;
  FlightBuilder flight(computer);

  flight.Stand(60);
  auto state = computer.GetState();
  TEST(state.m_hasFix, ());
  TEST(!state.m_flying, ());
  TEST_ALMOST_EQUAL_ABS(state.m_altitudeMsl, 1800.0, 1e-6, ());

  double const takeoff = flight.Now();
  flight.Glide(120, 9.0 /* 32 km/h */, 90.0, 1.3);
  state = computer.GetState();
  TEST(state.m_flying, (FormatFlightState(state)));
  // XCSoar backdates the takeoff to when the speed was first reached.
  TEST_ALMOST_EQUAL_ABS(state.m_takeoffTime, takeoff, 15.0, ());
  TEST_ALMOST_EQUAL_ABS(state.m_takeoffAltitude, 1800.0, 30.0, ());
  TEST_ALMOST_EQUAL_ABS(state.m_vario, -1.3, 0.2, (FormatFlightState(state)));
  TEST_ALMOST_EQUAL_ABS(state.m_groundSpeed, 9.0, 0.5, ());

  flight.Thermal(300, 9.0, 2.0, 3.0 /* m/s from the west */);
  state = computer.GetState();
  TEST(state.m_flying, ());
  TEST(state.m_circling, (FormatFlightState(state)));
  TEST_GREATER(state.m_circles, 5, (FormatFlightState(state)));
  TEST_ALMOST_EQUAL_ABS(state.m_averageClimb, 2.0, 0.4, (FormatFlightState(state)));
  TEST(state.m_hasWind, (FormatFlightState(state)));
  TEST_ALMOST_EQUAL_ABS(state.m_windSpeed, 3.0, 1.0, (FormatFlightState(state)));
  TEST(state.m_windDirection > 250.0 && state.m_windDirection < 290.0, (FormatFlightState(state)));

  flight.Glide(600, 9.0, 180.0, 1.3);
  double const landing = flight.Now();
  flight.Stand(120);
  state = computer.GetState();
  TEST(!state.m_flying, (FormatFlightState(state)));
  TEST(state.m_onGround, ());
  TEST_ALMOST_EQUAL_ABS(state.m_landingTime, landing, 40.0, (FormatFlightState(state)));
  TEST_ALMOST_EQUAL_ABS(state.m_flightTime, landing - takeoff, 60.0, ());
}

UNIT_TEST(FlightComputer_WalkingIsNotFlying)
{
  FlightComputer computer;
  FlightBuilder flight(computer);
  flight.Stand(30);
  flight.Glide(600, 1.4 /* 5 km/h */, 0.0, 0.0);
  TEST(!computer.GetState().m_flying, (FormatFlightState(computer.GetState())));
}

UNIT_TEST(FlightComputer_ReplayGoingBackInTimeStartsOver)
{
  FlightComputer computer;
  {
    FlightBuilder flight(computer);
    flight.Stand(30);
    flight.Glide(120, 9.0, 90.0, 1.3);
  }
  TEST(computer.GetState().m_flying, ());

  // Same times again, as a second replay of the file.
  FlightBuilder again(computer);
  again.Stand(30);
  auto const state = computer.GetState();
  TEST(!state.m_flying, (FormatFlightState(state)));
  TEST_EQUAL(state.m_fixCount, 30, ());
}

UNIT_TEST(FlightComputer_NoFix)
{
  FlightComputer computer;
  TEST_EQUAL(FormatFlightState(computer.GetState()), std::vector<std::string>{"Noch keine Position"}, ());
}
}  // namespace flight_computer_tests
