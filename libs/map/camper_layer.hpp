#pragma once

#include "map/user_mark.hpp"

#include "geometry/point2d.hpp"
#include "geometry/rect2d.hpp"
#include "geometry/screenbase.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string_view>
#include <vector>

class BookmarkManager;
class Reader;

/// Maps&Fly: the camper sites of the "Wohnmobil" layer from far out. The maps keep tourism=caravan_site only from
/// zoom 13 on, so the sites come from an OpenStreetMap file of their own (tools/python/camper_sites.py), packed into
/// the APK. Sites whose symbols would overlap are one bigger symbol with their number. From kMapZoom on the camper
/// map style shows the sites of the maps, with their place pages.
class CamperLayer
{
public:
  static std::string_view constexpr kFileName = "camper_sites.bin";

  /// Like the fuel stations of the vehicle style a few zooms later: a country at a glance.
  static int constexpr kMinZoom = 8;
  static int constexpr kMapZoom = 13;
  /// Sites closer than this on the screen are one symbol: the small camper icon is 17 dp wide.
  static double constexpr kClusterDistanceDp = 24.0;
  static size_t constexpr kMaxMarks = 1500;

  struct Cluster
  {
    m2::PointD m_point;
    uint32_t m_count = 0;
  };

  /// Reads the file written by tools/python/camper_sites.py; throws on a bad header.
  static std::vector<m2::PointD> Read(Reader const & reader);
  /// The sites as symbols that keep |distance| (in mercator) apart: each site joins the nearest symbol within it,
  /// shown at the mean of its sites.
  static std::vector<Cluster> MakeClusters(std::vector<m2::PointD> const & sites, double distance);

  void SetBookmarkManager(BookmarkManager * bmManager) { m_bmManager = bmManager; }
  /// Reads the file on the first enabling.
  void SetEnabled(bool enabled);
  bool IsEnabled() const { return m_enabled; }
  void SetSites(std::vector<m2::PointD> && sites);
  void SetViewport(ScreenBase const & screen);

private:
  void Redraw();
  void Clear();

  BookmarkManager * m_bmManager = nullptr;
  bool m_enabled = false;
  bool m_loaded = false;
  std::vector<m2::PointD> m_sites;
  /// All of Europe per zoom, made at the first look on a zoom, so the symbols stay the same while panning.
  std::map<int, std::vector<Cluster>> m_clusters;
  std::optional<ScreenBase> m_screen;

  std::optional<int> m_drawnZoom;
  m2::RectD m_drawnRect;
};

/// A camper site, or the symbol of several, of CamperLayer. A tap zooms in.
class CamperMark : public UserMark
{
public:
  CamperMark(m2::PointD const & ptOrg);

  void SetCount(uint32_t count);
  uint32_t GetCount() const { return m_count; }

  drape_ptr<SymbolNameZoomInfo> GetSymbolNames() const override;
  drape_ptr<TitlesInfo> GetTitleDecl() const override;
  bool SymbolIsPOI() const override { return true; }
  bool IsSymbolSelectable() const override { return true; }
  // The overlay layer takes part in the displacement, see WatersportMark.
  df::DepthLayer GetDepthLayer() const override { return df::DepthLayer::OverlayLayer; }

private:
  uint32_t m_count = 1;
};
