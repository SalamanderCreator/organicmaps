#include "flight/xcsoar_core.hpp"

#include "Airspace/AirspaceParser.hpp"
#include "Engine/Airspace/AbstractAirspace.hpp"
#include "Engine/Airspace/Airspaces.hpp"
#include "Engine/GlideSolvers/GlidePolar.hpp"
#include "Engine/GlideSolvers/PolarCoefficients.hpp"
#include "Geo/GeoPoint.hpp"
#include "Polar/PolarStore.hpp"
#include "Polar/Shape.hpp"
#include "Units/System.hpp"
#include "io/BufferedReader.hxx"
#include "io/MemoryReader.hxx"

#include <span>

#include <fmt/format.h>

namespace flight
{
namespace
{
std::optional<GlidePolar> MakeGlidePolar(std::string_view polarName)
{
  for (PolarStore::Item const & item : PolarStore::GetAll())
  {
    if (polarName != item.name)
      continue;

    // As XCSoar's PlaneGlue::Synchronize(), with the pilot filling the polar's reference mass.
    PolarCoefficients const coefficients = item.ToPolarShape().CalculateCoefficients();
    if (!coefficients.IsValid())
      return {};

    GlidePolar polar(0 /* MacCready */);
    polar.SetCoefficients(coefficients, false);
    polar.SetReferenceMass(item.reference_mass, false);
    polar.SetEmptyMass(item.empty_mass, false);
    polar.SetCrewMass(item.reference_mass - item.empty_mass, false);
    polar.SetMaxBallast(item.max_ballast, false);
    polar.SetWingArea(item.wing_area);
    // The polar's fastest point is the top speed (full speed bar) of a paraglider.
    polar.SetVMax(Units::ToSysUnit(item.v3, Unit::KILOMETER_PER_HOUR), false);
    polar.Update();
    if (!polar.IsValid())
      return {};
    return polar;
  }
  return {};
}
}  // namespace

std::optional<double> GetSinkRate(std::string_view polarName, double speedKmh)
{
  auto const polar = MakeGlidePolar(polarName);
  if (!polar)
    return {};
  return polar->SinkRate(Units::ToSysUnit(speedKmh, Unit::KILOMETER_PER_HOUR));
}

std::optional<PolarSummary> GetPolarSummary(std::string_view polarName)
{
  auto const polar = MakeGlidePolar(polarName);
  if (!polar)
    return {};

  PolarSummary summary;
  summary.m_minSinkSpeedKmh = Units::ToUserUnit(polar->GetVMin(), Unit::KILOMETER_PER_HOUR);
  summary.m_minSinkMs = polar->GetSMin();
  summary.m_bestGlideSpeedKmh = Units::ToUserUnit(polar->GetVBestLD(), Unit::KILOMETER_PER_HOUR);
  summary.m_bestGlideRatio = polar->GetBestLD();
  return summary;
}

std::vector<std::string> FindAirspacesAt(std::string_view openAir, double lat, double lon)
{
  Airspaces airspaces;
  MemoryReader memoryReader(std::as_bytes(std::span(openAir.data(), openAir.size())));
  BufferedReader reader(memoryReader);
  ParseAirspaceFile(airspaces, reader);
  airspaces.Optimise();

  std::vector<std::string> names;
  for (auto const & airspace : airspaces.QueryInside(GeoPoint(Angle::Degrees(lon), Angle::Degrees(lat))))
    names.emplace_back(airspace.GetAirspace().GetName());
  return names;
}

std::string_view GetXCSoarVersion()
{
  return XCSOAR_VERSION;
}

std::vector<std::string> GetSelfTestLines()
{
  std::vector<std::string> lines;
  lines.push_back(fmt::format("XCSoar-Kern {} läuft", GetXCSoarVersion()));

  double constexpr kSpeedKmh = 35.0;
  if (auto const sink = GetSinkRate(kDefaultPolar, kSpeedKmh))
    lines.push_back(fmt::format("{}: Sinken bei {:.0f} km/h = {:.2f} m/s", kDefaultPolar, kSpeedKmh, *sink));

  if (auto const summary = GetPolarSummary(kDefaultPolar))
  {
    lines.push_back(
        fmt::format("Geringstes Sinken {:.2f} m/s bei {:.0f} km/h", summary->m_minSinkMs, summary->m_minSinkSpeedKmh));
    lines.push_back(
        fmt::format("Beste Gleitzahl {:.1f} bei {:.0f} km/h", summary->m_bestGlideRatio, summary->m_bestGlideSpeedKmh));
  }

  // Geo library: great circle distance on the WGS84 ellipsoid, Innsbruck to Munich is about 97 km.
  GeoPoint const innsbruck(Angle::Degrees(11.3933), Angle::Degrees(47.2692));
  GeoPoint const munich(Angle::Degrees(11.5755), Angle::Degrees(48.1374));
  lines.push_back(fmt::format("Innsbruck–München Luftlinie {:.1f} km", innsbruck.Distance(munich) / 1000.0));

  // Airspace library: OpenAir parser and the airspace search tree, with a circle around Innsbruck.
  std::string_view constexpr kOpenAir =
      "AC D\n"
      "AN Test-CTR Innsbruck\n"
      "AL GND\n"
      "AH 4500ft MSL\n"
      "V X=47:15:37 N 011:20:38 E\n"
      "DC 5\n";
  try
  {
    auto const atInnsbruck = FindAirspacesAt(kOpenAir, 47.2692, 11.3933);
    auto const atMunich = FindAirspacesAt(kOpenAir, 48.1374, 11.5755);
    lines.push_back(fmt::format("Luftraum-Test: Innsbruck {}, München {}",
                                atInnsbruck.empty() ? "draußen" : "in " + atInnsbruck.front(),
                                atMunich.empty() ? "draußen" : "in " + atMunich.front()));
  }
  catch (std::exception const & e)
  {
    lines.push_back(fmt::format("Luftraum-Test fehlgeschlagen: {}", e.what()));
  }
  return lines;
}
}  // namespace flight
