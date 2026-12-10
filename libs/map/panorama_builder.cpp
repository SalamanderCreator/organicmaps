#include "map/panorama_builder.hpp"

#include "terrain/terrain_provider.hpp"

#include "indexer/classificator.hpp"
#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_algo.hpp"
#include "indexer/ftypes_matcher.hpp"

#include "geometry/mercator.hpp"

#include "base/logging.hpp"
#include "base/string_utils.hpp"
#include "base/timer.hpp"

namespace panorama
{
namespace
{
// The radius, the cell size and the draw zoom of each terrain level: the finest geometry of the
// terrain files near the viewer, their coarser ones (20 m and 50 m vertical error) farther away.
struct LevelDef
{
  double m_radius, m_cellSize;
  int m_zoom;
};
LevelDef constexpr kLevels[] = {{8000, 30, 17}, {35000, 100, 14}, {150000, 400, 12}};
// The peaks of the maps: named peaks show up from zoom 10 in the outdoors style.
int constexpr kPeaksScale = 12;
double constexpr kEyeHeight = 2;

std::vector<terrain::panorama::PeakInput> CollectPeaks(DataSource const & dataSource, ms::LatLon const & center,
                                                       double radius)
{
  auto const & classificator = classif();
  uint32_t const peak = classificator.GetTypeByPath({"natural", "peak"});
  uint32_t const volcano = classificator.GetTypeByPath({"natural", "volcano"});

  std::vector<terrain::panorama::PeakInput> peaks;
  auto const rect = mercator::RectByCenterXYAndSizeInMeters(mercator::FromLatLon(center), radius * 1.2);
  dataSource.ForEachInRect([&](FeatureType & ft)
  {
    if (ft.GetGeomType() != feature::GeomType::Point)
      return;
    feature::TypesHolder const types(ft);
    if (!types.Has(peak) && !types.Has(volcano))
      return;
    auto const name = ft.GetReadableName();
    if (name.empty())
      return;
    terrain::panorama::PeakInput input{mercator::ToLatLon(feature::GetCenter(ft)), std::nullopt, std::string(name)};
    double ele;
    if (strings::to_double(ft.GetMetadata(feature::Metadata::FMD_ELE), ele))
      input.m_altitude = ele;
    peaks.push_back(std::move(input));
  }, rect, kPeaksScale);
  return peaks;
}
}  // namespace

std::optional<Result> Build(DataSource const & dataSource, terrain::TerrainProvider const & terrain,
                            ms::LatLon const & center, std::optional<double> eyeAltitude)
{
  base::Timer timer;
  terrain::panorama::HeightField field(center);
  for (auto const & level : kLevels)
  {
    field.AddLevel(level.m_radius, level.m_cellSize, level.m_zoom,
                   [&](m2::RectD const & rect, int zoom, terrain::TerrainData & data)
    { terrain.ReadTerrain(rect, zoom, data); });
  }
  auto const ground = field.GetHeight({0, 0});
  if (!ground)
    return std::nullopt;
  double const terrainTime = timer.ElapsedSeconds();

  Result result;
  result.m_eyeAltitude = eyeAltitude ? *eyeAltitude : *ground + kEyeHeight;
  terrain::panorama::Settings const settings;
  result.m_horizon = terrain::panorama::ComputeHorizon(field, result.m_eyeAltitude, settings);
  double const horizonTime = timer.ElapsedSeconds();
  auto const peaks = CollectPeaks(dataSource, center, field.GetRadius());
  double const peaksTime = timer.ElapsedSeconds();
  result.m_peaks = terrain::panorama::FindVisiblePeaks(field, result.m_eyeAltitude, peaks, settings);
  LOG(LINFO, ("Panorama of", center, "terrain", terrainTime, "s, horizon", horizonTime - terrainTime, "s,",
              peaks.size(), "peaks", peaksTime - horizonTime, "s,", result.m_peaks.size(), "visible",
              timer.ElapsedSeconds() - peaksTime, "s"));
  return result;
}
}  // namespace panorama
