#include "testing/testing.hpp"

#include "drape_frontend/selection_shape_generator.hpp"

#include <algorithm>

namespace area_outline_tests
{
using df::SelectionShapeGenerator;
using m2::PointD;

UNIT_TEST(AreaOutline_Square)
{
  // Two triangles of a unit square share the diagonal, which is not a border.
  std::vector<PointD> const triangles = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
  auto const outlines = SelectionShapeGenerator::BuildAreaOutlines(triangles);
  TEST_EQUAL(outlines.size(), 1, ());
  auto const & line = outlines.front();
  TEST_EQUAL(line.size(), 5, (line));
  TEST_EQUAL(line.front(), line.back(), ());
  for (size_t i = 0; i + 1 < line.size(); ++i)
  {
    bool const diagonal = (line[i] == PointD(0, 0) && line[i + 1] == PointD(1, 1)) ||
                          (line[i] == PointD(1, 1) && line[i + 1] == PointD(0, 0));
    TEST(!diagonal, (line));
  }
}

UNIT_TEST(AreaOutline_TwoSeparateTriangles)
{
  std::vector<PointD> const triangles = {{0, 0}, {1, 0}, {0, 1}, {5, 5}, {6, 5}, {5, 6}};
  auto const outlines = SelectionShapeGenerator::BuildAreaOutlines(triangles);
  TEST_EQUAL(outlines.size(), 2, ());
  for (auto const & line : outlines)
  {
    TEST_EQUAL(line.size(), 4, (line));
    TEST_EQUAL(line.front(), line.back(), ());
  }
}

UNIT_TEST(AreaOutline_Empty)
{
  TEST(SelectionShapeGenerator::BuildAreaOutlines({}).empty(), ());
}
}  // namespace area_outline_tests
