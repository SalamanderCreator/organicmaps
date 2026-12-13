project(flight)

set(SRC
  xcsoar_core.cpp
  xcsoar_core.hpp
)

omim_add_library(${PROJECT_NAME} ${SRC})
target_link_libraries(${PROJECT_NAME}
  PUBLIC
    base
  PRIVATE
    xcsoar_core
)

omim_add_test_subdirectory(flight_tests)
