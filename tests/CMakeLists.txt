add_executable(lattice_tests
  support/Analysis.cpp
  test_analysis.cpp
  test_envelope.cpp
  test_vco.cpp
  test_ladder.cpp
  test_oversampler.cpp
  test_vco_alias.cpp
  test_engine.cpp
)
target_include_directories(lattice_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(lattice_tests PRIVATE lattice_dsp Catch2::Catch2WithMain)
include(Catch)
catch_discover_tests(lattice_tests)
