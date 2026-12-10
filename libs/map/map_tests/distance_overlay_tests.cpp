#include "testing/testing.hpp"

#include "map/distance_overlay.hpp"

#include "geometry/mercator.hpp"

namespace distance_overlay_tests
{
UNIT_TEST(DistanceOverlay_CircleHasTheRadiusInMeters)
{
  for (double const lat : {0.0, 47.0, 70.0})
  {
    auto const center = mercator::FromLatLon(lat, 11.0);
    for (double const radius : DistanceOverlay::kCircleRadiiM)
    {
      auto const circle = DistanceOverlay::MakeCircle(center, radius);
      TEST_GREATER(circle.size(), 32, ());
      TEST(circle.front().EqualDxDy(circle.back(), 1e-9), ("closed", lat, radius));
      // The label is drawn at the first point, which lies to the north.
      TEST_ALMOST_EQUAL_ABS(circle.front().x, center.x, 1e-9, (lat, radius));
      TEST_GREATER(circle.front().y, center.y, (lat, radius));
      for (auto const & point : circle)
        TEST_ALMOST_EQUAL_ABS(mercator::DistanceOnEarth(center, point), radius, radius * 0.01, (lat, point));
    }
  }
}

UNIT_TEST(DistanceOverlay_SmallCirclesAreHidden)
{
  auto const center = mercator::FromLatLon(47.0, 11.0);
  // 900 px wide screen showing 3 km from west to east: 1 km on the screen is 300 px.
  ScreenBase screen;
  screen.OnSize(0, 0, 900, 1600);
  screen.SetFromRect(m2::AnyRectD(mercator::RectByCenterXYAndSizeInMeters(center, 1500.0)));
  TEST_ALMOST_EQUAL_ABS(screen.PixelRect().SizeX(), 900.0, 1e-6, ());

  TEST(!DistanceOverlay::IsCircleLargeEnough(screen, center, 400.0), ());
  TEST(DistanceOverlay::IsCircleLargeEnough(screen, center, 600.0), ());
  TEST(DistanceOverlay::IsCircleLargeEnough(screen, center, 2000.0), ());

  // Zoomed out to 30 km, only circles with more than 10 km diameter would be drawn.
  screen.SetFromRect(m2::AnyRectD(mercator::RectByCenterXYAndSizeInMeters(center, 15000.0)));
  for (double const radius : DistanceOverlay::kCircleRadiiM)
    TEST(!DistanceOverlay::IsCircleLargeEnough(screen, center, radius), (radius));
}
}  // namespace distance_overlay_tests
