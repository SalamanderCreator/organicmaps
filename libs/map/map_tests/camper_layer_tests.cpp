#include "testing/testing.hpp"

#include "map/camper_layer.hpp"

#include "coding/reader.hpp"

#include "geometry/mercator.hpp"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

namespace camper_layer_tests
{
template <typename T>
void Put(std::string & data, T value)
{
  char buf[sizeof(T)];
  std::memcpy(buf, &value, sizeof(T));
  data.append(buf, sizeof(T));
}

UNIT_TEST(CamperLayer_ReadsTheFile)
{
  std::string file;
  Put(file, uint32_t{0x31504D43});  // "CMP1", as written by tools/python/camper_sites.py.
  Put(file, uint32_t{2});
  Put(file, int32_t{525000000});
  Put(file, int32_t{134000000});
  Put(file, int32_t{-10000000});
  Put(file, int32_t{-20000000});

  auto const sites = CamperLayer::Read(MemReader(file.data(), file.size()));
  TEST_EQUAL(sites.size(), 2, ());
  TEST(sites[0].EqualDxDy(mercator::FromLatLon(52.5, 13.4), 1e-6), ());
  TEST(sites[1].EqualDxDy(mercator::FromLatLon(-1.0, -2.0), 1e-6), ());
}

UNIT_TEST(CamperLayer_ClustersNearSites)
{
  // Three sites close together, one a bit off and one far away.
  std::vector<m2::PointD> const sites = {{0, 0}, {0.5, 0}, {0, 0.5}, {1.5, 0}, {10, 10}};

  auto clusters = CamperLayer::MakeClusters(sites, 1.0);
  std::sort(clusters.begin(), clusters.end(),
            [](auto const & a, auto const & b) { return a.m_point.x + a.m_point.y < b.m_point.x + b.m_point.y; });
  TEST_EQUAL(clusters.size(), 3, ());
  TEST_EQUAL(clusters[0].m_count, 3, ());
  TEST(clusters[0].m_point.EqualDxDy(m2::PointD(0.5 / 3, 0.5 / 3), 1e-9), ());
  // Farther than the distance from the first site of the symbol: a symbol of its own.
  TEST_EQUAL(clusters[1].m_count, 1, ());
  TEST(clusters[1].m_point.EqualDxDy(m2::PointD(1.5, 0), 1e-9), ());
  TEST_EQUAL(clusters[2].m_count, 1, ());

  // Closer, all sites apart.
  TEST_EQUAL(CamperLayer::MakeClusters(sites, 0.1).size(), sites.size(), ());
  // Further out, one symbol of all.
  auto const one = CamperLayer::MakeClusters(sites, 100.0);
  TEST_EQUAL(one.size(), 1, ());
  TEST_EQUAL(one[0].m_count, 5, ());
}

UNIT_TEST(CamperLayer_EverySiteInOneCluster)
{
  std::vector<m2::PointD> sites;
  for (int i = 0; i < 1000; ++i)
    sites.emplace_back((i * 7919) % 1000 * 0.01, (i * 104729) % 997 * 0.01);
  uint32_t total = 0;
  for (auto const & c : CamperLayer::MakeClusters(sites, 0.3))
    total += c.m_count;
  TEST_EQUAL(total, sites.size(), ());
}
}  // namespace camper_layer_tests
