cmake_minimum_required(VERSION 3.10)
project(qrz-qso-counter VERSION 1.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

include(GNUInstallDirs)

find_package(Qt5 REQUIRED COMPONENTS Widgets Network)

add_executable(qrz-qso-counter src/main.cpp)
target_link_libraries(qrz-qso-counter PRIVATE Qt5::Widgets Qt5::Network)

# Program
install(TARGETS qrz-qso-counter RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# App-menu launcher, with the full path to the installed program filled in
configure_file(data/qrz-qso-counter.desktop.in
               ${CMAKE_CURRENT_BINARY_DIR}/qrz-qso-counter.desktop @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/qrz-qso-counter.desktop
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications)

# Icon
install(FILES data/qrz-qso-counter.svg
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/scalable/apps)
