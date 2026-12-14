add_library(lattice_dsp STATIC
  src/Envelope.cpp
  src/Vco.cpp
  src/LadderFilter.cpp
  src/Oversampler.cpp
  src/Engine.cpp
)
target_include_directories(lattice_dsp PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
if(MSVC)
  target_compile_options(lattice_dsp PRIVATE /W4)
else()
  target_compile_options(lattice_dsp PRIVATE -Wall -Wextra)
endif()
