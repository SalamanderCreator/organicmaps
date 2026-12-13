project(flight)

set(SRC
  flight_computer.cpp
  flight_computer.hpp
  igc_reader.cpp
  igc_reader.hpp
  xcsoar_core.cpp
  xcsoar_core.hpp
  xcsoar_glue.cpp
  xcsoar_internal.hpp
)

omim_add_library(${PROJECT_NAME} ${SRC})
target_link_libraries(${PROJECT_NAME}
  PUBLIC
    base
  PRIVATE
    xcsoar_core
)

omim_add_test_subdirectory(flight_tests)
