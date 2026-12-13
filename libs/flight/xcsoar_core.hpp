#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The only door from Maps&Fly into the XCSoar flight computer core (3party/xcsoar): XCSoar headers
// stay out of the rest of the app.
namespace flight
{
// The XCSoar polar the cockpit uses until a glider can be chosen (Marisa's Phi Symphonia is EN A).
std::string_view constexpr kDefaultPolar = "Para EN A/DHV1";

struct PolarSummary
{
  double m_minSinkSpeedKmh = 0.0;
  double m_minSinkMs = 0.0;
  double m_bestGlideSpeedKmh = 0.0;
  double m_bestGlideRatio = 0.0;
};

// Sink rate in m/s (positive down) of an XCSoar built-in polar, flown at its reference mass.
// Empty for a polar name that XCSoar does not know.
std::optional<double> GetSinkRate(std::string_view polarName, double speedKmh);
std::optional<PolarSummary> GetPolarSummary(std::string_view polarName);

// Names of the airspaces of an OpenAir text that contain the point, ignoring altitude.
// Throws std::exception on a malformed OpenAir text.
std::vector<std::string> FindAirspacesAt(std::string_view openAir, double lat, double lon);

std::string_view GetXCSoarVersion();

// Lines shown by the hidden search command "?xcsoar", as a proof that the core runs in the app.
std::vector<std::string> GetSelfTestLines();
}  // namespace flight
