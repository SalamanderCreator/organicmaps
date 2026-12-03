#include "map/watersport_layer.hpp"

#include "map/bookmark_manager.hpp"

#include "drape_frontend/drape_api.hpp"
#include "drape_frontend/visual_params.hpp"

#include "indexer/scales.hpp"

#include "platform/platform.hpp"

#include "coding/reader.hpp"

#include "geometry/mercator.hpp"

#include "base/assert.hpp"
#include "base/logging.hpp"

#include <algorithm>
#include <array>
#include <map>

namespace watersport_layer
{
uint32_t constexpr kMagic = 0x32505357;  // "WSP2"

int GetZoom(ScreenBase const & screen)
{
  return static_cast<int>(df::GetZoomLevel(screen.GetScale()));
}

std::string ReadString(ReaderSource<ReaderPtr<Reader>> & src)
{
  auto const size = ReadPrimitiveFromSource<uint16_t>(src);
  std::string s(size, '\0');
  src.Read(s.data(), size);
  return s;
}

m2::PointD ReadPoint(ReaderSource<ReaderPtr<Reader>> & src)
{
  auto const lat = ReadPrimitiveFromSource<int32_t>(src);
  auto const lon = ReadPrimitiveFromSource<int32_t>(src);
  return mercator::FromLatLon(lat * 1e-7, lon * 1e-7);
}

// The notice boards by their sign in the file, as SIGNS in tools/python/watersport.py; 0 is none. Boards with
// a value (a limit, the speed or the radio channel) have it written on them, moved down below "VHF" and away
// from the triangles of the limits.
struct Sign
{
  enum class Text : uint8_t
  {
    None,
    Black,
    White
  };
  std::string_view m_symbol;
  Text m_text;
  float m_textOffsetY;
};
std::array<Sign, 68> constexpr kSigns = {{
    {"", Sign::Text::None, 0},
    {"ws-sign-no-entry", Sign::Text::None, 0},
    {"ws-sign-no-overtaking", Sign::Text::None, 0},
    {"ws-sign-no-meeting", Sign::Text::None, 0},
    {"ws-sign-no-berthing", Sign::Text::None, 0},
    {"ws-sign-no-berthing-limit", Sign::Text::Black, 0},
    {"ws-sign-no-anchoring", Sign::Text::None, 0},
    {"ws-sign-no-mooring", Sign::Text::None, 0},
    {"ws-sign-no-turning", Sign::Text::None, 0},
    {"ws-sign-no-wash", Sign::Text::None, 0},
    {"ws-sign-no-passage-left", Sign::Text::None, 0},
    {"ws-sign-no-passage-right", Sign::Text::None, 0},
    {"ws-sign-no-motor", Sign::Text::None, 0},
    {"ws-sign-no-sport", Sign::Text::None, 0},
    {"ws-sign-no-waterski", Sign::Text::None, 0},
    {"ws-sign-no-sailing", Sign::Text::None, 0},
    {"ws-sign-no-rowing", Sign::Text::None, 0},
    {"ws-sign-no-sailboard", Sign::Text::None, 0},
    {"ws-sign-no-speed", Sign::Text::None, 0},
    {"ws-sign-no-launching", Sign::Text::None, 0},
    {"ws-sign-no-waterbike", Sign::Text::None, 0},
    {"ws-sign-no-swimming", Sign::Text::None, 0},
    {"ws-sign-move-left", Sign::Text::None, 0},
    {"ws-sign-move-right", Sign::Text::None, 0},
    {"ws-sign-bend-left", Sign::Text::None, 0},
    {"ws-sign-bend-right", Sign::Text::None, 0},
    {"ws-sign-keep-left", Sign::Text::None, 0},
    {"ws-sign-keep-right", Sign::Text::None, 0},
    {"ws-sign-cross-left", Sign::Text::None, 0},
    {"ws-sign-cross-right", Sign::Text::None, 0},
    {"ws-sign-stop", Sign::Text::None, 0},
    {"ws-sign-speed", Sign::Text::Black, 0},
    {"ws-sign-horn", Sign::Text::None, 0},
    {"ws-sign-lookout", Sign::Text::None, 0},
    {"ws-sign-give-way", Sign::Text::None, 0},
    {"ws-sign-radio", Sign::Text::Black, 4},
    {"ws-sign-depth", Sign::Text::Black, -3},
    {"ws-sign-headroom", Sign::Text::Black, 3},
    {"ws-sign-width", Sign::Text::Black, 0},
    {"ws-sign-restrictions", Sign::Text::None, 0},
    {"ws-sign-distance", Sign::Text::Black, 0},
    {"ws-sign-recommend", Sign::Text::None, 0},
    {"ws-sign-entry", Sign::Text::None, 0},
    {"ws-sign-cable", Sign::Text::None, 0},
    {"ws-sign-weir", Sign::Text::None, 0},
    {"ws-sign-ferry", Sign::Text::None, 0},
    {"ws-sign-berthing", Sign::Text::None, 0},
    {"ws-sign-berthing-limit", Sign::Text::White, 0},
    {"ws-sign-berthing-limits", Sign::Text::White, 0},
    {"ws-sign-rafting", Sign::Text::White, 0},
    {"ws-sign-anchoring", Sign::Text::None, 0},
    {"ws-sign-mooring", Sign::Text::None, 0},
    {"ws-sign-turning", Sign::Text::None, 0},
    {"ws-sign-junction", Sign::Text::None, 0},
    {"ws-sign-prohibition-ends", Sign::Text::None, 0},
    {"ws-sign-water", Sign::Text::None, 0},
    {"ws-sign-phone", Sign::Text::None, 0},
    {"ws-sign-motor", Sign::Text::None, 0},
    {"ws-sign-sport", Sign::Text::None, 0},
    {"ws-sign-waterski", Sign::Text::None, 0},
    {"ws-sign-sailing", Sign::Text::None, 0},
    {"ws-sign-rowing", Sign::Text::None, 0},
    {"ws-sign-sailboard", Sign::Text::None, 0},
    {"ws-sign-speed-ok", Sign::Text::None, 0},
    {"ws-sign-launching", Sign::Text::None, 0},
    {"ws-sign-waterbike", Sign::Text::None, 0},
    {"ws-sign-swimming", Sign::Text::None, 0},
    {"ws-sign-radio-info", Sign::Text::White, 4},
}};

// Place types in the order they keep their place on a crowded screen.
std::array<WatersportLayer::PointType, 21> constexpr kImportance = {
    WatersportLayer::PointType::Closed,     WatersportLayer::PointType::Weir,
    WatersportLayer::PointType::Dam,        WatersportLayer::PointType::Lock,
    WatersportLayer::PointType::Rapids,     WatersportLayer::PointType::Portage,
    WatersportLayer::PointType::Access,     WatersportLayer::PointType::Rest,
    WatersportLayer::PointType::Clearance,  WatersportLayer::PointType::Slipway,
    WatersportLayer::PointType::Rental,     WatersportLayer::PointType::Club,
    WatersportLayer::PointType::Notice,     WatersportLayer::PointType::Km,
    WatersportLayer::PointType::BuoyDanger, WatersportLayer::PointType::BuoyCardinal,
    WatersportLayer::PointType::BuoyRed,    WatersportLayer::PointType::BuoyGreen,
    WatersportLayer::PointType::BuoySafe,   WatersportLayer::PointType::BuoyYellow,
    WatersportLayer::PointType::Light};
static_assert(kImportance.size() == static_cast<size_t>(WatersportLayer::PointType::Count));

int GetImportance(WatersportLayer::PointType type)
{
  return static_cast<int>(std::find(kImportance.begin(), kImportance.end(), type) - kImportance.begin());
}

struct LineStyle
{
  dp::Color m_color;
  float m_width;
  bool m_dashed;
};

// Whitewater by grade: I-II blue, III yellow, IV orange, V-VI red; unknown grades gray.
dp::Color GradeColor(uint8_t grade)
{
  switch (grade)
  {
  case 1:
  case 2: return dp::Color(30, 136, 229, 200);
  case 3: return dp::Color(253, 216, 53, 220);
  case 4: return dp::Color(251, 140, 0, 220);
  case 5:
  case 6: return dp::Color(211, 47, 47, 220);
  default: return dp::Color(120, 144, 156, 200);
  }
}

LineStyle GetLineStyle(WatersportLayer::LineType type, uint8_t grade)
{
  using enum WatersportLayer::LineType;
  switch (type)
  {
  case Closed: return {dp::Color(211, 47, 47, 230), 4.0f, true};
  case Portage: return {dp::Color(121, 85, 72, 230), 3.0f, true};
  case Whitewater: return {GradeColor(grade), 6.0f, false};
  case Fairway: return {dp::Color(173, 20, 87, 200), 2.0f, true};
  case Count: break;
  }
  UNREACHABLE();
}

std::vector<double> const kDashes = {10.0, 3.5};
}  // namespace watersport_layer

