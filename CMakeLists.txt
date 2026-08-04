cmake_minimum_required(VERSION 3.25)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

project(s3g VERSION 0.0.1 LANGUAGES CXX)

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

file(GLOB S3G_SOURCES CONFIGURE_DEPENDS src/*.cpp)
list(SORT S3G_SOURCES)

add_executable(s3g ${S3G_SOURCES})

target_link_libraries(s3g PRIVATE glaze::glaze CLI11::CLI11)
target_compile_options(s3g PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
target_compile_definitions(s3g PRIVATE S3G_VERSION="${PROJECT_VERSION}")
