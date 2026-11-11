include(FetchContent)

set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

# Cache fetched dependencies outside the build directory so a clean rebuild
# (e.g. make_clean, smoke-macos --clean) does not force a network re-download.
# This makes the build resilient to offline / DNS failures after the first
# successful fetch. Build trees are isolated by host and compiler because
# Windows, Linux, MSVC, and MinGW CMake caches are not interchangeable.
set(SSA_FETCHCACHE_PLATFORM
    "${CMAKE_HOST_SYSTEM_NAME}-${CMAKE_CXX_COMPILER_ID}")
set(SSA_FETCHCACHE_DIR
    "${CMAKE_SOURCE_DIR}/.deps-cache/${SSA_FETCHCACHE_PLATFORM}"
    CACHE PATH "Persistent fetch cache for third-party deps")
set(FETCHCONTENT_BASE_DIR "${SSA_FETCHCACHE_DIR}")
option(SSA_FETCHCONTENT_UPDATES_DISCONNECTED
       "Reuse cached FetchContent deps without checking remote updates" ON)
set(FETCHCONTENT_UPDATES_DISCONNECTED ${SSA_FETCHCONTENT_UPDATES_DISCONNECTED})

# Only the sources are shared. Each build tree compiles its own copy: Debug and Release (or amd64
# and arm64) used to write the same .obj and .lib in the shared cache, also at the same time.
# The sub-build stays in the shared cache: its clone stamp is what stops a clean build from deleting
# and cloning the shared sources again.
# Commits instead of tags: a tag can be moved upstream (checked 2026-11-11: 3.0.2 and v3.8.1).
FetchContent_Declare(
  miniz
  GIT_REPOSITORY https://github.com/richgel999/miniz.git
  GIT_TAG 293d4db1b7d0ffee9756d035b9ac6f7431ef8492 # 3.0.2
  BINARY_DIR "${CMAKE_BINARY_DIR}/_deps/miniz-build")
FetchContent_MakeAvailable(miniz)

if(SSA_BUILD_TESTS)
  FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG 2b60af89e23d28eefc081bc930831ee9d45ea58b # v3.8.1
    BINARY_DIR "${CMAKE_BINARY_DIR}/_deps/catch2-build")
  FetchContent_MakeAvailable(Catch2)
  list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
endif()
