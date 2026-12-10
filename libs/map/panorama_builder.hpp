#pragma once

#include "terrain/panorama.hpp"

#include "geometry/latlon.hpp"

#include <optional>
#include <vector>

class DataSource;

namespace terrain
{
class TerrainProvider;
}  // namespace terrain

// Maps&Fly: the mountain panorama of a viewpoint from the downloaded terrain and maps (package G1).
namespace panorama
{
struct Result
{
  double m_eyeAltitude = 0;
  terrain::panorama::Horizon m_horizon;
  std::vector<terrain::panorama::Peak> m_peaks;
};

// Reads a few hundred km² of terrain and the peaks of the maps: seconds, not for the UI thread.
// Empty without terrain at the viewpoint. |eyeAltitude| replaces the terrain height + 2 m, e.g. a summit's.
std::optional<Result> Build(DataSource const & dataSource, terrain::TerrainProvider const & terrain,
                            ms::LatLon const & center, std::optional<double> eyeAltitude);
}  // namespace panorama
