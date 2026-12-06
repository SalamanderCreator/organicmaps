#pragma once

#include "map/user_mark.hpp"

#include "geometry/point2d.hpp"
#include "geometry/rect2d.hpp"
#include "geometry/screenbase.hpp"

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <vector>

class BookmarkManager;
class Reader;

namespace df
{
class DrapeApi;
}  // namespace df

/// Maps&Fly: the "Wassersport" overlay. Its map style rules (Watersport.mapcss) show what the maps keep; this
/// layer adds the places and lines of its own OpenStreetMap file (tools/python/watersport.py), packed into the
/// APK: what the maps lack (closures, portages, whitewater, river kilometers, clearances, buoys, fairways), and
/// the canoe places further out than the maps keep them. Places are user marks, lines DrapeApi lines, both
/// only around the screen.
class WatersportLayer
{
public:
  static std::string_view constexpr kFileName = "watersport.bin";

  /// Do not change the order: tools/python/watersport.py and WatersportLayer.java use the numbers.
  enum class PointType : uint8_t
  {
    Access = 0,
    Rest,
    Slipway,
    Rental,
    Club,
    Lock,
    Weir,
    Dam,
    Rapids,
    Portage,
    Closed,
    Km,
    Clearance,
    BuoyRed,
    BuoyGreen,
    BuoyYellow,
    BuoyCardinal,
    BuoyDanger,
    BuoySafe,
    Notice,
    Light,
    Count
  };

  enum class LineType : uint8_t
  {
    Closed = 0,
    Portage,
    Whitewater,
    Fairway,
    Count
  };

  struct Point
  {
    m2::PointD m_point;
    PointType m_type = PointType::Access;
    /// Shown from this zoom, and below |m_untilZoom| unless it is 0: there the maps show the place.
    uint8_t m_minZoom = 0;
    uint8_t m_untilZoom = 0;
    /// The look of a notice board (CEVNI sign), 0 for the plain board and the other places.
    uint8_t m_sign = 0;
    std::string m_name;
    /// Drawn next to the icon, e.g. "km 12", "3.2 m" or "III".
    std::string m_label;
    /// The OpenStreetMap tags that tell more, as "key=value" lines, shown on a tap.
    std::string m_info;
    /// "n123", "w123" or "r123".
    std::string m_osmId;
  };

  struct Line
  {
    std::vector<m2::PointD> m_points;
    m2::RectD m_rect;
    LineType m_type = LineType::Closed;
    /// Whitewater grade 1 to 6, 0 if unknown.
    uint8_t m_grade = 0;
  };

  struct Data
  {
    std::vector<Point> m_points;  // Sorted by x.
    std::vector<Line> m_lines;
  };

  /// Reads the file written by tools/python/watersport.py; throws on a bad header.
  static Data Read(Reader const & reader);

  static int constexpr kLinesZoom = 10;
  /// Badges are small further out, medium closer, like the trekking icons.
  static int constexpr kMediumIconsZoom = 15;
  /// At most this many places as user marks, the important types first.
  static size_t constexpr kMaxMarks = 1500;

  /// The skin symbol of a place at |zoom|.
  static std::string GetSymbolName(PointType type, int zoom, uint8_t sign = 0);
  /// Indexes of the places shown in |rect| at |zoom|, at most |maxCount|, important types first.
  static std::vector<size_t> SelectPoints(Data const & data, m2::RectD const & rect, int zoom, size_t maxCount);

  WatersportLayer(df::DrapeApi & drapeApi) : m_drapeApi(drapeApi) {}

  void SetBookmarkManager(BookmarkManager * bmManager) { m_bmManager = bmManager; }
  /// Reads the file on the first enabling.
  void SetEnabled(bool enabled);
  bool IsEnabled() const { return m_enabled; }
  void SetData(Data && data);
  void SetViewport(ScreenBase const & screen);

  Point const * GetPoint(uint32_t index) const;

private:
  void Redraw();
  void DrawLines(int zoom);
  void ClearDrawn();

  df::DrapeApi & m_drapeApi;
  BookmarkManager * m_bmManager = nullptr;
  bool m_enabled = false;
  bool m_loaded = false;
  Data m_data;
  std::optional<ScreenBase> m_screen;

  std::optional<int> m_drawnZoom;
  m2::RectD m_drawnRect;
  double m_drawnScale = 0;
  std::set<std::string> m_drawnLineIds;
};

std::string DebugPrint(WatersportLayer::PointType type);

/// A place of the Wassersport overlay, tapped to show its details.
class WatersportMark : public UserMark
{
public:
  explicit WatersportMark(m2::PointD const & ptOrg);

  void Set(uint32_t index, WatersportLayer::Point const & point);

  uint32_t GetPlaceIndex() const { return m_index; }
  int GetMinZoom() const override { return m_minZoom; }
  drape_ptr<SymbolNameZoomInfo> GetSymbolNames() const override;
  drape_ptr<TitlesInfo> GetTitleDecl() const override;
  bool SymbolIsPOI() const override { return true; }
  // The value on a board ranks below the board, so the board is not displaced by its own value.
  bool HasTitlePriority() const override { return true; }
  bool IsSymbolSelectable() const override { return true; }
  // In the overlay layer, which takes part in the displacement: the overlay handles of a selectable POI mark in
  // the user mark layer are never placed and so never drawn.
  df::DepthLayer GetDepthLayer() const override { return df::DepthLayer::OverlayLayer; }

private:
  uint32_t m_index = 0;
  WatersportLayer::PointType m_type = WatersportLayer::PointType::Access;
  uint8_t m_sign = 0;
  int m_minZoom = 1;
  int m_untilZoom = 0;
  std::string m_label;
};
