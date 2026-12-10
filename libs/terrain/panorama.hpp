#pragma once

#include "terrain/terrain_data.hpp"

#include "geometry/latlon.hpp"
#include "geometry/point2d.hpp"
#include "geometry/rect2d.hpp"

#include <functional>
#include <optional>
#include <string>
#include <vector>

// Maps&Fly: the mountain panorama of a viewpoint (package G1), like the udeuschle.de panoramas: the
// visible terrain by view direction, its ridge lines and the visible peaks, from the downloaded terrain.
namespace terrain::panorama
{
double constexpr kEarthRadius = 6371000.0;
// The usual coefficient of the atmospheric refraction: the light bends along 13% of the Earth curvature.
double constexpr kRefraction = 0.13;

// The elevation angle in degrees of a point |distance| meters away that is |height| meters higher
// than the eye, with the Earth curvature and the refraction.
double ElevationAngle(double height, double distance);

// The terrain heights around a viewpoint on a few nested grids, the finest one near the viewpoint.
// Local coordinates are meters east (x) and north (y) of the viewpoint in an azimuthal equidistant
// projection, so the distance and the bearing of a point are exact.
class HeightField
{
public:
  explicit HeightField(ms::LatLon const & center);

  ms::LatLon const & GetCenter() const { return m_center; }
  m2::PointD ToLocal(ms::LatLon const & ll) const;

  // Reads the terrain of a square level with this half size and cell size, at the draw zoom whose
  // geometry fits the cells. Levels go from the finest to the coarsest.
  using ReadFn = std::function<void(m2::RectD const & mercatorRect, int zoom, TerrainData & data)>;
  void AddLevel(double radius, double cellSize, int zoom, ReadFn const & read);
  // For tests: a level from a height function of the local coordinates.
  void AddLevel(double radius, double cellSize, std::function<std::optional<double>(m2::PointD const &)> const & fn);

  std::optional<double> GetHeight(m2::PointD const & local) const;
  // The cell size of the finest level at this distance, the sampling step there.
  double GetCellSize(double distance) const;
  double GetRadius() const { return m_levels.empty() ? 0.0 : m_levels.back().m_radius; }

private:
  struct Level
  {
    double m_radius = 0, m_cellSize = 0;
    int m_size = 0;                // Nodes per side; node (0, 0) is at (-radius, -radius).
    std::vector<float> m_heights;  // kNoHeight where no terrain is downloaded.
  };

  void Rasterize(Level & level, m2::PointD const & a, m2::PointD const & b, m2::PointD const & c, double ha, double hb,
                 double hc) const;

  ms::LatLon m_center;
  double m_sinLat, m_cosLat;
  std::vector<Level> m_levels;
};

struct Settings
{
  double m_maxDistance = 150000;
  double m_azimuthStep = 0.25;  // Degrees.
  double m_firstDistance = 30;  // The terrain under the viewer does not count.
};

// A piece of visible terrain in one view direction: it reaches up to m_angle (degrees) from the top
// of the piece below it and lies about m_distance meters away. m_edgeBelow marks a piece that rises
// behind a nearer ridge: the top of the piece below is a ridge line.
struct Span
{
  float m_angle;
  float m_distance;
  bool m_edgeBelow;
};

struct Column
{
  float m_bottom = 0;  // The elevation angle of the nearest visible terrain.
  std::vector<Span> m_spans;
};

struct Horizon
{
  double m_azimuthStep = 0;
  std::vector<Column> m_columns;  // From north clockwise.
};

// The visible terrain from an eye at |eyeAltitude| meters above sea level.
Horizon ComputeHorizon(HeightField const & field, double eyeAltitude, Settings const & settings);

struct PeakInput
{
  ms::LatLon m_latLon;
  std::optional<double> m_altitude;  // The tagged one, else from the terrain.
  std::string m_name;
};

struct Peak
{
  std::string m_name;
  ms::LatLon m_latLon;
  double m_altitude = 0;
  double m_azimuth = 0;  // Degrees clockwise from north.
  double m_angle = 0;    // Elevation angle in degrees.
  double m_distance = 0;
};

// The peaks that the terrain between the eye and them does not hide.
std::vector<Peak> FindVisiblePeaks(HeightField const & field, double eyeAltitude, std::vector<PeakInput> const & peaks,
                                   Settings const & settings);
}  // namespace terrain::panorama
