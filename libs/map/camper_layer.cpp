#include "map/camper_layer.hpp"

#include "map/bookmark_manager.hpp"

#include "drape_frontend/visual_params.hpp"

#include "indexer/scales.hpp"

#include "platform/platform.hpp"

#include "coding/reader.hpp"

#include "geometry/mercator.hpp"

#include "base/logging.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>

namespace camper_layer
{
uint32_t constexpr kMagic = 0x31504D43;  // "CMP1"

int GetZoom(ScreenBase const & screen)
{
  return static_cast<int>(df::GetZoomLevel(screen.GetScale()));
}
}  // namespace camper_layer

// static
std::vector<m2::PointD> CamperLayer::Read(Reader const & reader)
{
  ReaderSource<ReaderPtr<Reader>> src(ReaderPtr<Reader>(reader.CreateSubReader(0, reader.Size())));
  CHECK_EQUAL(ReadPrimitiveFromSource<uint32_t>(src), camper_layer::kMagic, ("Not a camper sites file"));
  auto const count = ReadPrimitiveFromSource<uint32_t>(src);
  std::vector<m2::PointD> sites;
  sites.reserve(count);
  for (uint32_t i = 0; i < count; ++i)
  {
    auto const lat = ReadPrimitiveFromSource<int32_t>(src);
    auto const lon = ReadPrimitiveFromSource<int32_t>(src);
    sites.push_back(mercator::FromLatLon(lat * 1e-7, lon * 1e-7));
  }
  return sites;
}

// static
std::vector<CamperLayer::Cluster> CamperLayer::MakeClusters(std::vector<m2::PointD> const & sites, double distance)
{
  ASSERT_GREATER(distance, 0, ());
  auto const cell = [distance](m2::PointD const & p, int dx, int dy)
  {
    auto const cx = static_cast<int64_t>(std::floor(p.x / distance)) + dx;
    auto const cy = static_cast<int64_t>(std::floor(p.y / distance)) + dy;
    return (static_cast<uint64_t>(cx) << 32) ^ static_cast<uint32_t>(cy);
  };

  // Clusters by the cell of their first site, compared with that site.
  std::vector<Cluster> clusters;
  std::vector<m2::PointD> firsts;
  std::vector<m2::PointD> sums;
  std::unordered_map<uint64_t, std::vector<size_t>> grid;
  for (auto const & site : sites)
  {
    std::optional<size_t> target;
    double bestSqr = distance * distance;
    for (int dx = -1; dx <= 1; ++dx)
    {
      for (int dy = -1; dy <= 1; ++dy)
      {
        auto const it = grid.find(cell(site, dx, dy));
        if (it == grid.end())
          continue;
        for (size_t const c : it->second)
        {
          double const sqr = firsts[c].SquaredLength(site);
          if (sqr < bestSqr)
          {
            bestSqr = sqr;
            target = c;
          }
        }
      }
    }
    if (!target)
    {
      target = clusters.size();
      grid[cell(site, 0, 0)].push_back(*target);
      clusters.emplace_back();
      firsts.push_back(site);
      sums.emplace_back(0, 0);
    }
    ++clusters[*target].m_count;
    sums[*target] += site;
  }
  for (size_t c = 0; c < clusters.size(); ++c)
    clusters[c].m_point = sums[c] / static_cast<double>(clusters[c].m_count);
  return clusters;
}

void CamperLayer::SetEnabled(bool enabled)
{
  if (m_enabled == enabled)
    return;
  m_enabled = enabled;
  if (m_enabled && !m_loaded)
  {
    m_loaded = true;
    try
    {
      m_sites = Read(*GetPlatform().GetReader(std::string(kFileName)));
      LOG(LINFO, ("Camper sites:", m_sites.size()));
    }
    catch (RootException const & e)
    {
      LOG(LWARNING, ("No camper sites file:", e.Msg()));
    }
  }
  Redraw();
}

void CamperLayer::SetSites(std::vector<m2::PointD> && sites)
{
  m_sites = std::move(sites);
  m_loaded = true;
  m_clusters.clear();
  Redraw();
}

void CamperLayer::SetViewport(ScreenBase const & screen)
{
  m_screen = screen;
  if (!m_enabled)
    return;
  if (camper_layer::GetZoom(screen) != m_drawnZoom || !m_drawnRect.IsRectInside(screen.ClipRect()))
    Redraw();
}

void CamperLayer::Clear()
{
  if (m_bmManager && m_drawnZoom)
    m_bmManager->GetEditSession().ClearGroup(UserMark::Type::CAMPER);
  m_drawnZoom.reset();
}

void CamperLayer::Redraw()
{
  if (!m_enabled || !m_screen || !m_bmManager)
  {
    Clear();
    return;
  }

  int const zoom = camper_layer::GetZoom(*m_screen);
  if (zoom < kMinZoom || zoom >= kMapZoom)
  {
    Clear();
    m_drawnZoom = zoom;
    m_drawnRect = mercator::Bounds::FullRect();
    return;
  }

  auto it = m_clusters.find(zoom);
  if (it == m_clusters.end())
  {
    double const distance = kClusterDistanceDp * df::VisualParams::Instance().GetVisualScale() * m_screen->GetScale();
    it = m_clusters.emplace(zoom, MakeClusters(m_sites, distance)).first;
  }

  m_drawnZoom = zoom;
  m_drawnRect = m_screen->ClipRect();
  m_drawnRect.Scale(3.0);

  auto es = m_bmManager->GetEditSession();
  es.ClearGroup(UserMark::Type::CAMPER);
  size_t count = 0;
  for (auto const & cluster : it->second)
  {
    if (!m_drawnRect.IsPointInside(cluster.m_point))
      continue;
    if (++count > kMaxMarks)
      break;
    es.CreateUserMark<CamperMark>(cluster.m_point)->SetCount(cluster.m_count);
  }
}

CamperMark::CamperMark(m2::PointD const & ptOrg) : UserMark(ptOrg, UserMark::Type::CAMPER) {}

void CamperMark::SetCount(uint32_t count)
{
  SetDirty();
  m_count = count;
}

drape_ptr<df::UserPointMark::SymbolNameZoomInfo> CamperMark::GetSymbolNames() const
{
  auto symbols = make_unique_dp<SymbolNameZoomInfo>();
  // A symbol of several sites is the bigger icon. The layer takes the marks away from kMapZoom on: an empty
  // symbol name there would keep the number.
  symbols->emplace(1, m_count > 1 ? "camper-caravan-m" : "camper-caravan-s");
  return symbols;
}

drape_ptr<df::UserPointMark::TitlesInfo> CamperMark::GetTitleDecl() const
{
  if (m_count <= 1)
    return nullptr;
  dp::TitleDecl title;
  title.m_primaryText = std::to_string(m_count);
  title.m_forceNoWrap = true;
  title.m_anchor = dp::Left;
  title.m_primaryOffset.x = 1;
  title.m_primaryTextFont.m_color = dp::Color(13, 71, 161, 255);
  title.m_primaryTextFont.m_outlineColor = dp::Color::White();
  title.m_primaryTextFont.m_size = 12;
  auto titles = make_unique_dp<TitlesInfo>();
  titles->push_back(std::move(title));
  return titles;
}
