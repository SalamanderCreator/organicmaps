#include "testing/testing.hpp"

#include "flight/igc_reader.hpp"

namespace igc_reader_tests
{
UNIT_TEST(ReadIgc_Fixes)
{
  // 1 s fixes of a paraglider log, with an invalid (V) fix, a fix without GPS altitude and CRLF endings.
  std::string_view constexpr kIgc =
      "AXCT abcdef\r\n"
      "HFDTEDATE:130726,01\r\n"
      "HFPLTPILOTINCHARGE:Test\r\n"
      "I013638FXA\r\n"
      "B1000004716150N01123230EA0180001850005\r\n"
      "B1000014716151N01123240EV0180001851005\r\n"
      "B1000024716152N01123250EA0179900000005\r\n"
      "B1000034716153N01123260EA0179801849005\r\n";

  auto const fixes = flight::ReadIgc(kIgc);
  TEST_EQUAL(fixes.size(), 3, ());

  // 2026-07-13 10:00:00 UTC.
  TEST_ALMOST_EQUAL_ABS(fixes[0].m_timestamp, 1783936800.0, 1e-6, ());
  TEST_ALMOST_EQUAL_ABS(fixes[0].m_lat, 47.0 + 16.150 / 60.0, 1e-9, ());
  TEST_ALMOST_EQUAL_ABS(fixes[0].m_lon, 11.0 + 23.230 / 60.0, 1e-9, ());
  // The geoid lies 48 m above the WGS84 ellipsoid around Innsbruck.
  TEST_EQUAL(fixes[0].m_altitudeMsl, 1802.0, ());

  TEST_ALMOST_EQUAL_ABS(fixes[1].m_timestamp, 1783936802.0, 1e-6, ());
  TEST_EQUAL(fixes[1].m_altitudeMsl, 1799.0, ("pressure altitude when GPS altitude is missing"));
  TEST_EQUAL(fixes[2].m_altitudeMsl, 1801.0, ());
}

UNIT_TEST(ReadIgc_PastMidnight)
{
  std::string_view constexpr kIgc =
      "HFDTE311226\n"
      "B2359594716150N01123230EA0180001850\n"
      "B0000014716151N01123240EA0180001851\n";
  auto const fixes = flight::ReadIgc(kIgc);
  TEST_EQUAL(fixes.size(), 2, ());
  TEST_ALMOST_EQUAL_ABS(fixes[1].m_timestamp - fixes[0].m_timestamp, 2.0, 1e-6, ());
}

UNIT_TEST(ReadIgc_NoDate)
{
  TEST(flight::ReadIgc("B1000004716150N01123230EA0180001850\n").empty(), ());
  TEST(flight::ReadIgc("").empty(), ());
}
}  // namespace igc_reader_tests
