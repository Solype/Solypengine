file(GLOB_RECURSE BULLETHELL_SOURCES
    CONFIGURE_DEPENDS
    src/*.cpp
)

add_library(bullethell SHARED
    ${BULLETHELL_SOURCES}
)

target_include_directories(bullethell
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/includes
)

target_compile_features(bullethell
    PUBLIC
        cxx_std_20
)

set_target_properties(bullethell PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/games
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/games
)

target_link_libraries(bullethell
    PRIVATE
        game_headers
        glm
)
