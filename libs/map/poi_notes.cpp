#include "map/poi_notes.hpp"

#include "indexer/classificator.hpp"
#include "indexer/data_source.hpp"
#include "indexer/feature.hpp"
#include "indexer/feature_algo.hpp"
#include "indexer/feature_data.hpp"
#include "indexer/scales.hpp"

#include "platform/country_file.hpp"

#include "coding/file_writer.hpp"
#include "coding/internal/file_data.hpp"

#include "geometry/mercator.hpp"

#include "base/logging.hpp"

#include <algorithm>
#include <fstream>
#include <limits>
#include <sstream>

#include <glaze/json.hpp>

namespace poi_notes_json
{
struct EntryJson
{
  std::string site;
  std::string mwm;
  int64_t version = 0;
  uint32_t index = 0;
  double lat = 0;
  double lon = 0;
  std::string type;
  std::string name;
  std::string text;
  int thumb = 0;
};
}  // namespace poi_notes_json

namespace
{
// Where a feature of an older map version is looked for.
double constexpr kSearchRadiusMeters = 50;

PoiNotes::Thumb ToThumb(int value)
{
  return value > 0 ? PoiNotes::Thumb::Up : value < 0 ? PoiNotes::Thumb::Down : PoiNotes::Thumb::None;
}
}  // namespace

// static
uint8_t PoiNotes::GetFlags(Note const & note)
{
  uint8_t flags = note.m_text.empty() ? 0 : kHasText;
  if (note.m_thumb == Thumb::Up)
    flags |= kThumbUp;
  else if (note.m_thumb == Thumb::Down)
    flags |= kThumbDown;
  return flags;
}

PoiNotes::PoiNotes(std::string path) : m_path(std::move(path)) {}

void PoiNotes::Load()
{
  if (m_path.empty())
    return;
  std::ifstream in(m_path);
  if (!in)
    return;
  std::stringstream buffer;
  buffer << in.rdbuf();
  m_entries = Deserialize(buffer.str());
  m_features.assign(m_entries.size(), {});
}

void PoiNotes::Save() const
{
  if (m_path.empty())
    return;
  // Written next to the file and moved over it, so that a crash keeps the old notes.
  std::string const tmp = m_path + ".tmp";
  try
  {
    std::string const data = Serialize(m_entries);
    {
      FileWriter writer(tmp);
      writer.Write(data.data(), data.size());
    }
    if (!base::RenameFileX(tmp, m_path))
      LOG(LERROR, ("Can't replace the point notes", m_path));
  }
  catch (RootException const & e)
  {
    LOG(LERROR, ("Can't save the point notes", m_path, e.Msg()));
  }
}

PoiNotes::Entry * PoiNotes::FindFeature(FeatureID const & id)
{
  return const_cast<Entry *>(std::as_const(*this).FindFeature(id));
}

PoiNotes::Entry const * PoiNotes::FindFeature(FeatureID const & id) const
{
  if (!id.IsValid())
    return nullptr;
  for (size_t i = 0; i < m_entries.size(); ++i)
    if (m_features[i] == id)
      return &m_entries[i];
  return nullptr;
}

PoiNotes::Note PoiNotes::GetFeatureNote(FeatureID const & id) const
{
  auto const * entry = FindFeature(id);
  return entry ? entry->m_note : Note{};
}

void PoiNotes::SetFeatureNote(FeatureID const & id, ms::LatLon const & latLon, std::string const & type,
                              std::string const & name, Note const & note)
{
  ASSERT(id.IsValid(), ());
  if (auto * entry = FindFeature(id))
  {
    if (note.IsEmpty())
    {
      auto const i = entry - m_entries.data();
      m_entries.erase(m_entries.begin() + i);
      m_features.erase(m_features.begin() + i);
    }
    else
    {
      entry->m_note = note;
    }
  }
  else
  {
    if (note.IsEmpty())
      return;
    Entry e;
    e.m_mwmName = id.GetMwmName();
    e.m_mwmVersion = id.GetMwmVersion();
    e.m_index = id.m_index;
    e.m_latLon = latLon;
    e.m_type = type;
    e.m_name = name;
    e.m_note = note;
    m_entries.push_back(std::move(e));
    m_features.push_back(id);
  }
  Save();
}

PoiNotes::Note PoiNotes::GetSiteNote(std::string const & siteId) const
{
  for (auto const & e : m_entries)
    if (!e.m_siteId.empty() && e.m_siteId == siteId)
      return e.m_note;
  return {};
}

void PoiNotes::SetSiteNote(std::string const & siteId, ms::LatLon const & latLon, std::string const & name,
                           Note const & note)
{
  ASSERT(!siteId.empty(), ());
  auto const it =
      std::find_if(m_entries.begin(), m_entries.end(), [&](Entry const & e) { return e.m_siteId == siteId; });
  if (it == m_entries.end())
  {
    if (note.IsEmpty())
      return;
    Entry e;
    e.m_siteId = siteId;
    e.m_latLon = latLon;
    e.m_name = name;
    e.m_note = note;
    m_entries.push_back(std::move(e));
    m_features.emplace_back();
  }
  else if (note.IsEmpty())
  {
    m_features.erase(m_features.begin() + (it - m_entries.begin()));
    m_entries.erase(it);
  }
  else
  {
    it->m_note = note;
  }
  Save();
}

