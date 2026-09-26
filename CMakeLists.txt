cmake_minimum_required(VERSION 3.20)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# content (and any future game/renderer plugin) is a shared library, and
# static deps like raylib must be built as position-independent code to be
# linkable into one. Set before FetchContent so raylib/glm pick it up too.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(FetchContent)

FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG        1.0.1
)
FetchContent_MakeAvailable(glm)



project(MyEngine
    VERSION 1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Not built: with two game plugins in ./games, the launcher prompts to
# pick one every run — easy to get the wrong one when input isn't piped.
# Re-enable if content's own test scene is needed again.
# add_subdirectory(content)
add_subdirectory(bullethell)
add_subdirectory(engine)
add_subdirectory(graphics)