using namespace watersport_layer;

// static
WatersportLayer::Data WatersportLayer::Read(Reader const & reader)
{
  ReaderSource<ReaderPtr<Reader>> src(ReaderPtr<Reader>(reader.CreateSubReader(0, reader.Size())));
  CHECK_EQUAL(ReadPrimitiveFromSource<uint32_t>(src), kMagic, ("Not a watersport file"));

  Data data;
  auto const pointsCount = ReadPrimitiveFromSource<uint32_t>(src);
  data.m_points.resize(pointsCount);
  for (auto & p : data.m_points)
  {
    auto const type = ReadPrimitiveFromSource<uint8_t>(src);
    CHECK_LESS(type, static_cast<uint8_t>(PointType::Count), ());
    p.m_type = static_cast<PointType>(type);
    p.m_minZoom = ReadPrimitiveFromSource<uint8_t>(src);
    p.m_untilZoom = ReadPrimitiveFromSource<uint8_t>(src);
    p.m_sign = ReadPrimitiveFromSource<uint8_t>(src);
    CHECK_LESS(p.m_sign, kSigns.size(), ());
    p.m_point = ReadPoint(src);
    p.m_name = ReadString(src);
    p.m_label = ReadString(src);
    p.m_info = ReadString(src);
    p.m_osmId = ReadString(src);
  }
  std::sort(data.m_points.begin(), data.m_points.end(),
            [](Point const & a, Point const & b) { return a.m_point.x < b.m_point.x; });

  auto const linesCount = ReadPrimitiveFromSource<uint32_t>(src);
  data.m_lines.resize(linesCount);
  for (auto & line : data.m_lines)
  {
    auto const type = ReadPrimitiveFromSource<uint8_t>(src);
    CHECK_LESS(type, static_cast<uint8_t>(LineType::Count), ());
    line.m_type = static_cast<LineType>(type);
    line.m_grade = ReadPrimitiveFromSource<uint8_t>(src);
    auto const count = ReadPrimitiveFromSource<uint32_t>(src);
    line.m_points.reserve(count);
    for (uint32_t i = 0; i < count; ++i)
    {
      line.m_points.push_back(ReadPoint(src));
      line.m_rect.Add(line.m_points.back());
    }
  }
  return data;
}

