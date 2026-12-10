#pragma once

#include "routing_common/vehicle_model.hpp"

#include "geometry/latlon.hpp"
#include "geometry/rect2d.hpp"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

class Reader;

namespace routing
{
/// Maps&Fly: whether a road is a tunnel or a bridge, which is all that some sections with a separate toll cover.
enum class RoadStructure
{
  None,
  Tunnel,
  Bridge,
};

/// Maps&Fly: a section with a separate toll (Streckenmaut, Brückenmaut) that no vignette covers.
struct SpecialToll
{
  /// Lat/lon box as m2::RectD(minLon, minLat, maxLon, maxLat).
  m2::RectD m_rect;
  std::string_view m_name;
  /// Only the tunnels or bridges of the box are tolled, the approaches are vignette roads. None tolls all roads.
  RoadStructure m_tolled = RoadStructure::Tunnel;
};

/// Maps&Fly: a country whose roads are paid with a vignette instead of by distance.
struct VignetteCountry
{
  enum class Roads
  {
    /// Motorways, and expressways mapped as trunk with a toll tag.
    Motorways,
    /// The national roads outside towns (Romania, Bulgaria): motorways, trunk and primary roads.
    NationalRoads,
    /// Every road, as in Moldova for cars registered abroad.
    AllRoads,
  };

  /// ISO 3166-1 code, as saved in the settings.
  std::string_view m_code;
  /// Map files of the country start with it, e.g. "Austria_Tyrol".
  std::string_view m_mwmPrefix;
  std::span<SpecialToll const> m_specialToll;
  Roads m_roads = Roads::Motorways;
};

std::span<VignetteCountry const> GetVignetteCountries();
/// The vignette country of a map file, nullptr for other countries.
VignetteCountry const * FindVignetteCountry(std::string_view mwmName);

/// Maps&Fly: OpenStreetMap clearances (maxheight) from a file next to the maps, which do not contain them.
/// A way is stored as two points at a quarter and three quarters of its length: a road matches it when both
/// lie on the road, so a bridge crossing above the low way does not.
class MaxHeights
{
public:
  struct Entry
  {
    ms::LatLon m_a;
    ms::LatLon m_b;
    uint16_t m_heightCm = 0;
  };

  static std::string_view constexpr kFileName = "maxheights.bin";

  MaxHeights() = default;
  explicit MaxHeights(std::vector<Entry> && entries);

  /// Format: "MXH1", uint32 count, then per entry int32 lat/lon of both points in 1e-7 degrees and uint16 cm,
  /// little endian.
  static MaxHeights Read(Reader const & reader);
  /// The file of the app resources, read once; empty without the file.
  static MaxHeights const & Instance();

  /// The lowest clearance on the polyline in cm, 0 when it has none.
  uint16_t GetMaxHeightCm(std::vector<ms::LatLon> const & polyline) const;
  size_t GetSize() const { return m_entries.size(); }

private:
  std::vector<Entry> m_entries;
  std::unordered_map<uint64_t, std::vector<uint32_t>> m_cells;
};

/// Maps&Fly: the car settings that the routing reads together with the avoided roads.
struct CarRestrictions
{
  static uint16_t constexpr kDefaultHeightCm = 300;

  /// Vehicle height in cm, 0 when clearances are ignored.
  uint16_t m_heightCm = 0;
  /// ISO codes of the countries with a bought vignette.
  std::vector<std::string> m_vignettes;
  /// Highest speed the car is driven at, 0 without a limit.
  uint16_t m_maxSpeedKmh = 0;
  /// Highest speed on curvy roads other than motorways, 0 without a limit.
  uint16_t m_curvyMaxSpeedKmh = 0;

  bool HasVignette(std::string_view code) const;

  static CarRestrictions LoadFromSettings();
  static uint16_t LoadHeightCm();
  static void SaveHeightCm(uint16_t heightCm);
  /// Comma separated ISO codes, e.g. "AT,CZ".
  static std::string LoadVignettes();
  static void SaveVignettes(std::string const & codes);
  static uint16_t LoadMaxSpeedKmh();
  static void SaveMaxSpeedKmh(uint16_t speedKmh);
  static uint16_t LoadCurvyMaxSpeedKmh();
  static void SaveCurvyMaxSpeedKmh(uint16_t speedKmh);
};

/// Maps&Fly: what a car road gets from the restrictions of its country.
struct RoadRestrictions
{
  VignetteCountry const * m_country = nullptr;
  bool m_hasVignette = false;
  uint16_t m_heightCm = 0;
  MaxHeights const * m_maxHeights = nullptr;
  uint16_t m_maxSpeedKmh = 0;
  uint16_t m_curvyMaxSpeedKmh = 0;
  /// Learned driving time factors per DriveClass, empty when not learned.
  std::vector<double> m_driveFactors;

  bool IsEmpty() const
  {
    return !m_country && !m_maxHeights && m_maxSpeedKmh == 0 && m_curvyMaxSpeedKmh == 0 && m_driveFactors.empty();
  }
};

/// Maps&Fly: total heading change of the polyline in degrees per 100 m.
double GetCurvatureDegPer100m(std::vector<ms::LatLon> const & polyline);
/// True for a polyline that winds so much that a car drives it slower, whatever the road class.
bool IsCurvyPolyline(std::vector<ms::LatLon> const & polyline);
/// True for a road other than a motorway or trunk that winds so much that a car drives it slower.
bool IsCurvyRoad(HighwayType type, std::vector<ms::LatLon> const & polyline);

/// True for a road of a vignette country that only the vignette pays for. |isToll| is the toll tag of the map.
bool IsVignetteRoad(VignetteCountry const & country, HighwayType type, bool isToll, RoadStructure structure,
                    std::vector<ms::LatLon> const & polyline);
/// The section with a separate toll the road belongs to, nullptr for other roads.
SpecialToll const * FindSpecialToll(VignetteCountry const & country, HighwayType type, RoadStructure structure,
                                    std::vector<ms::LatLon> const & polyline);
/// The section with a separate toll whose box contains |point| of a toll road of the map file, for its name.
SpecialToll const * FindSpecialToll(std::string_view mwmName, ms::LatLon const & point);
}  // namespace routing
