#include "testing/testing.hpp"

#include "map/poi_notes.hpp"

#include "generator/generator_tests_support/test_feature.hpp"
#include "generator/generator_tests_support/test_with_custom_mwms.hpp"

#include "indexer/data_source.hpp"

#include "platform/platform.hpp"
#include "platform/platform_tests_support/scoped_file.hpp"

#include "geometry/mercator.hpp"

#include "base/file_name_utils.hpp"

namespace poi_notes_tests
{
using generator::tests_support::TestMwmBuilder;
using generator::tests_support::TestPOI;
using Note = PoiNotes::Note;
using Thumb = PoiNotes::Thumb;

UNIT_TEST(PoiNotes_Flags)
{
  TEST_EQUAL(PoiNotes::GetFlags({}), 0, ());
  TEST_EQUAL(PoiNotes::GetFlags({"Gutes Wasser", Thumb::None}), PoiNotes::kHasText, ());
  TEST_EQUAL(PoiNotes::GetFlags({"", Thumb::Up}), PoiNotes::kThumbUp, ());
  TEST_EQUAL(PoiNotes::GetFlags({"Laut", Thumb::Down}), PoiNotes::kHasText | PoiNotes::kThumbDown, ());
}

UNIT_TEST(PoiNotes_Sites)
{
  PoiNotes notes;
  TEST(notes.GetSiteNote("pge:1").IsEmpty(), ());

  notes.SetSiteNote("pge:1", {47.5, 11.3}, "Markbachjoch", {"Start nur bis Mittag", Thumb::Up});
  notes.SetSiteNote("pge:2", {47.6, 11.4}, "Kellerjoch", {"", Thumb::Down});
  TEST_EQUAL(notes.GetSiteNote("pge:1"), Note("Start nur bis Mittag", Thumb::Up), ());
  TEST_EQUAL(notes.GetSiteFlags(),
             (std::map<std::string, uint8_t>{{"pge:1", PoiNotes::kHasText | PoiNotes::kThumbUp},
                                             {"pge:2", PoiNotes::kThumbDown}}),
             ());

  // Changed, and removed with an empty note.
  notes.SetSiteNote("pge:1", {47.5, 11.3}, "Markbachjoch", {"", Thumb::Up});
  notes.SetSiteNote("pge:2", {47.6, 11.4}, "Kellerjoch", {});
  TEST_EQUAL(notes.GetEntries().size(), 1, ());
  TEST_EQUAL(notes.GetSiteNote("pge:1"), Note("", Thumb::Up), ());
  TEST(notes.GetSiteNote("pge:2").IsEmpty(), ());
  // Nothing is kept for an empty note of a new site.
  notes.SetSiteNote("pge:3", {47.6, 11.4}, "", {});
  TEST_EQUAL(notes.GetEntries().size(), 1, ());
  TEST(notes.GetFeatureFlags().empty(), ());
}

UNIT_TEST(PoiNotes_Serialization)
{
  PoiNotes::Entry site;
  site.m_siteId = "dhv:12";
  site.m_latLon = {47.1, 11.2};
  site.m_name = "Start \"Süd\"";
  site.m_note = {"Zeile 1\nZeile 2 – äöü", Thumb::Down};
  PoiNotes::Entry feature;
  feature.m_mwmName = "Germany_Bavaria";
  feature.m_mwmVersion = 261115;
  feature.m_index = 4711;
  feature.m_latLon = {48.1, 11.5};
  feature.m_type = "amenity-drinking_water";
  feature.m_note = {"", Thumb::Up};

  auto const entries = PoiNotes::Deserialize(PoiNotes::Serialize({site, feature}));
  TEST_EQUAL(entries.size(), 2, ());
  TEST_EQUAL(entries[0].m_siteId, "dhv:12", ());
  TEST_EQUAL(entries[0].m_name, site.m_name, ());
  TEST_EQUAL(entries[0].m_note, site.m_note, ());
  TEST_ALMOST_EQUAL_ABS(entries[0].m_latLon.m_lat, 47.1, 1e-9, ());
  TEST_EQUAL(entries[1].m_siteId, "", ());
  TEST_EQUAL(entries[1].m_mwmName, "Germany_Bavaria", ());
  TEST_EQUAL(entries[1].m_mwmVersion, 261115, ());
  TEST_EQUAL(entries[1].m_index, 4711, ());
  TEST_EQUAL(entries[1].m_type, "amenity-drinking_water", ());
  TEST_EQUAL(entries[1].m_note, feature.m_note, ());

  TEST(PoiNotes::Deserialize("kaputt").empty(), ());
  TEST(PoiNotes::Deserialize("[]").empty(), ());
}

UNIT_TEST(PoiNotes_SavedAndLoaded)
{
  std::string const name = "poi_notes_test.json";
  platform::tests_support::ScopedFile const file(name, platform::tests_support::ScopedFile::Mode::DoNotCreate);
  {
    PoiNotes notes(file.GetFullPath());
    notes.Load();
    notes.SetSiteNote("pge:7", {46.0, 10.0}, "Monte", {"Windig", Thumb::None});
  }
  PoiNotes notes(file.GetFullPath());
  notes.Load();
  TEST_EQUAL(notes.GetSiteNote("pge:7"), Note("Windig", Thumb::None), ());
}

class PoiNotesFixture : public generator::tests_support::TestWithCustomMwms
{
public:
  static TestPOI MakeWater(m2::PointD const & point, std::string const & name)
  {
    TestPOI poi(point, name, "default");
    poi.SetTypes({{"amenity", "drinking_water"}});
    return poi;
  }