// static
std::string WatersportLayer::GetSymbolName(PointType type, int zoom, uint8_t sign)
{
  using enum PointType;
  bool const medium = zoom >= kMediumIconsZoom;
  std::string_view name;
  bool small = false;
  switch (type)
  {
  case Access: name = "trek-canoe"; break;
  case Rest: name = "ws-rest"; break;
  case Slipway: name = "ws-slipway"; break;
  case Rental: name = "ws-rental"; break;
  case Club: name = "ws-club"; break;
  case Lock: name = "trek-lock"; break;
  case Weir: name = "trek-weir"; break;
  case Dam: name = "trek-dam"; break;
  case Rapids: name = "ws-rapids"; break;
  case Portage: name = "ws-portage"; break;
  case Closed: name = "ws-closed"; break;
  case Km:
    name = "ws-km";
    small = true;
    break;
  case Clearance: name = "ws-clearance"; break;
  case BuoyRed:
    name = "ws-buoy-red";
    small = true;
    break;
  case BuoyGreen:
    name = "ws-buoy-green";
    small = true;
    break;
  case BuoyYellow:
    name = "ws-buoy-yellow";
    small = true;
    break;
  case BuoyCardinal:
    name = "ws-buoy-cardinal";
    small = true;
    break;
  case BuoyDanger:
    name = "ws-buoy-danger";
    small = true;
    break;
  case BuoySafe:
    name = "ws-buoy-safe";
    small = true;
    break;
  case Notice:
    name = sign != 0 ? kSigns[sign].m_symbol : "ws-notice";
    small = true;
    break;
  case Light:
    name = "ws-light";
    small = true;
    break;
  case Count: UNREACHABLE();
  }
  // The small marks get bigger one zoom later.
  bool const big = small ? zoom >= kMediumIconsZoom + 1 : medium;
  return std::string(name) + (big ? "-m" : "-s");
}

