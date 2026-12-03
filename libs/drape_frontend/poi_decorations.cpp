#include "drape_frontend/poi_decorations.hpp"

namespace df
{
// static
PoiDecorations & PoiDecorations::Instance()
{
  static PoiDecorations instance;
  return instance;
}

void PoiDecorations::Set(Map && decorations)
{
  auto map = std::make_shared<Map const>(std::move(decorations));
  std::lock_guard lock(m_mutex);
  m_decorations = std::move(map);
}

std::shared_ptr<PoiDecorations::Map const> PoiDecorations::Get() const
{
  std::lock_guard lock(m_mutex);
  return m_decorations;
}
}  // namespace df
