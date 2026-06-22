file(GLOB_RECURSE CONTENT_SOURCES
    CONFIGURE_DEPENDS
    src/*.cpp
)

add_library(content SHARED
    ${CONTENT_SOURCES}
)

target_include_directories(content
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/includes
)

target_compile_features(content
    PUBLIC
        cxx_std_20
)

set_target_properties(content PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

target_link_libraries(content
    PRIVATE
        engine_headers
)