// static
std::vector<size_t> WatersportLayer::SelectPoints(Data const & data, m2::RectD const & rect, int zoom, size_t maxCount)
{
  auto const & points = data.m_points;
  auto it = std::lower_bound(points.begin(), points.end(), rect.minX(),
                             [](Point const & p, double x) { return p.m_point.x < x; });
  std::vector<size_t> result;
  for (; it != points.end() && it->m_point.x <= rect.maxX(); ++it)
  {
    if (it->m_point.y < rect.minY() || it->m_point.y > rect.maxY())
      continue;
    if (it->m_minZoom > zoom || (it->m_untilZoom != 0 && zoom >= it->m_untilZoom))
      continue;
    result.push_back(static_cast<size_t>(it - points.begin()));
  }
  if (result.size() > maxCount)
  {
    std::stable_sort(result.begin(), result.end(), [&points](size_t a, size_t b)
    { return GetImportance(points[a].m_type) < GetImportance(points[b].m_type); });
    result.resize(maxCount);
  }
  return result;
}

void WatersportLayer::SetEnabled(bool enabled)
{
  if (m_enabled == enabled)
    return;
  m_enabled = enabled;
  if (m_enabled && !m_loaded)
  {
    m_loaded = true;
    try
    {
      auto data = Read(*GetPlatform().GetReader(std::string(kFileName)));
      LOG(LINFO, ("Watersport places:", data.m_points.size(), "lines:", data.m_lines.size()));
      m_data = std::move(data);
    }
    catch (RootException const & e)
    {
      LOG(LWARNING, ("No watersport file:", e.Msg()));
    }
  }
  m_drawnZoom.reset();
  Redraw();
}

void WatersportLayer::SetData(Data && data)
{
  std::sort(data.m_points.begin(), data.m_points.end(),
            [](Point const & a, Point const & b) { return a.m_point.x < b.m_point.x; });
  m_data = std::move(data);
  m_loaded = true;
  m_drawnZoom.reset();
  Redraw();
}

void WatersportLayer::SetViewport(ScreenBase const & screen)
{
  m_screen = screen;
  if (!m_enabled)
    return;
  bool needsRedraw = watersport_layer::GetZoom(screen) != m_drawnZoom;
  if (!needsRedraw)
  {
    double const scaleRatio = screen.GetScale() / m_drawnScale;
    needsRedraw = !m_drawnRect.IsRectInside(screen.ClipRect()) || scaleRatio < 0.8 || scaleRatio > 1.25;
  }
  if (needsRedraw)
    Redraw();
}

WatersportLayer::Point const * WatersportLayer::GetPoint(uint32_t index) const
{
  return index < m_data.m_points.size() ? &m_data.m_points[index] : nullptr;
}

void WatersportLayer::ClearDrawn()
{
  for (auto const & id : m_drawnLineIds)
    m_drapeApi.RemoveLine(id);
  m_drawnLineIds.clear();
  if (m_bmManager)
    m_bmManager->GetEditSession().ClearGroup(UserMark::Type::WATERSPORT);
  m_drawnZoom.reset();
}

void WatersportLayer::Redraw()
{
  if (!m_enabled || !m_screen)
  {
    ClearDrawn();
    return;
  }

  int const zoom = watersport_layer::GetZoom(*m_screen);
  m_drawnZoom = zoom;
  m_drawnScale = m_screen->GetScale();
  m_drawnRect = m_screen->ClipRect();
  m_drawnRect.Scale(3.0);

  if (m_bmManager)
  {
    auto es = m_bmManager->GetEditSession();
    es.ClearGroup(UserMark::Type::WATERSPORT);
    // Tiles are drawn one zoom closer than the screen at times; the marks know their own zooms.
    for (size_t const i : SelectPoints(m_data, m_drawnRect, zoom + 1, kMaxMarks))
    {
      auto const & point = m_data.m_points[i];
      es.CreateUserMark<WatersportMark>(point.m_point)->Set(static_cast<uint32_t>(i), point);
    }
  }
  DrawLines(zoom);
}

