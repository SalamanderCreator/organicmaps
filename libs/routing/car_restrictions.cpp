#include "routing/car_restrictions.hpp"

#include "platform/platform.hpp"
#include "platform/settings.hpp"

#include "coding/reader.hpp"

#include "base/assert.hpp"
#include "base/exception.hpp"
#include "base/logging.hpp"
#include "base/math.hpp"
#include "base/string_utils.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace routing
{
namespace
{
std::string_view constexpr kHeightKey = "CarHeightCm";
std::string_view constexpr kVignettesKey = "CarVignettes";
std::string_view constexpr kMaxSpeedKey = "CarMaxSpeedKmh";
std::string_view constexpr kCurvyMaxSpeedKey = "CarCurvyMaxSpeedKmh";

// A road turns on average more than this, like a mountain road with radii below ~300 m.
double constexpr kCurvyDegPer100m = 20.0;
// Shorter roads are bends of junctions and roundabouts rather than a winding road.
double constexpr kCurvyMinLengthM = 300.0;

uint16_t LoadUint16(std::string_view key, uint32_t defaultValue)
{
  uint32_t value = defaultValue;
  settings::TryGet(key, value);
  return static_cast<uint16_t>(std::min<uint32_t>(value, std::numeric_limits<uint16_t>::max()));
}

// Both points of a clearance must lie this close to the road; the maps keep the OpenStreetMap nodes.
double constexpr kMatchDistanceM = 3.0;
double constexpr kMetersPerDegree = 111320.0;
double constexpr kCellsPerDegree = 100.0;

DECLARE_EXCEPTION(MaxHeightsFormatException, RootException);

using enum RoadStructure;

// Austria: ASFINAG "Streckenmaut", the only motorway sections the vignette does not cover.
SpecialToll const kAustriaSpecialToll[] = {
    {{11.36, 47.00, 11.53, 47.21}, "A13 Brenner Autobahn (Streckenmaut)", None},
    {{13.43, 47.00, 13.67, 47.28}, "A10 Tauern- und Katschbergtunnel (Streckenmaut)"},
    {{13.97, 46.43, 14.09, 46.53}, "A11 Karawankentunnel (Streckenmaut)"},
    {{14.31, 47.57, 14.40, 47.67}, "A9 Bosrucktunnel (Streckenmaut)"},
    {{15.02, 47.18, 15.24, 47.32}, "A9 Gleinalmtunnel (Streckenmaut)"},
    {{10.10, 47.11, 10.28, 47.16}, "S16 Arlbergtunnel (Streckenmaut)"},
};

// Slovenia: the Karawanken tunnel is tolled on both sides of the border.
SpecialToll const kSloveniaSpecialToll[] = {
    {{13.97, 46.43, 14.09, 46.53}, "A2 Karawankentunnel (Tunnelmaut)"},
};

// Switzerland: the Great St Bernard tunnel is the only tolled road the vignette does not cover.
SpecialToll const kSwitzerlandSpecialToll[] = {
    {{7.12, 45.82, 7.22, 45.92}, "Grosser-St.-Bernhard-Tunnel (Tunnelmaut)"},
};

// Romania and Bulgaria: the Danube bridges are tolled separately from the vignette. Only bridges are matched,
// so the boxes may be generous.
SpecialToll const kRomaniaSpecialToll[] = {
    {{27.80, 44.30, 28.07, 44.42}, "A2 Donaubrücken Fetești–Cernavodă (Brückenmaut)", Bridge},
    {{27.84, 44.72, 27.96, 44.80}, "DN2A Donaubrücke Giurgeni–Vadu Oii (Brückenmaut)", Bridge},
    {{25.95, 43.86, 26.03, 43.91}, "Donaubrücke Giurgiu–Russe (Brückenmaut)", Bridge},
    {{22.88, 43.92, 23.00, 43.975}, "Donaubrücke Calafat–Widin (Brückenmaut)", Bridge},
};
SpecialToll const kBulgariaSpecialToll[] = {
    {{25.95, 43.86, 26.03, 43.91}, "Donaubrücke Russe–Giurgiu (Brückenmaut)", Bridge},
    {{22.88, 43.92, 23.00, 43.975}, "Donaubrücke Widin–Calafat (Brückenmaut)", Bridge},
};

// Europe without Russia and Belarus. Other countries toll by distance, which the maps mark as toll roads.
VignetteCountry const kVignetteCountries[] = {
    {"AT", "Austria", kAustriaSpecialToll},
    {"BG", "Bulgaria", kBulgariaSpecialToll, VignetteCountry::Roads::NationalRoads},
    {"CH", "Switzerland", kSwitzerlandSpecialToll},
    {"CZ", "Czech", {}},
    {"HU", "Hungary", {}},
    {"MD", "Moldova", {}, VignetteCountry::Roads::AllRoads},
    {"RO", "Romania", kRomaniaSpecialToll, VignetteCountry::Roads::NationalRoads},
    {"SI", "Slovenia", kSloveniaSpecialToll},
    {"SK", "Slovakia", {}},
};

bool IsMotorway(HighwayType type)
{
  return type == HighwayType::HighwayMotorway || type == HighwayType::HighwayMotorwayLink;
}

bool IsTrunk(HighwayType type)
{
  return type == HighwayType::HighwayTrunk || type == HighwayType::HighwayTrunkLink;
}

bool IsPrimary(HighwayType type)
{
  return type == HighwayType::HighwayPrimary || type == HighwayType::HighwayPrimaryLink;
}

// The roads a vignette of the country can be needed on; for motorway countries trunk only with a toll tag.
bool IsVignetteHighway(VignetteCountry const & country, HighwayType type)
{
  switch (country.m_roads)
  {
  case VignetteCountry::Roads::Motorways: return IsMotorway(type) || IsTrunk(type);
  case VignetteCountry::Roads::NationalRoads: return IsMotorway(type) || IsTrunk(type) || IsPrimary(type);
  case VignetteCountry::Roads::AllRoads: return true;
  }
  UNREACHABLE();
}

uint64_t CellKey(int64_t latCell, int64_t lonCell)
{
  return (static_cast<uint64_t>(latCell + (1 << 20)) << 32) | static_cast<uint64_t>(lonCell + (1 << 20));
}

int64_t ToCell(double degrees)
{
  return static_cast<int64_t>(std::floor(degrees * kCellsPerDegree));
}

// Distance in meters from |p| to the polyline, on a plane around |p|: clearances are matched within meters.
double DistanceToPolylineM(ms::LatLon const & p, std::vector<ms::LatLon> const & polyline)
{
  double const lonScale = std::cos(math::DegToRad(p.m_lat));
  auto const toPlane = [&](ms::LatLon const & ll)
  { return std::pair{(ll.m_lon - p.m_lon) * lonScale * kMetersPerDegree, (ll.m_lat - p.m_lat) * kMetersPerDegree}; };

  double best = std::numeric_limits<double>::max();
  for (size_t i = 0; i + 1 < polyline.size(); ++i)
  {
    auto const [ax, ay] = toPlane(polyline[i]);
    auto const [bx, by] = toPlane(polyline[i + 1]);
    double const dx = bx - ax;
    double const dy = by - ay;
    double const len2 = dx * dx + dy * dy;
    double t = len2 > 0 ? -(ax * dx + ay * dy) / len2 : 0;
    t = std::clamp(t, 0.0, 1.0);
    best = std::min(best, std::hypot(ax + t * dx, ay + t * dy));
  }
  return best;
}

bool InRect(m2::RectD const & rect, std::vector<ms::LatLon> const & polyline)
{
  for (auto const & ll : polyline)
    if (rect.IsPointInside({ll.m_lon, ll.m_lat}))
      return true;
  return false;
}
}  // namespace

std::span<VignetteCountry const> GetVignetteCountries()
{
  return kVignetteCountries;
}

VignetteCountry const * FindVignetteCountry(std::string_view mwmName)
{
  for (auto const & country : kVignetteCountries)
  {
    // "Austria" and "Austria_Tyrol", but not a country whose name only starts the same.
    if (mwmName.starts_with(country.m_mwmPrefix) &&
        (mwmName.size() == country.m_mwmPrefix.size() || mwmName[country.m_mwmPrefix.size()] == '_' ||
         mwmName[country.m_mwmPrefix.size()] == ' '))
    {
      return &country;
    }
  }
  return nullptr;
}

SpecialToll const * FindSpecialToll(VignetteCountry const & country, HighwayType type, RoadStructure structure,
                                    std::vector<ms::LatLon> const & polyline)
{
  if (!IsVignetteHighway(country, type))
    return nullptr;
  for (auto const & toll : country.m_specialToll)
    if ((toll.m_tolled == None || toll.m_tolled == structure) && InRect(toll.m_rect, polyline))
      return &toll;
  return nullptr;
}

SpecialToll const * FindSpecialToll(std::string_view mwmName, ms::LatLon const & point)
{
  auto const * country = FindVignetteCountry(mwmName);
  if (!country)
    return nullptr;
  for (auto const & toll : country->m_specialToll)
    if (toll.m_rect.IsPointInside({point.m_lon, point.m_lat}))
      return &toll;
  return nullptr;
}

bool IsVignetteRoad(VignetteCountry const & country, HighwayType type, bool isToll, RoadStructure structure,
                    std::vector<ms::LatLon> const & polyline)
{
  // Motorways need the vignette whether the toll is mapped or not; expressways are often mapped as trunk,
  // where only the toll tag tells them from ordinary trunk roads.
  if (!IsVignetteHighway(country, type))
    return false;
  if (country.m_roads == VignetteCountry::Roads::Motorways && IsTrunk(type) && !isToll)
    return false;
  return !FindSpecialToll(country, type, structure, polyline);
}

namespace
{
// Plane coordinates in meters around |origin|.
std::pair<double, double> ToPlane(ms::LatLon const & ll, ms::LatLon const & origin)
{
  double const lonScale = std::cos(math::DegToRad(origin.m_lat));
  return {(ll.m_lon - origin.m_lon) * lonScale * kMetersPerDegree, (ll.m_lat - origin.m_lat) * kMetersPerDegree};
}

double LengthM(std::vector<ms::LatLon> const & polyline)
{
  double length = 0;
  for (size_t i = 0; i + 1 < polyline.size(); ++i)
  {
    auto const [x, y] = ToPlane(polyline[i + 1], polyline[i]);
    length += std::hypot(x, y);
  }
  return length;
}
}  // namespace

double GetCurvatureDegPer100m(std::vector<ms::LatLon> const & polyline)
{
  double const length = LengthM(polyline);
  if (length <= 0)
    return 0;

  double turned = 0;
  for (size_t i = 1; i + 1 < polyline.size(); ++i)
  {
    auto const [ax, ay] = ToPlane(polyline[i - 1], polyline[i]);
    auto const [bx, by] = ToPlane(polyline[i + 1], polyline[i]);
    // The angle between the incoming and the outgoing direction.
    double const in = std::atan2(-ay, -ax);
    double const out = std::atan2(by, bx);
    double diff = std::fabs(out - in);
    if (diff > math::pi)
      diff = 2 * math::pi - diff;
    turned += diff;
  }
  return math::RadToDeg(turned) / length * 100.0;
}

bool IsCurvyRoad(HighwayType type, std::vector<ms::LatLon> const & polyline)
{
  if (IsMotorway(type) || IsTrunk(type))
    return false;
  return IsCurvyPolyline(polyline);
}

bool IsCurvyPolyline(std::vector<ms::LatLon> const & polyline)
{
  return LengthM(polyline) >= kCurvyMinLengthM && GetCurvatureDegPer100m(polyline) >= kCurvyDegPer100m;
}

// MaxHeights --------------------------------------------------------------------------------------
MaxHeights::MaxHeights(std::vector<Entry> && entries) : m_entries(std::move(entries))
{
  for (uint32_t i = 0; i < m_entries.size(); ++i)
  {
    auto const & e = m_entries[i];
    uint64_t const a = CellKey(ToCell(e.m_a.m_lat), ToCell(e.m_a.m_lon));
    uint64_t const b = CellKey(ToCell(e.m_b.m_lat), ToCell(e.m_b.m_lon));
    m_cells[a].push_back(i);
    if (b != a)
      m_cells[b].push_back(i);
  }
}

// static
MaxHeights MaxHeights::Read(Reader const & reader)
{
  NonOwningReaderSource src(reader);
  char magic[4];
  src.Read(magic, sizeof(magic));
  if (std::memcmp(magic, "MXH1", sizeof(magic)) != 0)
    MYTHROW(MaxHeightsFormatException, ("Unknown clearances file format"));

  auto const count = ReadPrimitiveFromSource<uint32_t>(src);
  size_t constexpr kEntrySize = 4 * sizeof(int32_t) + sizeof(uint16_t);
  if (src.Size() != static_cast<uint64_t>(count) * kEntrySize)
    MYTHROW(MaxHeightsFormatException, ("Clearances file size does not match", count, "entries"));

  auto const readLatLon = [&src]
  {
    auto const lat = ReadPrimitiveFromSource<int32_t>(src);
    auto const lon = ReadPrimitiveFromSource<int32_t>(src);
    return ms::LatLon(lat * 1e-7, lon * 1e-7);
  };

  std::vector<Entry> entries(count);
  for (auto & e : entries)
  {
    e.m_a = readLatLon();
    e.m_b = readLatLon();
    e.m_heightCm = ReadPrimitiveFromSource<uint16_t>(src);
  }
  return MaxHeights(std::move(entries));
}

// static
MaxHeights const & MaxHeights::Instance()
{
  static MaxHeights const instance = []
  {
    try
    {
      auto heights = Read(*GetPlatform().GetReader(std::string(kFileName)));
      LOG(LINFO, ("Clearances loaded:", heights.GetSize()));
      return heights;
    }
    catch (RootException const & e)
    {
      LOG(LWARNING, ("No clearances for car routing:", e.Msg()));
      return MaxHeights();
    }
  }();
  return instance;
}

uint16_t MaxHeights::GetMaxHeightCm(std::vector<ms::LatLon> const & polyline) const
{
  if (m_entries.empty() || polyline.size() < 2)
    return 0;

  double minLat = polyline.front().m_lat, maxLat = minLat;
  double minLon = polyline.front().m_lon, maxLon = minLon;
  for (auto const & ll : polyline)
  {
    minLat = std::min(minLat, ll.m_lat);
    maxLat = std::max(maxLat, ll.m_lat);
    minLon = std::min(minLon, ll.m_lon);
    maxLon = std::max(maxLon, ll.m_lon);
  }

  double const margin = kMatchDistanceM / kMetersPerDegree * 2;
  uint16_t result = 0;
  for (int64_t lat = ToCell(minLat - margin); lat <= ToCell(maxLat + margin); ++lat)
  {
    for (int64_t lon = ToCell(minLon - margin); lon <= ToCell(maxLon + margin); ++lon)
    {
      auto const it = m_cells.find(CellKey(lat, lon));
      if (it == m_cells.end())
        continue;
      for (uint32_t const i : it->second)
      {
        auto const & e = m_entries[i];
        if ((result == 0 || e.m_heightCm < result) && DistanceToPolylineM(e.m_a, polyline) <= kMatchDistanceM &&
            DistanceToPolylineM(e.m_b, polyline) <= kMatchDistanceM)
        {
          result = e.m_heightCm;
        }
      }
    }
  }
  return result;
}

// CarRestrictions ---------------------------------------------------------------------------------
bool CarRestrictions::HasVignette(std::string_view code) const
{
  return std::find(m_vignettes.begin(), m_vignettes.end(), code) != m_vignettes.end();
}

// static
CarRestrictions CarRestrictions::LoadFromSettings()
{
  CarRestrictions result;
  result.m_heightCm = LoadHeightCm();
  result.m_maxSpeedKmh = LoadMaxSpeedKmh();
  result.m_curvyMaxSpeedKmh = LoadCurvyMaxSpeedKmh();
  for (auto const code : strings::Tokenize(LoadVignettes(), ","))
    result.m_vignettes.emplace_back(code);
  return result;
}

// static
uint16_t CarRestrictions::LoadHeightCm()
{
  uint32_t heightCm = kDefaultHeightCm;
  settings::TryGet(kHeightKey, heightCm);
  return static_cast<uint16_t>(std::min<uint32_t>(heightCm, std::numeric_limits<uint16_t>::max()));
}

// static
void CarRestrictions::SaveHeightCm(uint16_t heightCm)
{
  settings::Set(kHeightKey, static_cast<uint32_t>(heightCm));
}

// static
std::string CarRestrictions::LoadVignettes()
{
  std::string codes;
  settings::TryGet(kVignettesKey, codes);
  return codes;
}

// static
void CarRestrictions::SaveVignettes(std::string const & codes)
{
  settings::Set(kVignettesKey, codes);
}

// static
uint16_t CarRestrictions::LoadMaxSpeedKmh()
{
  return LoadUint16(kMaxSpeedKey, 0);
}

// static
void CarRestrictions::SaveMaxSpeedKmh(uint16_t speedKmh)
{
  settings::Set(kMaxSpeedKey, static_cast<uint32_t>(speedKmh));
}

// static
uint16_t CarRestrictions::LoadCurvyMaxSpeedKmh()
{
  return LoadUint16(kCurvyMaxSpeedKey, 0);
}

// static
void CarRestrictions::SaveCurvyMaxSpeedKmh(uint16_t speedKmh)
{
  settings::Set(kCurvyMaxSpeedKey, static_cast<uint32_t>(speedKmh));
}
}  // namespace routing
