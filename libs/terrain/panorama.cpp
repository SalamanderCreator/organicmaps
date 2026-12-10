#include "terrain/panorama.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"
#include "base/math.hpp"

#include <algorithm>
#include <cmath>

namespace terrain::panorama
{
namespace
{
// No NaN: fast math compiles std::isnan away.
float constexpr kNoHeight = -1e6f;
bool HasHeight(float h)
{
  return h > kNoHeight / 2;
}
}  // namespace

double ElevationAngle(double height, double distance)
{
  ASSERT_GREATER(distance, 0, ());
  double const drop = distance * distance / (2 * kEarthRadius) * (1 - kRefraction);
  return math::RadToDeg(std::atan2(height - drop, distance));
}

HeightField::HeightField(ms::LatLon const & center)
  : m_center(center)
  , m_sinLat(std::sin(math::DegToRad(center.m_lat)))
  , m_cosLat(std::cos(math::DegToRad(center.m_lat)))
{}

m2::PointD HeightField::ToLocal(ms::LatLon const & ll) const
{
  double const lat = math::DegToRad(ll.m_lat);
  double const dLon = math::DegToRad(ll.m_lon - m_center.m_lon);
  double const sinLat = std::sin(lat), cosLat = std::cos(lat);
  double const cosC = std::clamp(m_sinLat * sinLat + m_cosLat * cosLat * std::cos(dLon), -1.0, 1.0);
  double const c = std::acos(cosC);
  if (c < 1e-12)
    return {0, 0};
  double const bearing = std::atan2(std::sin(dLon) * cosLat, m_cosLat * sinLat - m_sinLat * cosLat * std::cos(dLon));
  double const d = c * kEarthRadius;
  return {d * std::sin(bearing), d * std::cos(bearing)};
}

void HeightField::AddLevel(double radius, double cellSize, int zoom, ReadFn const & read)
{
  ASSERT(m_levels.empty() || m_levels.back().m_radius < radius, ());
  Level level;
  level.m_radius = radius;
  level.m_cellSize = cellSize;
  level.m_size = static_cast<int>(2 * radius / cellSize) + 1;
  level.m_heights.assign(static_cast<size_t>(level.m_size) * level.m_size, kNoHeight);

  // The mercator size grows with the latitude away from the center: a margin covers the corners.
  auto const rect =
      mercator::RectByCenterXYAndSizeInMeters(mercator::FromLatLon(m_center), radius * (1.1 + radius / 1e6));
  TerrainData data;
  read(rect, zoom, data);

  auto const toLocal = [&](m2::PointD const & p) { return ToLocal(mercator::ToLatLon(p)); };

  for (auto const & patch : data.m_rasterPatches)
  {
    std::vector<m2::PointD> points(patch.m_heights.size());
    for (uint32_t i = 0; i < points.size(); ++i)
      points[i] = toLocal(patch.Point(i));
    uint32_t const triangles = 2 * patch.CellsX() * patch.CellsY();
    for (uint32_t t = 0; t < triangles; ++t)
    {
      auto const [a, b, c] = patch.Triangle(t);
      Rasterize(level, points[a], points[b], points[c], patch.m_heights[a], patch.m_heights[b], patch.m_heights[c]);
    }
  }

  auto const & meshPoints = data.m_mesh.GetPoints();
  auto const & heights = data.m_mesh.GetAltitudes();
  auto const & triangles = data.m_mesh.GetTriangles();
  std::vector<m2::PointD> points(meshPoints.size());
  for (size_t i = 0; i < points.size(); ++i)
    points[i] = toLocal(meshPoints[i]);
  for (size_t i = 0; i + 2 < triangles.size(); i += 3)
  {
    auto const a = triangles[i], b = triangles[i + 1], c = triangles[i + 2];
    Rasterize(level, points[a], points[b], points[c], heights[a], heights[b], heights[c]);
  }

  m_levels.push_back(std::move(level));
}

void HeightField::AddLevel(double radius, double cellSize,
                           std::function<std::optional<double>(m2::PointD const &)> const & fn)
{
  Level level;
  level.m_radius = radius;
  level.m_cellSize = cellSize;
  level.m_size = static_cast<int>(2 * radius / cellSize) + 1;
  level.m_heights.resize(static_cast<size_t>(level.m_size) * level.m_size);
  for (int j = 0; j < level.m_size; ++j)
  {
    for (int i = 0; i < level.m_size; ++i)
    {
      auto const h = fn({-radius + i * cellSize, -radius + j * cellSize});
      level.m_heights[static_cast<size_t>(j) * level.m_size + i] = h ? static_cast<float>(*h) : kNoHeight;
    }
  }
  m_levels.push_back(std::move(level));
}

void HeightField::Rasterize(Level & level, m2::PointD const & a, m2::PointD const & b, m2::PointD const & c, double ha,
                            double hb, double hc) const
{
  double const area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
  if (area == 0)
    return;

  auto const toNode = [&](double v) { return (v + level.m_radius) / level.m_cellSize; };
  int const minI = std::max(0, static_cast<int>(std::ceil(toNode(std::min({a.x, b.x, c.x})))));
  int const maxI = std::min(level.m_size - 1, static_cast<int>(std::floor(toNode(std::max({a.x, b.x, c.x})))));
  int const minJ = std::max(0, static_cast<int>(std::ceil(toNode(std::min({a.y, b.y, c.y})))));
  int const maxJ = std::min(level.m_size - 1, static_cast<int>(std::floor(toNode(std::max({a.y, b.y, c.y})))));

  double constexpr kEps = -1e-9;
  for (int j = minJ; j <= maxJ; ++j)
  {
    double const y = -level.m_radius + j * level.m_cellSize;
    for (int i = minI; i <= maxI; ++i)
    {
      double const x = -level.m_radius + i * level.m_cellSize;
      double const wa = ((b.x - x) * (c.y - y) - (b.y - y) * (c.x - x)) / area;
      double const wb = ((c.x - x) * (a.y - y) - (c.y - y) * (a.x - x)) / area;
      double const wc = 1 - wa - wb;
      if (wa < kEps || wb < kEps || wc < kEps)
        continue;
      level.m_heights[static_cast<size_t>(j) * level.m_size + i] = static_cast<float>(wa * ha + wb * hb + wc * hc);
    }
  }
}

std::optional<double> HeightField::GetHeight(m2::PointD const & local) const
{
  for (auto const & level : m_levels)
  {
    double const fx = (local.x + level.m_radius) / level.m_cellSize;
    double const fy = (local.y + level.m_radius) / level.m_cellSize;
    int const i = static_cast<int>(std::floor(fx)), j = static_cast<int>(std::floor(fy));
    if (i < 0 || j < 0 || i + 1 >= level.m_size || j + 1 >= level.m_size)
      continue;
    size_t const sw = static_cast<size_t>(j) * level.m_size + i;
    float const h00 = level.m_heights[sw], h10 = level.m_heights[sw + 1];
    float const h01 = level.m_heights[sw + level.m_size], h11 = level.m_heights[sw + level.m_size + 1];
    // An edge of the downloaded terrain: a coarser level may have it.
    if (!HasHeight(h00) || !HasHeight(h10) || !HasHeight(h01) || !HasHeight(h11))
      continue;
    double const u = fx - i, v = fy - j;
    return (1 - v) * ((1 - u) * h00 + u * h10) + v * ((1 - u) * h01 + u * h11);
  }
  return std::nullopt;
}

double HeightField::GetCellSize(double distance) const
{
  for (auto const & level : m_levels)
    if (distance < level.m_radius - level.m_cellSize)
      return level.m_cellSize;
  return m_levels.empty() ? 1.0 : m_levels.back().m_cellSize;
}

namespace
{
// The next sample distance along a ray: the cell size near the viewer, then a fraction of the
// distance, which keeps the angular resolution.
double NextDistance(HeightField const & field, double d)
{
  return d + std::max(0.7 * field.GetCellSize(d), 0.004 * d);
}

double MaxDistance(HeightField const & field, Settings const & settings)
{
  return std::min(settings.m_maxDistance, field.GetRadius());
}
}  // namespace

Horizon ComputeHorizon(HeightField const & field, double eyeAltitude, Settings const & settings)
{
  Horizon horizon;
  horizon.m_azimuthStep = settings.m_azimuthStep;
  auto const count = static_cast<size_t>(std::lround(360.0 / settings.m_azimuthStep));
  horizon.m_columns.resize(count);
  double const maxDistance = MaxDistance(field, settings);

  for (size_t c = 0; c < count; ++c)
  {
    double const azimuth = math::DegToRad(c * settings.m_azimuthStep);
    m2::PointD const dir(std::sin(azimuth), std::cos(azimuth));
    auto & column = horizon.m_columns[c];

    double maxAngle = -90;
    double lastVisible = 0;  // The distance of the last visible sample.
    bool visible = false;
    for (double d = settings.m_firstDistance; d <= maxDistance; d = NextDistance(field, d))
    {
      auto const h = field.GetHeight(dir * d);
      if (!h)
        continue;  // A gap of the downloaded terrain neither hides nor shows anything.
      double const angle = ElevationAngle(*h - eyeAltitude, d);
      if (angle <= maxAngle)
      {
        visible = false;
        continue;
      }

      if (column.m_spans.empty())
      {
        column.m_bottom = static_cast<float>(angle);
        column.m_spans.push_back({static_cast<float>(angle), static_cast<float>(d), false});
      }
      else
      {
        // Terrain that rises clearly behind a hidden part starts at a ridge line; a dip of a sample
        // or two on a slope does not.
        bool const edge = !visible && d > 1.1 * lastVisible + 200;
        auto & last = column.m_spans.back();
        if (!edge && d < 1.3 * last.m_distance + 100)
          last.m_angle = static_cast<float>(angle);
        else
          column.m_spans.push_back({static_cast<float>(angle), static_cast<float>(d), edge});
      }
      maxAngle = angle;
      lastVisible = d;
      visible = true;
    }
  }
  return horizon;
}

std::vector<Peak> FindVisiblePeaks(HeightField const & field, double eyeAltitude, std::vector<PeakInput> const & peaks,
                                   Settings const & settings)
{
  // The terrain model is smoother than the summits: tolerate a little.
  double constexpr kToleranceDeg = 0.03;
  double const maxDistance = MaxDistance(field, settings);

  std::vector<Peak> result;
  for (auto const & input : peaks)
  {
    auto const local = field.ToLocal(input.m_latLon);
    double const distance = local.Length();
    if (distance < 2 * settings.m_firstDistance || distance > maxDistance)
      continue;
    auto const altitude = input.m_altitude ? input.m_altitude : field.GetHeight(local);
    if (!altitude)
      continue;
    double const angle = ElevationAngle(*altitude - eyeAltitude, distance);

    m2::PointD const dir = local / distance;
    // The summit's own slopes do not hide it.
    double const end = distance - std::max(100.0, 0.02 * distance);
    bool hidden = false;
    for (double d = settings.m_firstDistance; d < end; d = NextDistance(field, d))
    {
      auto const h = field.GetHeight(dir * d);
      if (h && ElevationAngle(*h - eyeAltitude, d) > angle + kToleranceDeg)
      {
        hidden = true;
        break;
      }
    }
    if (hidden)
      continue;

    double azimuth = math::RadToDeg(std::atan2(local.x, local.y));
    if (azimuth < 0)
      azimuth += 360;
    result.push_back({input.m_name, input.m_latLon, *altitude, azimuth, angle, distance});
  }
  return result;
}
}  // namespace terrain::panorama