// static
std::pair<std::string, std::string> PoiNotes::Describe(FeatureType & ft)
{
  feature::TypesHolder const types(ft);
  return {classif().GetReadableObjectName(types.GetBestType()), std::string(ft.GetDefaultName())};
}

void PoiNotes::Resolve(DataSource const & dataSource)
{
  m_features.assign(m_entries.size(), {});
  bool moved = false;
  for (size_t i = 0; i < m_entries.size(); ++i)
  {
    auto & e = m_entries[i];
    if (!e.m_siteId.empty())
      continue;

    auto const mwmId = dataSource.GetMwmIdByCountryFile(platform::CountryFile(e.m_mwmName));
    if (mwmId.IsAlive() && mwmId.GetInfo()->GetVersion() == e.m_mwmVersion)
    {
      m_features[i] = FeatureID(mwmId, e.m_index);
      continue;
    }

    // Another map version: the nearest feature of the same type and name.
    m2::PointD const center = mercator::FromLatLon(e.m_latLon);
    auto const rect = mercator::RectByCenterXYAndSizeInMeters(center, 2 * kSearchRadiusMeters);
    double bestDistance = std::numeric_limits<double>::max();
    FeatureID best;
    dataSource.ForEachInRect([&](FeatureType & ft)
    {
      if (Describe(ft) != std::make_pair(e.m_type, e.m_name))
        return;
      double const d = feature::GetCenter(ft).SquaredLength(center);
      if (d < bestDistance)
      {
        bestDistance = d;
        best = ft.GetID();
      }
    }, rect, scales::GetUpperScale());
    if (!best.IsValid())
      continue;
    // Another feature may already have this note, e.g. two versions of a map side by side.
    if (std::find(m_features.begin(), m_features.end(), best) != m_features.end())
      continue;
    m_features[i] = best;
    e.m_mwmName = best.GetMwmName();
    e.m_mwmVersion = best.GetMwmVersion();
    e.m_index = best.m_index;
    moved = true;
  }
  if (moved)
    Save();
}

std::map<FeatureID, uint8_t> PoiNotes::GetFeatureFlags() const
{
  std::map<FeatureID, uint8_t> flags;
  for (size_t i = 0; i < m_entries.size(); ++i)
    if (m_features[i].IsValid())
      flags[m_features[i]] = GetFlags(m_entries[i].m_note);
  return flags;
}

std::map<std::string, uint8_t> PoiNotes::GetSiteFlags() const
{
  std::map<std::string, uint8_t> flags;
  for (auto const & e : m_entries)
    if (!e.m_siteId.empty())
      flags[e.m_siteId] = GetFlags(e.m_note);
  return flags;
}

// static
std::string PoiNotes::Serialize(std::vector<Entry> const & entries)
{
  std::vector<poi_notes_json::EntryJson> json;
  json.reserve(entries.size());
  for (auto const & e : entries)
  {
    json.push_back({.site = e.m_siteId,
                    .mwm = e.m_mwmName,
                    .version = e.m_mwmVersion,
                    .index = e.m_index,
                    .lat = e.m_latLon.m_lat,
                    .lon = e.m_latLon.m_lon,
                    .type = e.m_type,
                    .name = e.m_name,
                    .text = e.m_note.m_text,
                    .thumb = static_cast<int>(e.m_note.m_thumb)});
  }
  std::string buffer;
  if (auto const error = glz::write<glz::opts{.prettify = true}>(json, buffer); error)
    MYTHROW(RootException, (glz::format_error(error)));
  return buffer;
}

// static
std::vector<PoiNotes::Entry> PoiNotes::Deserialize(std::string const & data)
{
  std::vector<poi_notes_json::EntryJson> json;
  glz::opts constexpr opts{.error_on_unknown_keys = false, .error_on_missing_keys = false};
  if (auto const error = glz::read<opts>(json, data); error)
  {
    LOG(LWARNING, ("Can't read the point notes", glz::format_error(error, data)));
    return {};
  }
  std::vector<Entry> entries;
  entries.reserve(json.size());
  for (auto const & j : json)
  {
    Entry e;
    e.m_siteId = j.site;
    e.m_mwmName = j.mwm;
    e.m_mwmVersion = j.version;
    e.m_index = j.index;
    e.m_latLon = {j.lat, j.lon};
    e.m_type = j.type;
    e.m_name = j.name;
    e.m_note = {j.text, ToThumb(j.thumb)};
    if (!e.m_note.IsEmpty())
      entries.push_back(std::move(e));
  }
  return entries;
}

std::string DebugPrint(PoiNotes::Thumb thumb)
{
  switch (thumb)
  {
  case PoiNotes::Thumb::Down: return "Down";
  case PoiNotes::Thumb::None: return "None";
  case PoiNotes::Thumb::Up: return "Up";
  }
  UNREACHABLE();
}

std::string DebugPrint(PoiNotes::Note const & note)
{
  return "Note{" + note.m_text + ", " + DebugPrint(note.m_thumb) + "}";
}
