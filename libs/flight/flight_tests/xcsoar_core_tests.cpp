#include "testing/testing.hpp"

#include "flight/xcsoar_core.hpp"

namespace xcsoar_core_tests
{
UNIT_TEST(XCSoar_ParaglidingPolar)
{
  // XCSoar's "Para EN A" polar goes through 29 km/h / 1.1 m/s, 34 km/h / 1.3 m/s and 44 km/h / 2.3 m/s.
  auto const sink = flight::GetSinkRate(flight::kDefaultPolar, 35.0);
  TEST(sink, ());
  TEST_GREATER(*sink, 1.3, ());
  TEST_LESS(*sink, 1.5, ());
  TEST_ALMOST_EQUAL_ABS(*flight::GetSinkRate(flight::kDefaultPolar, 44.0), 2.3, 0.01, ());

  auto const summary = flight::GetPolarSummary(flight::kDefaultPolar);
  TEST(summary, ());
  TEST_GREATER(summary->m_minSinkMs, 0.9, ());
  TEST_LESS(summary->m_minSinkMs, 1.2, ());
  TEST_LESS(summary->m_minSinkSpeedKmh, summary->m_bestGlideSpeedKmh, ());
  TEST_GREATER(summary->m_bestGlideRatio, 6.0, ());
  TEST_LESS(summary->m_bestGlideRatio, 9.0, ());
}

UNIT_TEST(XCSoar_UnknownPolar)
{
  TEST(!flight::GetSinkRate("No such glider", 35.0), ());
  TEST(!flight::GetPolarSummary("No such glider"), ());
}

UNIT_TEST(XCSoar_OpenAirCircle)
{
  std::string_view constexpr kOpenAir =
      "AC C\n"
      "AN Kreis\n"
      "AL FL65\n"
      "AH FL95\n"
      "V X=47:00:00 N 011:00:00 E\n"
      "DC 2\n";
  // 2 NM radius = 3.7 km; 0.03 degrees of latitude = 3.3 km.
  TEST_EQUAL(flight::FindAirspacesAt(kOpenAir, 47.03, 11.0), std::vector<std::string>{"Kreis"}, ());
  TEST(flight::FindAirspacesAt(kOpenAir, 47.04, 11.0).empty(), ());
}

UNIT_TEST(XCSoar_SelfTestLines)
{
  auto const lines = flight::GetSelfTestLines();
  TEST_EQUAL(lines.size(), 6, (lines));
  TEST_EQUAL(lines.back(), "Luftraum-Test: Innsbruck in Test-CTR Innsbruck, München draußen", ());
  TEST(lines.front().starts_with("XCSoar-Kern 7."), (lines));
}
}  // namespace xcsoar_core_tests
