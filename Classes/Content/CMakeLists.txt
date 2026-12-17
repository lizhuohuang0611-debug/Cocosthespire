add_library(cts_content STATIC
    CardCatalog.h CardCatalog.cpp
    Cards/Definitions.h Cards/Rules.cpp
    Cards/Ironclad.cpp Cards/Silent.cpp Cards/Ronin.cpp
    Cards/Colorless.cpp Cards/Special.cpp
)
target_link_libraries(cts_content PUBLIC cts_core)
set_target_properties(cts_content PROPERTIES CXX_EXTENSIONS OFF)

if(BUILD_TESTING)
    add_executable(cts_card_tests Tests/CardTests.cpp)
    target_link_libraries(cts_card_tests PRIVATE cts_content)
    add_test(NAME cts_card_tests COMMAND cts_card_tests)
endif()
