#include "testing/testing.hpp"

#include "map/bookmark_manager.hpp"
#include "map/watersport_layer.hpp"

#include "drape_frontend/drape_api.hpp"
#include "drape_frontend/drape_frontend_tests/visual_params_fixture.hpp"

#include "geometry/screenbase.hpp"

#include "indexer/drules_selector.hpp"

#include "coding/reader.hpp"

#include "geometry/mercator.hpp"

#include <cstring>
#include <string>
#include <vector>

namespace watersport_layer_tests
{
using Layer = WatersportLayer;

class Writer
{
public:
  template <typename T>
  void Put(T value)
  {
    char buf[sizeof(T)];
    std::memcpy(buf, &value, sizeof(T));
    m_data.append(buf, sizeof(T));
  }

  void PutString(std::string const & s)
  {
    Put(static_cast<uint16_t>(s.size()));
    m_data += s;
  }

  void PutLatLon(double lat, double lon)
  {
    Put(static_cast<int32_t>(lat * 1e7));
    Put(static_cast<int32_t>(lon * 1e7));
  }

  std::string m_data;
};

std::string MakeFile()
{
  Writer w;
  w.Put(uint32_t{0x32505357});
  w.Put(uint32_t{3});
  // A weir, always shown from z11.
  w.Put(static_cast<uint8_t>(Layer::PointType::Weir));
  w.Put(uint8_t{11});
  w.Put(uint8_t{0});
  w.Put(uint8_t{0});
  w.PutLatLon(52.5, 13.5);
  w.PutString("Wehr");
  w.PutString("");
  w.PutString("waterway=weir");
  w.PutString("n1");
  // An access point, kept by the maps from z16.
  w.Put(static_cast<uint8_t>(Layer::PointType::Access));
  w.Put(uint8_t{11});
  w.Put(uint8_t{16});
  w.Put(uint8_t{0});
  w.PutLatLon(52.5, 13.4);
  w.PutString("Einstieg");
  w.PutString("");
  w.PutString("");
  w.PutString("n2");
  // A speed limit board from z13.
  w.Put(static_cast<uint8_t>(Layer::PointType::Notice));
  w.Put(uint8_t{13});
  w.Put(uint8_t{0});
  w.Put(uint8_t{21});
  w.PutLatLon(52.5, 13.45);
  w.PutString("");
  w.PutString("12 km/h");
  w.PutString("");
  w.PutString("n3");

  w.Put(uint32_t{1});
  w.Put(static_cast<uint8_t>(Layer::LineType::Whitewater));
  w.Put(uint8_t{3});
  w.Put(uint32_t{2});
  w.PutLatLon(47.0, 11.0);
  w.PutLatLon(47.1, 11.1);
  return w.m_data;
}

m2::RectD Around(double lat, double lon, double sizeM)
{
  return mercator::RectByCenterXYAndSizeInMeters(mercator::FromLatLon(lat, lon), sizeM);
}

UNIT_TEST(WatersportLayer_ReadsTheFileSortedByX)
{
  auto const file = MakeFile();
  auto const data = Layer::Read(MemReader(file.data(), file.size()));
  TEST_EQUAL(data.m_points.size(), 3, ());
  TEST_EQUAL(data.m_points[0].m_name, "Einstieg", ());
  TEST_EQUAL(data.m_points[1].m_label, "12 km/h", ());
  TEST_EQUAL(data.m_points[1].m_sign, 21, ());
  TEST_EQUAL(data.m_points[2].m_info, "waterway=weir", ());
  TEST_EQUAL(data.m_points[0].m_untilZoom, 16, ());
  TEST_EQUAL(data.m_lines.size(), 1, ());
  TEST_EQUAL(data.m_lines[0].m_grade, 3, ());
  TEST_EQUAL(data.m_lines[0].m_points.size(), 2, ());
  TEST(data.m_lines[0].m_rect.IsPointInside(mercator::FromLatLon(47.05, 11.05)), ());
}

UNIT_TEST(WatersportLayer_SelectsByZoomAndArea)
{
  auto const file = MakeFile();
  auto const data = Layer::Read(MemReader(file.data(), file.size()));
  auto const rect = Around(52.5, 13.45, 20000);

  auto const names = [&](int zoom)
  {
    std::vector<std::string> result;
    for (auto const i : Layer::SelectPoints(data, rect, zoom, 100))
      result.push_back(data.m_points[i].m_osmId);
    return result;
  };
  TEST_EQUAL(names(10), std::vector<std::string>(), ());
  TEST_EQUAL(names(12), std::vector<std::string>({"n2", "n1"}), ());
  TEST_EQUAL(names(13), std::vector<std::string>({"n2", "n3", "n1"}), ());
  // From z16 the maps show the access point.
  TEST_EQUAL(names(16), std::vector<std::string>({"n3", "n1"}), ());
  // Elsewhere nothing.
  TEST(Layer::SelectPoints(data, Around(48.0, 11.0, 20000), 16, 100).empty(), ());
}

UNIT_TEST(WatersportLayer_KeepsTheImportantPlaces)
{
  auto const file = MakeFile();
  auto const data = Layer::Read(MemReader(file.data(), file.size()));
  auto const selected = Layer::SelectPoints(data, Around(52.5, 13.45, 20000), 13, 2);
  TEST_EQUAL(selected.size(), 2, ());
  // The weir and the access point stay, the board goes.
  for (auto const i : selected)
    TEST_NOT_EQUAL(data.m_points[i].m_type, Layer::PointType::Notice, ());
}

UNIT_TEST(WatersportLayer_SymbolNames)
{
  TEST_EQUAL(Layer::GetSymbolName(Layer::PointType::Access, 12), "trek-canoe-s", ());
  TEST_EQUAL(Layer::GetSymbolName(Layer::PointType::Access, 15), "trek-canoe-m", ());
  TEST_EQUAL(Layer::GetSymbolName(Layer::PointType::BuoyRed, 15), "ws-buoy-red-s", ());
  TEST_EQUAL(Layer::GetSymbolName(Layer::PointType::BuoyRed, 16), "ws-buoy-red-m", ());
  TEST_EQUAL(Layer::GetSymbolName(Layer::PointType::Notice, 13), "ws-notice-s", ());
  TEST_EQUAL(Layer::GetSymbolName(Layer::PointType::Notice, 16, 21), "ws-sign-speed-m", ());
  TEST_EQUAL(Layer::GetSymbolName(Layer::PointType::Light, 16), "ws-light-m", ());
}

UNIT_TEST(WatersportMark_HidesWhereTheMapsShowThePlace)
{
  Layer::Point point;
  point.m_type = Layer::PointType::Access;
  point.m_minZoom = 11;
  point.m_untilZoom = 16;
  point.m_label = "x";
  WatersportMark mark(m2::PointD(0, 0));
  mark.Set(7, point);
  TEST_EQUAL(mark.GetPlaceIndex(), 7, ());
  TEST_EQUAL(mark.GetMinZoom(), 11, ());
  auto const symbols = mark.GetSymbolNames();
  TEST_EQUAL(*symbols, (df::UserPointMark::SymbolNameZoomInfo{{11, "trek-canoe-s"}, {15, "trek-canoe-m"}, {16, ""}}),
             ());
  // The maps show the name there.
  TEST(mark.GetTitleDecl() == nullptr, ());

  point.m_type = Layer::PointType::Km;
  point.m_untilZoom = 0;
  mark.Set(8, point);
  TEST(mark.GetTitleDecl() != nullptr, ());
}

UNIT_TEST(Watersport_StyleSwitch)
{
  auto const selector = drule::ParseSelector("watersport");
  TEST(selector, ());
  drule::SetWatersportEnabled(false);
  TEST(!drule::IsWatersportEnabled(), ());
  drule::SetWatersportEnabled(true);
  TEST(drule::IsWatersportEnabled(), ());
  drule::SetWatersportEnabled(false);
}
using df::test_support::VisualParamsFixture;
UNIT_CLASS_TEST(VisualParamsFixture, WatersportLayer_PutsMarksOnTheMap)
{
  BookmarkManager bm({[]() -> StringsBundle const &
  {
    static StringsBundle const bundle;
    return bundle;
  }, static_cast<BookmarkManager::Callbacks::GetSeacrhAPIFn>(nullptr),
                      static_cast<BookmarkManager::Callbacks::CreatedBookmarksCallback>(nullptr),
                      static_cast<BookmarkManager::Callbacks::UpdatedBookmarksCallback>(nullptr),
                      static_cast<BookmarkManager::Callbacks::DeletedBookmarksCallback>(nullptr),
                      static_cast<BookmarkManager::Callbacks::AttachedBookmarksCallback>(nullptr),
                      static_cast<BookmarkManager::Callbacks::DetachedBookmarksCallback>(nullptr)});
  df::DrapeApi drapeApi;
  Layer layer(drapeApi);
  layer.SetBookmarkManager(&bm);
  auto const file = MakeFile();
  MemReader reader(file.data(), file.size());
  layer.SetData(Layer::Read(reader));
  ScreenBase screen;
  screen.SetFromRect(m2::AnyRectD(Around(52.5, 13.45, 20000)));
  layer.SetViewport(screen);
  layer.SetEnabled(true);
  // The weir and the access point; river kilometers come from z13.
  TEST_EQUAL(bm.GetUserMarkIds(UserMark::Type::WATERSPORT).size(), 2, ());
  layer.SetEnabled(false);
  TEST_EQUAL(bm.GetUserMarkIds(UserMark::Type::WATERSPORT).size(), 0, ());
}
}  // namespace watersport_layer_tests
