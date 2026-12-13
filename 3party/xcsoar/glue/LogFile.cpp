// SPDX-License-Identifier: GPL-2.0-or-later
// Maps&Fly: XCSoar's log functions without XCSoar's log file (XCSoar's src/LogFile.cpp writes its
// own file in the XCSoar data directory). Lines go to logcat on Android and to stderr elsewhere.

#include "LogFile.hpp"

#include <cstdarg>
#include <cstdio>
#include <stdexcept>
#include <string>

#ifdef __ANDROID__
#include <android/log.h>
#endif

void LogString(std::string_view s) noexcept
{
#ifdef __ANDROID__
  __android_log_print(ANDROID_LOG_INFO, "XCSoar", "%.*s", static_cast<int>(s.size()), s.data());
#else
  std::fprintf(stderr, "XCSoar: %.*s\n", static_cast<int>(s.size()), s.data());
#endif
}

void LogFormat(char const * fmt, ...) noexcept
{
  char buffer[512];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buffer, sizeof(buffer), fmt, ap);
  va_end(ap);
  LogString(buffer);
}

void LogVFmt(fmt::string_view format_str, fmt::format_args args) noexcept
{
  try
  {
    LogString(fmt::vformat(format_str, args));
  }
  catch (...)
  {
  }
}

static std::string ExceptionMessage(std::exception_ptr e)
{
  try
  {
    std::rethrow_exception(e);
  }
  catch (std::exception const & ex)
  {
    return ex.what();
  }
  catch (...)
  {
    return "unknown error";
  }
}

void LogError(std::exception_ptr e) noexcept
{
  LogString(ExceptionMessage(e));
}

void LogError(std::exception_ptr e, char const * msg) noexcept
{
  LogString(std::string(msg) + ": " + ExceptionMessage(e));
}
