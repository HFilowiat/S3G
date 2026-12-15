cmake_minimum_required(VERSION 3.25)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

project(s3g VERSION 0.0.4 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

# YAML parser
fetchcontent_declare(
  glaze
  GIT_REPOSITORY https://github.com/stephenberry/glaze.git
  GIT_TAG v7.9.1
  GIT_SHALLOW TRUE
)

set(glaze_DEVELOPER_MODE OFF)
fetchcontent_makeavailable(glaze)

# Markdown parser
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_MD2HTML_EXECUTABLE OFF CACHE BOOL "" FORCE)

fetchcontent_declare(
  md4c
  GIT_REPOSITORY https://github.com/mity/md4c.git
  GIT_TAG release-0.5.3
  GIT_SHALLOW TRUE
)
fetchcontent_makeavailable(md4c)

# CLI argument parsing
set(CLI11_BUILD_TESTS OFF)
set(CLI11_BUILD_EXAMPLES OFF)
set(CLI11_BUILD_DOCS OFF)
set(CLI11_INSTALL OFF)

fetchcontent_declare(
  cli11
  GIT_REPOSITORY https://github.com/CLIUtils/CLI11.git
  GIT_TAG v2.7.2
  GIT_SHALLOW TRUE
)

fetchcontent_makeavailable(cli11)

include(CTest)

if(BUILD_TESTING)
  # Test framework
  set(DOCTEST_WITH_TESTS OFF)
  set(DOCTEST_WITH_MAIN_IN_STATIC_LIB OFF)
  set(DOCTEST_NO_INSTALL ON)
  fetchcontent_declare(
    doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.5.2
    GIT_SHALLOW TRUE
  )
endif()

# HTTP server for --serve
set(HTTPLIB_COMPILE OFF)
set(HTTPLIB_INSTALL OFF)
set(HTTPLIB_USE_OPENSSL_IF_AVAILABLE OFF)
set(HTTPLIB_USE_ZLIB_IF_AVAILABLE OFF)
set(HTTPLIB_USE_BROTLI_IF_AVAILABLE OFF)
set(HTTPLIB_USE_ZSTD_IF_AVAILABLE OFF)
fetchcontent_declare(
  httplib
  GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
  GIT_TAG v0.70.0
  GIT_SHALLOW TRUE
)
fetchcontent_makeavailable(httplib)

file(GLOB_RECURSE S3G_CORE_SOURCES CONFIGURE_DEPENDS src/*.cpp)
list(FILTER S3G_CORE_SOURCES EXCLUDE REGEX ".*/main\\.cpp$")
list(SORT S3G_CORE_SOURCES)

add_library(s3g_core STATIC ${S3G_CORE_SOURCES})

target_include_directories(
  s3g_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_compile_options(s3g_core PUBLIC -Wall -Wextra -Wpedantic -Wconversion)
target_compile_definitions(s3g_core PRIVATE S3G_VERSION="${PROJECT_VERSION}")
target_link_libraries(s3g_core PRIVATE glaze::glaze CLI11::CLI11 md4c httplib::httplib)

add_executable(s3g src/main.cpp)

target_link_libraries(s3g PRIVATE s3g_core)

if(BUILD_TESTING)
  fetchcontent_makeavailable(doctest)

  file(GLOB S3G_TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
  list(SORT S3G_TEST_SOURCES)

  add_executable(s3g_tests ${S3G_TEST_SOURCES})

  target_link_libraries(s3g_tests PRIVATE s3g_core doctest::doctest)
  target_compile_definitions(s3g_tests PRIVATE S3G_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  add_test(NAME s3g_tests COMMAND s3g_tests)
endif()
