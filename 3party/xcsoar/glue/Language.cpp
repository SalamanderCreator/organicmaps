// SPDX-License-Identifier: GPL-2.0-or-later
// Maps&Fly: where XCSoar has no libintl (Android, Apple), its own gettext() normally reads XCSoar's
// translation catalogs. Maps&Fly shows its own texts, so XCSoar's few core messages stay English.

#include "Language/Language.hpp"

#ifndef USE_LIBINTL
MOFile const * mo_file = nullptr;

char const * gettext(char const * text)
{
  return text;
}

#ifndef NDEBUG
void AllowLanguage() {}
void DisallowLanguage() {}
#endif
#endif