  FeatureID FindFeature(MwmSet::MwmId const & mwmId, std::string const & name)
  {
    FeatureID result;
    m_dataSource.ForEachInRect([&](FeatureType & ft)
    {
      if (ft.GetID().m_mwmId == mwmId && ft.GetDefaultName() == name)
        result = ft.GetID();
    }, mercator::Bounds::FullRect(), scales::GetUpperScale());
    return result;
  }
};

UNIT_CLASS_TEST(PoiNotesFixture, PoiNotes_Features)
{
  auto const mwmId = BuildCountry("Wasserland", [](TestMwmBuilder & builder)
  {
    builder.Add(MakeWater({1.0, 1.0}, "Quelle"));
    builder.Add(MakeWater({1.001, 1.0}, "Brunnen"));
  });
  auto const spring = FindFeature(mwmId, "Quelle");
  auto const well = FindFeature(mwmId, "Brunnen");
  TEST(spring.IsValid() && well.IsValid(), ());

  PoiNotes notes;
  notes.SetFeatureNote(well, mercator::ToLatLon({1.001, 1.0}), "amenity-drinking_water", "Brunnen",
                       {"Trinkbar", Thumb::Up});
  TEST_EQUAL(notes.GetFeatureNote(well), Note("Trinkbar", Thumb::Up), ());
  TEST(notes.GetFeatureNote(spring).IsEmpty(), ());
  TEST_EQUAL(notes.GetFeatureFlags(), (std::map<FeatureID, uint8_t>{{well, PoiNotes::kHasText | PoiNotes::kThumbUp}}),
             ());

  // The same map: found by its index.
  notes.Resolve(m_dataSource);
  TEST_EQUAL(notes.GetFeatureNote(well), Note("Trinkbar", Thumb::Up), ());

  notes.SetFeatureNote(well, {}, "", "", {});
  TEST(notes.GetEntries().empty(), ());
}

UNIT_CLASS_TEST(PoiNotesFixture, PoiNotes_FeaturesOfAnotherMapVersion)
{
  auto const mwmId = BuildCountry("Wasserland", [](TestMwmBuilder & builder)
  {
    builder.Add(MakeWater({1.0, 1.0}, "Quelle"));
    builder.Add(MakeWater({1.0002, 1.0}, "Brunnen"));
    builder.Add(MakeWater({1.1, 1.0}, "Brunnen"));
  });
  auto const well = FindFeature(mwmId, "Brunnen");
  TEST(well.IsValid(), ());

  // Saved with an older map, where the near well had another index.
  PoiNotes::Entry entry;
  entry.m_mwmName = "Wasserland";
  entry.m_mwmVersion = well.GetMwmVersion() + 1;
  entry.m_index = 100;
  entry.m_latLon = mercator::ToLatLon({1.0001, 1.0});
  entry.m_type = "amenity-drinking_water";
  entry.m_name = "Brunnen";
  entry.m_note = {"Alter Eintrag", Thumb::None};
  // Nothing of this kind and name nearby.
  PoiNotes::Entry lost = entry;
  lost.m_name = "Zisterne";

  std::string const name = "poi_notes_resolve_test.json";
  platform::tests_support::ScopedFile const file(name, PoiNotes::Serialize({entry, lost}));
  PoiNotes notes(file.GetFullPath());
  notes.Load();
  notes.Resolve(m_dataSource);

  auto const flags = notes.GetFeatureFlags();
  TEST_EQUAL(flags.size(), 1, ());
  FeatureID const found = flags.begin()->first;
  TEST_EQUAL(found.m_mwmId, mwmId, ());
  TEST_EQUAL(notes.GetFeatureNote(found), entry.m_note, ());
  // The near one of both wells, kept with its new index and saved.
  {
    FeaturesLoaderGuard const guard(m_dataSource, mwmId);
    auto ft = guard.GetFeatureByIndex(found.m_index);
    TEST_ALMOST_EQUAL_ABS(ft->GetCenter().x, 1.0002, 1e-5, ());
  }
  PoiNotes reloaded(file.GetFullPath());
  reloaded.Load();
  TEST_EQUAL(reloaded.GetEntries().size(), 2, ());
  TEST_EQUAL(reloaded.GetEntries()[0].m_index, found.m_index, ());
  TEST_EQUAL(reloaded.GetEntries()[0].m_mwmVersion, found.GetMwmVersion(), ());
}
}  // namespace poi_notes_tests
