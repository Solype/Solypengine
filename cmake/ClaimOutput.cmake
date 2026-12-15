# Run before a target is linked (solypengine_claim_output, top-level
# CMakeLists.txt): OUTPUT is written by every build directory, and make only
# compares dates, so it would keep the one another build just made. Removed
# if it isn't BUILD_DIR's, for the link to happen. STAMP: whose it is.
set(owner "")
if(EXISTS "${STAMP}")
    file(READ "${STAMP}" owner)
endif()
if(NOT owner STREQUAL BUILD_DIR)
    file(REMOVE "${OUTPUT}")
    file(WRITE "${STAMP}" "${BUILD_DIR}")
endif()
