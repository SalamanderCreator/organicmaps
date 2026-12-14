project(flight_tests)

set(SRC
  flight_computer_tests.cpp
  igc_reader_tests.cpp
  xcsoar_core_tests.cpp
)

omim_add_test(${PROJECT_NAME} ${SRC})

target_link_libraries(${PROJECT_NAME}
  PRIVATE
    flight
)
