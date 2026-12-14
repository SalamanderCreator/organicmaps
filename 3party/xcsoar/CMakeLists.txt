# Maps&Fly: the XCSoar flight computer core (no UI, no drivers, no terrain loader) as one static
# library. XCSoar is GPL-2.0-or-later, which makes the app GPLv3 (accepted, see the plan).
project(xcsoar_core)

set(XCSOAR_SRC "${CMAKE_CURRENT_SOURCE_DIR}/XCSoar/src")
file(STRINGS XCSoar/VERSION.txt XCSOAR_VERSION LIMIT_COUNT 1)

# Directories of the calculation core, as split by XCSoar's build/lib*.mk.
file(GLOB_RECURSE XCSOAR_CORE_SOURCES CONFIGURE_DEPENDS
  "${XCSOAR_SRC}/Computer/*.cpp"
  "${XCSOAR_SRC}/Engine/*.cpp"
  "${XCSOAR_SRC}/Geo/*.cpp"
  "${XCSOAR_SRC}/IGC/*.cpp"
  "${XCSOAR_SRC}/Math/*.cpp"
  "${XCSOAR_SRC}/NMEA/*.cpp"
  "${XCSOAR_SRC}/Polar/*.cpp"
  "${XCSOAR_SRC}/Units/*.cpp"
  "${XCSOAR_SRC}/time/*.cpp"
  "${XCSOAR_SRC}/time/*.cxx"
  "${XCSOAR_SRC}/util/*.cpp"
  "${XCSOAR_SRC}/util/*.cxx"
)
list(FILTER XCSOAR_CORE_SOURCES EXCLUDE REGEX
  # Drawing helpers and settings glue that need XCSoar's UI, profile or data directory.
  "/Math/Screen\\.cpp$|/Polar/Polar(File)?Glue\\.cpp$|/Units/UnitsGlue\\.cpp$|/IGC/IgcMetaCache\\.cpp$")

add_library(${PROJECT_NAME} STATIC
  ${XCSOAR_CORE_SOURCES}
  ${XCSOAR_SRC}/Airspace/ActivePredicate.cpp
  ${XCSOAR_SRC}/Airspace/AirspaceComputerSettings.cpp
  ${XCSOAR_SRC}/Airspace/AirspaceParser.cpp
  ${XCSOAR_SRC}/Airspace/NearestAirspace.cpp
  ${XCSOAR_SRC}/Airspace/ProtectedAirspaceWarningManager.cpp
  ${XCSOAR_SRC}/Atmosphere/AirDensity.cpp
  ${XCSOAR_SRC}/Atmosphere/CuSonde.cpp
  ${XCSOAR_SRC}/Atmosphere/Pressure.cpp
  ${XCSOAR_SRC}/Blackboard/BlackboardListener.cpp
  ${XCSOAR_SRC}/FLARM/RangeEstimate.cpp
  ${XCSOAR_SRC}/FlightStatistics.cpp
  ${XCSOAR_SRC}/Logger/Settings.cpp
  ${XCSOAR_SRC}/Radio/RadioFrequency.cpp
  ${XCSOAR_SRC}/Radio/TransponderCode.cpp
  ${XCSOAR_SRC}/Task/ProtectedRoutePlanner.cpp
  ${XCSOAR_SRC}/Task/ProtectedTaskManager.cpp
  ${XCSOAR_SRC}/Task/RoutePlannerGlue.cpp
  ${XCSOAR_SRC}/TeamCode/Settings.cpp
  ${XCSOAR_SRC}/TeamCode/TeamCode.cpp
  ${XCSOAR_SRC}/Waypoint/LastUsed.cpp
  ${XCSOAR_SRC}/io/BufferedLineReader.cpp
  ${XCSOAR_SRC}/io/BufferedOutputStream.cxx
  ${XCSOAR_SRC}/io/BufferedReader.cxx
  ${XCSOAR_SRC}/io/CSVLine.cpp
  ${XCSOAR_SRC}/io/FileDescriptor.cxx
  ${XCSOAR_SRC}/io/FileLineReader.cpp
  ${XCSOAR_SRC}/io/FileOutputStream.cxx
  ${XCSOAR_SRC}/io/FileReader.cxx
  ${XCSOAR_SRC}/io/MemoryReader.cxx
  ${XCSOAR_SRC}/io/Open.cxx
  ${XCSOAR_SRC}/io/Reader.cxx
  ${XCSOAR_SRC}/io/StringConverter.cpp
  ${XCSOAR_SRC}/lib/fmt/RuntimeError.cxx
  ${XCSOAR_SRC}/lib/fmt/SystemError.cxx
  ${XCSOAR_SRC}/system/FileUtil.cpp
  ${XCSOAR_SRC}/system/Path.cpp
  generated/egm96s.cpp
  glue/Language.cpp
  glue/LogFile.cpp
)

# Both "Engine/..." and the shorter "Airspace/..." include styles are used inside XCSoar.
# generated/MathTables.h is the output of XCSoar's tools/GenerateSineTables.cpp, committed because
# a host tool cannot run in the Android cross build.
target_include_directories(${PROJECT_NAME}
  PUBLIC
    ${XCSOAR_SRC}
    ${XCSOAR_SRC}/Engine
  PRIVATE
    generated
    # windef.h stand-in for non-Windows systems.
    ${XCSOAR_SRC}/unix
)
target_include_directories(${PROJECT_NAME} SYSTEM PUBLIC fmt/include)

target_compile_definitions(${PROJECT_NAME}
  PUBLIC
    XCSOAR_VERSION="${XCSOAR_VERSION}"
    FMT_HEADER_ONLY
    BOOST_NO_IOSTREAM
    BOOST_MATH_NO_LEXICAL_CAST
    BOOST_UBLAS_NO_STD_CERR
    BOOST_NO_STD_LOCALE
    BOOST_LEXICAL_CAST_ASSUME_C_LOCALE
    BOOST_NO_CXX98_FUNCTION_BASE
    # XCSoar's global classes Reader and FileReader clash with Organic Maps' (coding/reader.hpp,
    # coding/file_reader.hpp): same mangled names, so the linker would mix up their vtables.
    Reader=XCSoarReader
    FileReader=XCSoarFileReader
    # Public: XCSoar headers differ by it (e.g. gettext from libintl or XCSoar's own).
    $<$<NOT:$<BOOL:${WIN32}>>:HAVE_POSIX>
)

target_link_libraries(${PROJECT_NAME} PUBLIC Boost::headers)
if (ANDROID)
  target_link_libraries(${PROJECT_NAME} PRIVATE log)
endif()

# Not our code: no OM warnings, and XCSoar's sources are not written for unity builds.
target_compile_options(${PROJECT_NAME} PRIVATE -w)
set_target_properties(${PROJECT_NAME} PROPERTIES UNITY_BUILD OFF)
