# A game of light and dark: a knight, its torch, and the skeletons of eight crypts.
# The models are KayKit's (Kay Lousberg, CC0), see assets/LICENSES.txt.
add_library(crypt SHARED src/Crypt.cpp)
target_compile_features(crypt PUBLIC cxx_std_20)
set_target_properties(crypt PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/games
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/games
    BUILD_RPATH "$ORIGIN/../plugins")
solypengine_claim_output(crypt)
target_link_libraries(crypt PRIVATE game_headers glm physics)
add_custom_command(TARGET crypt POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets ${CMAKE_SOURCE_DIR}/games/crypt)

add_executable(crypt_tests tests/crypt_tests.cpp)
target_compile_features(crypt_tests PUBLIC cxx_std_20)
target_link_libraries(crypt_tests PRIVATE glm)
add_test(NAME crypt COMMAND crypt_tests)
