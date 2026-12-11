cmake_minimum_required(VERSION 3.16)
project(bnd-discover-ci VERSION ${DISCOVER_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(BUILD_SHARED_LIBS ON)
set(CMAKE_SHARED_MODULE_PREFIX "")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/plugins")
set(CMAKE_AUTOMOC ON)
list(APPEND CMAKE_AUTOMOC_MACRO_NAMES DISCOVER_BACKEND_PLUGIN)

include(GNUInstallDirs)
set(KDE_INSTALL_PLUGINDIR "${CMAKE_INSTALL_LIBDIR}/qt6/plugins")

find_package(Qt6 REQUIRED COMPONENTS Core Gui)
find_package(KF6CoreAddons REQUIRED)
find_package(KF6Config REQUIRED)

add_library(DiscoverCommon SHARED IMPORTED)
set_target_properties(DiscoverCommon PROPERTIES
    IMPORTED_LOCATION "${DISCOVER_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${DISCOVER_SOURCE}/libdiscover;${CMAKE_CURRENT_BINARY_DIR}")
add_library(Discover::Common ALIAS DiscoverCommon)

include(GenerateExportHeader)
generate_export_header(DiscoverCommon)
set(DISCOVER_PLUGIN_IID "org.kde.discover.${PROJECT_VERSION}.AbstractResourcesBackendFactory")
configure_file("${DISCOVER_SOURCE}/DiscoverConfig.h.in" DiscoverConfig.h)

add_subdirectory("${DISCOVER_SOURCE}/libdiscover/backends/BndBackend" BndBackend)

add_executable(bnd-discover-ci ../kde-discover.cpp)
target_link_libraries(bnd-discover-ci PRIVATE Discover::Common Qt::Gui)
