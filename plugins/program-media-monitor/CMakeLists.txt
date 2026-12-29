cmake_minimum_required(VERSION 3.28...3.30)

find_package(Qt6 REQUIRED Widgets)

add_library(program-media-monitor MODULE)
add_library(OBS::program-media-monitor ALIAS program-media-monitor)

target_sources(program-media-monitor PRIVATE program-media-monitor.cpp)
target_link_libraries(program-media-monitor PRIVATE OBS::frontend-api OBS::libobs Qt::Widgets)

set_target_properties_obs(program-media-monitor PROPERTIES FOLDER plugins PREFIX "")
