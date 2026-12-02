#pragma once

#include "indexer/feature_decl.hpp"

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>

namespace df
{
/// Maps&Fly: map features with an own note or a thumb, drawn with a yellow rim and a thumb badge. Set from the
/// UI thread, read by the tile readers.
class PoiDecorations
{
public:
  enum Flags : uint8_t
  {
    kHasText = 1,
    kThumbUp = 2,
    kThumbDown = 4,
  };
  using Map = std::map<FeatureID, uint8_t>;

  static PoiDecorations & Instance();

  void Set(Map && decorations);
  /// The decorations at the time of the call, unchanged by later calls of Set.
  std::shared_ptr<Map const> Get() const;

private:
  mutable std::mutex m_mutex;
  std::shared_ptr<Map const> m_decorations = std::make_shared<Map const>();
};
}  // namespace df
