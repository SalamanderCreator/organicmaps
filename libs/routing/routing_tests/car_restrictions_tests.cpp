#include "testing/testing.hpp"

#include "routing/car_restrictions.hpp"
#include "routing/routing_options.hpp"

#include "base/math.hpp"

#include "platform/settings.hpp"

#include "coding/reader.hpp"
#include "coding/writer.hpp"

#include <cmath>
#include <string>
#include <vector>

namespace car_restrictions_tests
{
using namespace routing;
using Polyline = std::vector<ms::LatLon>;

// About 74 m east-west at 48° N.
Polyline const kRoad = {{48.0, 11.0}, {48.0, 11.0005}, {48.0, 11.001}};

MaxHeights::Entry WayEntry(Polyline const & way, uint16_t heightCm)
{
  auto const at = [&](double t)
  {
    return ms::LatLon(way.front().m_lat + (way.back().m_lat - way.front().m_lat) * t,
                      way.front().m_lon + (way.back().m_lon - way.front().m_lon) * t);
  };
  return {at(0.25), at(0.75), heightCm};
}

UNIT_TEST(VignetteCountry_ByMwmName)
{
  TEST(FindVignetteCountry("Austria_Tyrol"), ());
  TEST_EQUAL(FindVignetteCountry("Austria_Tyrol")->m_code, "AT", ());
  TEST_EQUAL(FindVignetteCountry("Austria")->m_code, "AT", ());
  TEST_EQUAL(FindVignetteCountry("Czech_Praha")->m_code, "CZ", ());
  TEST_EQUAL(FindVignetteCountry("Czech Republic")->m_code, "CZ", ());
  TEST(!FindVignetteCountry("Germany_Free State of Bavaria_Upper Bavaria_Munich"), ());
  TEST(!FindVignetteCountry("Australia_Victoria"), ());
  TEST(!FindVignetteCountry("Czechia_Fake"), ());
  TEST_EQUAL(FindVignetteCountry("Switzerland_Ticino")->m_code, "CH", ());
  TEST_EQUAL(FindVignetteCountry("Slovenia_West")->m_code, "SI", ());
  TEST_EQUAL(FindVignetteCountry("Slovakia_Region of Zilina")->m_code, "SK", ());
  TEST_EQUAL(FindVignetteCountry("Hungary_Transdanubia")->m_code, "HU", ());
  TEST_EQUAL(FindVignetteCountry("Romania_South")->m_code, "RO", ());
  TEST_EQUAL(FindVignetteCountry("Bulgaria_East")->m_code, "BG", ());
  TEST_EQUAL(FindVignetteCountry("Moldova")->m_code, "MD", ());
  TEST(!FindVignetteCountry("France_Rhone-Alpes_Savoie"), ());
  TEST(!FindVignetteCountry("Italy_Lombardy_Milan"), ());

  // Codes are unique, as they are saved in the settings.
  auto const countries = GetVignetteCountries();
  for (size_t i = 0; i < countries.size(); ++i)
    for (size_t j = i + 1; j < countries.size(); ++j)
      TEST_NOT_EQUAL(countries[i].m_code, countries[j].m_code, ());
}

UNIT_TEST(VignetteRoad_MotorwaysAndSpecialToll)
{
  auto const & austria = *FindVignetteCountry("Austria_Tyrol");
  using enum HighwayType;
  // A12 near Innsbruck, outside the Brenner section.
  Polyline const a12 = {{47.27, 11.45}, {47.27, 11.46}};
  // A13 Europabrücke, tolled as a whole.
  Polyline const a13 = {{47.13, 11.42}, {47.14, 11.42}};
  // A9 at the Bosruck tunnel, where only the tunnel is tolled.
  Polyline const a9 = {{47.62, 14.35}, {47.63, 14.35}};

  TEST(IsVignetteRoad(austria, HighwayMotorway, false /* isToll */, RoadStructure::None, a12), ());
  TEST(IsVignetteRoad(austria, HighwayMotorwayLink, true /* isToll */, RoadStructure::None, a12), ());
  TEST(!FindSpecialToll(austria, HighwayMotorway, RoadStructure::None, a12), ());

  TEST(!IsVignetteRoad(austria, HighwayMotorway, true /* isToll */, RoadStructure::None, a13), ());
  auto const * brenner = FindSpecialToll(austria, HighwayMotorway, RoadStructure::None, a13);
  TEST(brenner && brenner->m_name.starts_with("A13"), ());

  TEST(IsVignetteRoad(austria, HighwayMotorway, true /* isToll */, RoadStructure::None, a9), ());
  TEST(!IsVignetteRoad(austria, HighwayMotorway, true /* isToll */, RoadStructure::Tunnel, a9), ());
  auto const * bosruck = FindSpecialToll(austria, HighwayMotorway, RoadStructure::Tunnel, a9);
  TEST(bosruck && bosruck->m_name.find("Bosruck") != std::string_view::npos, ());
  TEST_EQUAL(FindSpecialToll("Austria_Upper Austria_Linz", a9.front()), bosruck, ());
  TEST(!FindSpecialToll("Germany_Berlin", a9.front()), ());

  // Expressways mapped as trunk need the toll tag; other roads never take a vignette.
  TEST(IsVignetteRoad(austria, HighwayTrunk, true /* isToll */, RoadStructure::None, a12), ());
  TEST(!IsVignetteRoad(austria, HighwayTrunk, false /* isToll */, RoadStructure::None, a12), ());
  TEST(!IsVignetteRoad(austria, HighwayPrimary, true /* isToll */, RoadStructure::None, a12), ());
  // A toll pass road in the box of a special toll section stays an ordinary toll road.
  TEST(!FindSpecialToll(austria, HighwayPrimary, RoadStructure::Tunnel, a13), ());

  auto const & czech = *FindVignetteCountry("Czech_Praha");
  TEST(IsVignetteRoad(czech, HighwayMotorway, false /* isToll */, RoadStructure::None, a13), ());
}

UNIT_TEST(VignetteRoad_NationalRoadsAndBridges)
{
  using enum HighwayType;
  auto const & romania = *FindVignetteCountry("Romania_South_East");
  // DN2 north of Bucharest and the A2 Danube bridge at Cernavoda.
  Polyline const dn2 = {{44.60, 26.20}, {44.61, 26.21}};
  Polyline const cernavoda = {{44.335, 28.02}, {44.335, 28.03}};

  // The rovinieta covers national roads, mapped as trunk and primary, without a toll tag.
  TEST(IsVignetteRoad(romania, HighwayPrimary, false /* isToll */, RoadStructure::None, dn2), ());
  TEST(IsVignetteRoad(romania, HighwayTrunk, false /* isToll */, RoadStructure::None, dn2), ());
  TEST(IsVignetteRoad(romania, HighwayMotorway, false /* isToll */, RoadStructure::None, dn2), ());
  TEST(!IsVignetteRoad(romania, HighwaySecondary, false /* isToll */, RoadStructure::None, dn2), ());

  // Only the bridge of the Danube crossing has its own toll, the motorway before it takes the vignette.
  TEST(IsVignetteRoad(romania, HighwayMotorway, false /* isToll */, RoadStructure::None, cernavoda), ());
  TEST(!IsVignetteRoad(romania, HighwayMotorway, false /* isToll */, RoadStructure::Bridge, cernavoda), ());
  auto const * bridge = FindSpecialToll(romania, HighwayMotorway, RoadStructure::Bridge, cernavoda);
  TEST(bridge && bridge->m_name.find("Cernavod") != std::string_view::npos, ());
  TEST(!FindSpecialToll(romania, HighwayMotorway, RoadStructure::Tunnel, cernavoda), ());

  // Moldova charges foreign cars on every road.
  auto const & moldova = *FindVignetteCountry("Moldova");
  TEST(IsVignetteRoad(moldova, HighwayTertiary, false /* isToll */, RoadStructure::None, dn2), ());

  // In Switzerland the Great St Bernard tunnel stays a toll road, the motorways take the vignette.
  auto const & switzerland = *FindVignetteCountry("Switzerland_Lake Geneva region");
  Polyline const stBernard = {{45.87, 7.18}, {45.88, 7.18}};
  TEST(!IsVignetteRoad(switzerland, HighwayTrunk, true /* isToll */, RoadStructure::Tunnel, stBernard), ());
  TEST(FindSpecialToll(switzerland, HighwayTrunk, RoadStructure::Tunnel, stBernard), ());
  TEST(IsVignetteRoad(switzerland, HighwayMotorway, false /* isToll */, RoadStructure::None, dn2), ());
  TEST(!IsVignetteRoad(switzerland, HighwayPrimary, true /* isToll */, RoadStructure::None, dn2), ());
}

UNIT_TEST(CurvyRoad_Serpentines)
{
  // A straight 1 km road and a zigzag that turns 90° every 100 m.
  Polyline const straight = {{48.0, 11.0}, {48.0, 11.0134}};
  TEST_ALMOST_EQUAL_ABS(GetCurvatureDegPer100m(straight), 0.0, 1e-9, ());
  TEST(!IsCurvyRoad(HighwayType::HighwaySecondary, straight), ());

  double const step = 100.0 / 111320.0;
  Polyline zigzag;
  for (int i = 0; i < 10; ++i)
    zigzag.emplace_back(48.0 + (i % 2) * step, 11.0 + i * step / std::cos(math::DegToRad(48.0)));
  TEST_GREATER(GetCurvatureDegPer100m(zigzag), 50.0, ());
  TEST(IsCurvyRoad(HighwayType::HighwaySecondary, zigzag), ());
  TEST(!IsCurvyRoad(HighwayType::HighwayMotorway, zigzag), ());
  // The route statistics ask about the polyline alone.
  TEST(IsCurvyPolyline(zigzag), ());
  TEST(!IsCurvyPolyline(straight), ());
  // A single bend at a junction is no winding road.
  Polyline const bend = {{48.0, 11.0}, {48.0, 11.0005}, {48.0005, 11.0005}};
  TEST(!IsCurvyRoad(HighwayType::HighwaySecondary, bend), ());
}

UNIT_TEST(MaxHeights_MatchesTheLowWayOnly)
{
  // The low way under a bridge and the bridge crossing it in the middle.
  Polyline const bridge = {{47.9995, 11.0005}, {48.0005, 11.0005}};
  MaxHeights const heights({WayEntry(kRoad, 280)});

  TEST_EQUAL(heights.GetMaxHeightCm(kRoad), 280, ());
  TEST_EQUAL(heights.GetMaxHeightCm(bridge), 0, ());

  // A parallel road 10 m away.
  double const tenMeters = 10.0 / 111320.0;
  Polyline const parallel = {{48.0 + tenMeters, 11.0}, {48.0 + tenMeters, 11.001}};
  TEST_EQUAL(heights.GetMaxHeightCm(parallel), 0, ());

  // A longer road that contains the low way.
  Polyline const longer = {{48.0, 10.999}, {48.0, 11.003}};
  TEST_EQUAL(heights.GetMaxHeightCm(longer), 280, ());
}

UNIT_TEST(MaxHeights_NodesAndLowest)
{
  MaxHeights const heights({{{48.0, 11.0002}, {48.0, 11.0002}, 350}, WayEntry(kRoad, 310), WayEntry(kRoad, 420)});
  TEST_EQUAL(heights.GetMaxHeightCm(kRoad), 310, ());
  TEST_EQUAL(MaxHeights().GetMaxHeightCm(kRoad), 0, ());
}

UNIT_TEST(MaxHeights_CellBorders)
{
  // The road crosses the 0.01° cells, its clearance points lie in two of them.
  Polyline const road = {{48.0, 10.9995}, {48.0, 11.0005}};
  MaxHeights const heights({WayEntry(road, 250)});
  TEST_EQUAL(heights.GetMaxHeightCm(road), 250, ());
}

UNIT_TEST(MaxHeights_Read)
{
  std::vector<uint8_t> data;
  {
    MemWriter<std::vector<uint8_t>> writer(data);
    writer.Write("MXH1", 4);
    WriteToSink(writer, uint32_t{1});
    for (int32_t v : {480000000, 110002500, 480000000, 110007500})
      WriteToSink(writer, v);
    WriteToSink(writer, uint16_t{290});
  }

  auto const heights = MaxHeights::Read(MemReader(data.data(), data.size()));
  TEST_EQUAL(heights.GetSize(), 1, ());
  TEST_EQUAL(heights.GetMaxHeightCm(kRoad), 290, ());

  data[0] = 'X';
  bool thrown = false;
  try
  {
    MaxHeights::Read(MemReader(data.data(), data.size()));
  }
  catch (RootException const &)
  {
    thrown = true;
  }
  TEST(thrown, ());
}

UNIT_TEST(CarRestrictions_Settings)
{
  std::string savedVignettes;
  bool const hadVignettes = settings::Get("CarVignettes", savedVignettes);
  uint32_t savedHeight = 0;
  bool const hadHeight = settings::Get("CarHeightCm", savedHeight);

  settings::Delete("CarHeightCm");
  TEST_EQUAL(CarRestrictions::LoadHeightCm(), CarRestrictions::kDefaultHeightCm, ());

  CarRestrictions::SaveHeightCm(0);
  CarRestrictions::SaveVignettes("AT,CZ");
  auto const restrictions = CarRestrictions::LoadFromSettings();
  TEST_EQUAL(restrictions.m_heightCm, 0, ());
  TEST(restrictions.HasVignette("AT"), ());
  TEST(restrictions.HasVignette("CZ"), ());
  TEST(!restrictions.HasVignette("SK"), ());

  if (hadVignettes)
    settings::Set("CarVignettes", savedVignettes);
  else
    settings::Delete("CarVignettes");
  if (hadHeight)
    settings::Set("CarHeightCm", savedHeight);
  else
    settings::Delete("CarHeightCm");
}

UNIT_TEST(RoutingOptions_LowClearanceIsSoftAndExpensive)
{
  using Road = RoutingOptions::Road;
  TEST((RoutingOptions::kSoftAvoidOptions & Road::LowClearance) != 0, ());
  TEST_GREATER(RoutingOptions::GetSoftAvoidWeightFactor(Road::LowClearance | Road::Paved),
               RoutingOptions::GetSoftAvoidWeightFactor(Road::PathExpert), ());
  // The vignette only marks the road; it is never an avoid option.
  TEST_EQUAL(RoutingOptions::GetSupportedOptions(VehicleType::Car) & (Road::Vignette | Road::LowClearance), 0, ());
}
}  // namespace car_restrictions_tests
