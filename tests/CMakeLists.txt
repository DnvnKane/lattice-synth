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

if(LATTICE_BUILD_TOOLS)
  add_executable(lattice_render_tests support/Analysis.cpp test_render_cli.cpp)
  target_include_directories(lattice_render_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(lattice_render_tests PRIVATE Catch2::Catch2WithMain)
  target_compile_definitions(lattice_render_tests PRIVATE LATTICE_RENDER_PATH="$<TARGET_FILE:lattice-render>")
  add_dependencies(lattice_render_tests lattice-render)
  catch_discover_tests(lattice_render_tests)
endif()

if(LATTICE_BUILD_PLUGIN)
  add_executable(lattice_plugin_tests test_plugin_state.cpp)
  target_include_directories(lattice_plugin_tests PRIVATE ${CMAKE_SOURCE_DIR}/plugin)
  target_link_libraries(lattice_plugin_tests PRIVATE Lattice Catch2::Catch2WithMain)
  catch_discover_tests(lattice_plugin_tests)
endif()