void WatersportLayer::DrawLines(int zoom)
{
  auto const previousIds = std::move(m_drawnLineIds);
  m_drawnLineIds.clear();
  if (zoom >= kLinesZoom)
  {
    // One DrapeApi entry per look, with all its lines around the screen.
    std::map<std::pair<LineType, uint8_t>, std::vector<std::vector<m2::PointD>>> byStyle;
    for (auto const & line : m_data.m_lines)
      if (line.m_points.size() >= 2 && m_drawnRect.IsIntersect(line.m_rect))
        byStyle[{line.m_type, line.m_type == LineType::Whitewater ? line.m_grade : uint8_t{0}}].push_back(
            line.m_points);

    for (auto & [key, lines] : byStyle)
    {
      auto const style = GetLineStyle(key.first, key.second);
      df::DrapeApiLineData data(lines.front(), style.m_color);
      data.Width(style.m_width);
      if (style.m_dashed)
        data.Dashed(kDashes, 1.0 / m_drawnScale);
      lines.erase(lines.begin());
      data.Polylines(std::move(lines));
      std::string const id =
          "watersport-" + std::to_string(static_cast<int>(key.first)) + "-" + std::to_string(key.second);
      m_drapeApi.AddLine(id, data);
      m_drawnLineIds.insert(id);
    }
  }
  for (auto const & id : previousIds)
    if (!m_drawnLineIds.contains(id))
      m_drapeApi.RemoveLine(id);
}

WatersportMark::WatersportMark(m2::PointD const & ptOrg) : UserMark(ptOrg, UserMark::Type::WATERSPORT) {}

void WatersportMark::Set(uint32_t index, WatersportLayer::Point const & point)
{
  SetDirty();
  m_index = index;
  m_type = point.m_type;
  m_sign = point.m_sign;
  m_minZoom = std::max<int>(1, point.m_minZoom);
  m_untilZoom = point.m_untilZoom;
  // Where the maps show the place later, they show its name too.
  m_label = m_untilZoom == 0 ? point.m_label : std::string();
}

drape_ptr<df::UserPointMark::SymbolNameZoomInfo> WatersportMark::GetSymbolNames() const
{
  auto symbols = make_unique_dp<SymbolNameZoomInfo>();
  symbols->emplace(m_minZoom, WatersportLayer::GetSymbolName(m_type, m_minZoom, m_sign));
  for (int zoom = m_minZoom + 1; zoom <= scales::UPPER_STYLE_SCALE; ++zoom)
  {
    auto name = WatersportLayer::GetSymbolName(m_type, zoom, m_sign);
    if (name != symbols->rbegin()->second)
      symbols->emplace(zoom, std::move(name));
  }
  if (m_untilZoom != 0)
  {
    symbols->erase(symbols->lower_bound(m_untilZoom), symbols->end());
    symbols->emplace(m_untilZoom, std::string());
  }
  return symbols;
}

drape_ptr<df::UserPointMark::TitlesInfo> WatersportMark::GetTitleDecl() const
{
  if (m_label.empty())
    return nullptr;
  dp::TitleDecl title;
  title.m_primaryText = m_label;
  title.m_forceNoWrap = true;
  // Not bound to the board: a mark is drawn on several tiles, and an unbound title of one does not take away the
  // board of the other.
  title.m_primaryOptional = true;
  auto const & sign = watersport_layer::kSigns[m_sign];
  if (m_type == WatersportLayer::PointType::Notice && sign.m_text != watersport_layer::Sign::Text::None)
  {
    // On the board, as the real sign has it.
    bool const white = sign.m_text == watersport_layer::Sign::Text::White;
    title.m_anchor = dp::Center;
    title.m_primaryTextFont.m_color = white ? dp::Color::White() : dp::Color::Black();
    title.m_primaryTextFont.m_size = 8;
    title.m_primaryOffset.y = sign.m_textOffsetY;
  }
  else
  {
    title.m_anchor = dp::Left;
    title.m_primaryTextFont.m_color = dp::Color(13, 71, 161, 255);
    title.m_primaryTextFont.m_outlineColor = dp::Color::White();
    title.m_primaryTextFont.m_size = 10;
    title.m_primaryOffset.x = 2;
  }
  auto titles = make_unique_dp<TitlesInfo>();
  titles->push_back(std::move(title));
  return titles;
}

std::string DebugPrint(WatersportLayer::PointType type)
{
  return std::to_string(static_cast<int>(type));
}
