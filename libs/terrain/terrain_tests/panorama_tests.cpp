#include "testing/testing.hpp"

#include "terrain/panorama.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace panorama_tests
{
using namespace terrain::panorama;

// A cone: |height| meters at |top|, falling to 0 at |radius| meters from it.
double Cone(m2::PointD const & p, m2::PointD const & top, double height, double radius)
{
  return std::max(0.0, height * (1 - p.Length(top) / radius));
}

HeightField MakeField(std::function<double(m2::PointD const &)> const & fn)
{
  HeightField field(ms::LatLon(47, 11));
  auto const wrap = [&](m2::PointD const & p) -> std::optional<double> { return fn(p); };
  field.AddLevel(5000, 25, wrap);
  field.AddLevel(60000, 100, wrap);
  return field;
}

Column const & ColumnAt(Horizon const & horizon, double azimuth)
{
  return horizon.m_columns[static_cast<size_t>(std::lround(azimuth / horizon.m_azimuthStep))];
}

UNIT_TEST(Panorama_ElevationAngle)
{
  // 10 km away the Earth drops 7.85 m, the refraction lifts 13% of it back.
  double const drop = 1e8 / (2 * kEarthRadius) * (1 - kRefraction);
  TEST_ALMOST_EQUAL_ABS(ElevationAngle(0, 10000), -math::RadToDeg(std::atan(drop / 10000)), 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(ElevationAngle(1000, 1000), 45.0, 0.01, ());
}

UNIT_TEST(Panorama_ToLocal)
{
  HeightField const field(ms::LatLon(47, 11));
  auto const north = field.ToLocal(ms::LatLon(47.1, 11));
  TEST_ALMOST_EQUAL_ABS(north.x, 0.0, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(north.y, math::DegToRad(0.1) * kEarthRadius, 1e-3, ());
  auto const east = field.ToLocal(ms::LatLon(47, 11.1));
  TEST_GREATER(east.x, 7500, ());
  TEST_LESS(std::abs(east.y), 50, ());
  auto const southWest = field.ToLocal(ms::LatLon(46.9, 10.9));
  TEST_LESS(southWest.x, 0, ());
  TEST_LESS(southWest.y, 0, ());
}

UNIT_TEST(Panorama_RasterizesTheTerrainMesh)
{
  // One triangle around the center, sloping up to the east.
  ms::LatLon const center(47, 11);
  auto const read = [&](m2::RectD const & rect, int, terrain::TerrainData & data)
  {
    TEST(rect.IsPointInside(mercator::FromLatLon(center)), ());
    auto const vertex = [&](double lat, double lon, int32_t h)
    { return data.m_mesh.AddVertex(PointDToPointU(mercator::FromLatLon(lat, lon), terrain::kTerrainCoordBits), h); };
    auto const a = vertex(46.98, 10.97, 1000), b = vertex(46.98, 11.03, 1600), c = vertex(47.03, 11.0, 1300);
    data.m_mesh.AddTriangle(a, b, c);
    data.m_mesh.FinishBuild();
  };
  HeightField field(center);
  field.AddLevel(4000, 50, 15, read);

  auto const h = field.GetHeight({0, 0});
  TEST(h, ());
  // Between the 1000 m and 1600 m corners at the same latitude, a bit north of them.
  TEST_GREATER(*h, 1200, ());
  TEST_LESS(*h, 1400, ());
  auto const east = field.GetHeight({1000, 0});
  TEST(east, ());
  TEST_GREATER(*east, *h, ());
  // Outside the triangle there is no terrain.
  TEST(!field.GetHeight({0, -3500}), (field.GetHeight({0, -3500})));
}

UNIT_TEST(Panorama_HorizonOfAMountain)
{
  m2::PointD const top(0, 10000);
  auto const field = MakeField([&](m2::PointD const & p) { return Cone(p, top, 1000, 3000); });
  Settings settings;
  settings.m_maxDistance = 50000;
  auto const horizon = ComputeHorizon(field, 2, settings);
  TEST_EQUAL(horizon.m_columns.size(), 1440, ());

  auto const & north = ColumnAt(horizon, 0);
  TEST(!north.m_spans.empty(), ());
  float const top0 = north.m_spans.back().m_angle;
  // The cone tip falls between the samples.
  TEST_ALMOST_EQUAL_ABS(double{top0}, ElevationAngle(998, 10000), 0.1, ());

  // Behind the viewer only the flat land below the eye.
  auto const & south = ColumnAt(horizon, 180);
  TEST(!south.m_spans.empty(), ());
  TEST_LESS(south.m_spans.back().m_angle, 0, ());
  TEST_LESS(south.m_bottom, south.m_spans.back().m_angle, ());
  for (auto const & span : south.m_spans)
    TEST(!span.m_edgeBelow, ());
}

UNIT_TEST(Panorama_RidgeLineBehindANearHill)
{
  // A 300 m hill 2 km north hides the foot of a 3000 m mountain 20 km north.
  auto const field = MakeField([](m2::PointD const & p)
  { return std::max(Cone(p, {0, 2000}, 300, 800), Cone(p, {0, 20000}, 3000, 8000)); });
  auto const horizon = ComputeHorizon(field, 2, Settings());

  auto const & north = ColumnAt(horizon, 0);
  auto const edge =
      std::find_if(north.m_spans.begin(), north.m_spans.end(), [](Span const & s) { return s.m_edgeBelow; });
  TEST(edge != north.m_spans.end(), ());
  TEST_GREATER(edge->m_distance, 12000, ());
  TEST_ALMOST_EQUAL_ABS(double{north.m_spans.back().m_angle}, ElevationAngle(2998, 20000), 0.05, ());
  // The ridge line is the top of the hill.
  TEST_ALMOST_EQUAL_ABS(double{(edge - 1)->m_angle}, ElevationAngle(298, 2000), 0.2, ());
}

UNIT_TEST(Panorama_HiddenAndVisiblePeaks)
{
  // A 2000 m wall 3 km east hides the 2500 m peak 20 km east; the 1500 m peak 10 km north is visible.
  auto const field = MakeField([](m2::PointD const & p)
  {
    double const wall = (p.x > 2800 && p.x < 3200 && std::abs(p.y) < 2000) ? 2000 : 0;
    return std::max({wall, Cone(p, {20000, 0}, 2500, 3000), Cone(p, {0, 10000}, 1500, 3000)});
  });
  HeightField const & f = field;
  auto const at = [&](m2::PointD const & local)
  {
    // Back from the local coordinates to a position, near enough for these distances.
    double const lat = f.GetCenter().m_lat + math::RadToDeg(local.y / kEarthRadius);
    double const lon =
        f.GetCenter().m_lon + math::RadToDeg(local.x / (kEarthRadius * std::cos(math::DegToRad(f.GetCenter().m_lat))));
    return ms::LatLon(lat, lon);
  };
  std::vector<PeakInput> const peaks = {
      {at({20000, 0}), 2500.0, "Hidden"},
      {at({0, 10000}), std::nullopt, "North"},
  };
  auto const visible = FindVisiblePeaks(field, 2, peaks, Settings());
  TEST_EQUAL(visible.size(), 1, (visible.size()));
  TEST_EQUAL(visible[0].m_name, "North", ());
  TEST_ALMOST_EQUAL_ABS(visible[0].m_altitude, 1500.0, 20.0, ());
  TEST_LESS(std::min(visible[0].m_azimuth, 360 - visible[0].m_azimuth), 0.1, ());
  TEST_ALMOST_EQUAL_ABS(visible[0].m_distance, 10000.0, 20.0, ());
}
}  // namespace panorama_tests
