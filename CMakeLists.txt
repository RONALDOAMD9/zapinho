cmake_minimum_required(VERSION 3.24)
project(zapinho VERSION 1.3.1 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
include(GNUInstallDirs)
find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets WebEngineWidgets DBus Network Svg)
find_package(LayerShellQt QUIET) # opcional: posiciona a caixinha no Wayland

add_executable(zapinho
  src/main.cpp src/app.cpp src/app.h src/notifier.cpp src/notifier.h
  src/chatactions.cpp src/chatactions.h src/webpage.cpp src/webpage.h
  src/replypopup.cpp src/replypopup.h src/overlay.cpp src/overlay.h
  src/roundpanel.cpp src/roundpanel.h src/callmini.cpp src/callmini.h src/callbar.cpp src/callbar.h src/calls.cpp src/calls.h
  src/updates.cpp src/updates.h)
qt_add_resources(zapinho res PREFIX / BASE . FILES data/zapinho.svg src/chat.js src/call.js)
target_compile_options(zapinho PRIVATE -Wall -Wextra)
target_compile_definitions(zapinho PRIVATE ZAPINHO_VERSION="${PROJECT_VERSION}")
target_link_libraries(zapinho PRIVATE Qt6::Widgets Qt6::WebEngineWidgets Qt6::DBus Qt6::Network Qt6::Svg)
if(TARGET LayerShellQt::Interface)
  target_link_libraries(zapinho PRIVATE LayerShellQt::Interface)
  target_compile_definitions(zapinho PRIVATE HAVE_LAYERSHELL)
endif()

configure_file(data/zapinho.desktop.in zapinho.desktop @ONLY)
install(TARGETS zapinho RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${CMAKE_BINARY_DIR}/zapinho.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/zapinho.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
