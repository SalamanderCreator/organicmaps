#pragma once

#include "indexer/feature_decl.hpp"

#include "geometry/latlon.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

class DataSource;
class FeatureType;

/// Maps&Fly: own notes and a thumb up or down on map points, kept on the phone and not as bookmarks. A point
/// is a feature of the maps or a paragliding site of the flight layer. Features are kept by their map and
/// index, with their kind, name and place to find them again in a newer version of the map.
class PoiNotes
{
public:
  enum class Thumb : int8_t
  {
    Down = -1,
    None = 0,
    Up = 1
  };

  struct Note
  {
    std::string m_text;
    Thumb m_thumb = Thumb::None;

    bool IsEmpty() const { return m_text.empty() && m_thumb == Thumb::None; }
    bool operator==(Note const &) const = default;
  };

  struct Entry
  {
    /// A flight site, or empty for a map feature.
    std::string m_siteId;
    std::string m_mwmName;
    int64_t m_mwmVersion = 0;
    uint32_t m_index = 0;
    ms::LatLon m_latLon;
    /// The readable classificator type and the default name of the feature.
    std::string m_type;
    std::string m_name;
    Note m_note;
  };

  /// How a point looks on the map: a yellow rim with a text, a green or red thumb badge.
  enum Flags : uint8_t
  {
    kHasText = 1,
    kThumbUp = 2,
    kThumbDown = 4,
  };
  static uint8_t GetFlags(Note const & note);

  /// Without a path nothing is stored, for tests.
  explicit PoiNotes(std::string path = {});

  void Load();

  Note GetFeatureNote(FeatureID const & id) const;
  /// An empty note removes the entry.
  void SetFeatureNote(FeatureID const & id, ms::LatLon const & latLon, std::string const & type,
                      std::string const & name, Note const & note);

  Note GetSiteNote(std::string const & siteId) const;
  void SetSiteNote(std::string const & siteId, ms::LatLon const & latLon, std::string const & name, Note const & note);

  /// Finds the features of the entries among the registered maps. An entry from another version of its map is
  /// looked for nearby by its type and name and then kept with its new index. Saves when entries moved.
  void Resolve(DataSource const & dataSource);

  std::map<FeatureID, uint8_t> GetFeatureFlags() const;
  std::map<std::string, uint8_t> GetSiteFlags() const;

  std::vector<Entry> const & GetEntries() const { return m_entries; }

  static std::string Serialize(std::vector<Entry> const & entries);
  static std::vector<Entry> Deserialize(std::string const & data);

  /// The readable type and the default name of a feature, as kept in an entry.
  static std::pair<std::string, std::string> Describe(FeatureType & ft);

private:
  void Save() const;
  Entry * FindFeature(FeatureID const & id);
  Entry const * FindFeature(FeatureID const & id) const;

  std::string m_path;
  std::vector<Entry> m_entries;
  /// The features of the entries with the same index, when found in the registered maps.
  std::vector<FeatureID> m_features;
};

std::string DebugPrint(PoiNotes::Thumb thumb);
std::string DebugPrint(PoiNotes::Note const & note);
