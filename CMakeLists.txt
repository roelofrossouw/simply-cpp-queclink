cmake_minimum_required(VERSION 3.22)
set(SC_MODULE queclink)
project(simply-cpp-${SC_MODULE} HOMEPAGE_URL "https://github.com/roelofrossouw/simply-cpp-queclink" LANGUAGES CXX)
include(cmake/sc_bootstrap.cmake)

option(SC_QUECLINK_BUILD_TESTS "Build simply-cpp-queclink tests" ${PROJECT_IS_TOP_LEVEL})

get_sc_version()
message(STATUS "SimplyCPP ${SC_MODULE} Version: ${SC_VERSION}")

find_or_install_package(sc-core simply-cpp-dev simply-cpp 4.0.0) # the build's helpers
find_or_install_package(nlohmann_json nlohmann-json3-dev nlohmann-json)

set(SOURCE_OBJECTS)
set(SOURCE_LIBRARIES)
set(SOURCE_LINK_LIBRARIES)

# queclink.h is the public header: the @Track text protocol's messages, parsed, and the answers.
add_sc_object(queclink
        LINK_LIBRARIES nlohmann_json::nlohmann_json
        PUBLIC_LINK_LIBRARIES nlohmann_json::nlohmann_json)

add_sc_libraries(DESCRIPTION "simply-cpp-queclink")

install_sc_module(PATH_VARS CMAKE_INSTALL_INCLUDEDIR)
install(FILES cmake/SimplyCppFunctions.cmake cmake/sc_bootstrap.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/sc-queclink
        COMPONENT development)

if (SC_QUECLINK_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests sc-queclink-test)
endif ()

package_sc_module(
        DEV_DEPENDS "simply-cpp-dev (>= 4.0.0~)" nlohmann-json3-dev)
