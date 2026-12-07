add_library(cts_core STATIC
    CoreSmoke.cpp
    CoreSmoke.h
)

target_include_directories(cts_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/.."
)

target_compile_features(cts_core PUBLIC
    cxx_std_17
)

set_target_properties(cts_core PROPERTIES
    CXX_EXTENSIONS OFF
)