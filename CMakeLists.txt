cmake_minimum_required(VERSION 3.16)
project(y-lib-tui)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
include(FetchContent)
set(FTXUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(FTXUI_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(FTXUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(FTXUI_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    ftxui
    URL https://github.com/ArthurSonzogni/FTXUI/archive/refs/tags/v7.0.3.zip
)
FetchContent_MakeAvailable(ftxui)
# y-- source tree to compile against; yenv passes its installed toolchain
set(YLANG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../y---lang" CACHE PATH "y-- source directory")
set(YLIB_KIT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../y-lib-kit" CACHE PATH "folder of ymmlib.hpp")
add_library(y-tui SHARED module.cpp enums.cpp screen.cpp dom.cpp table.cpp component.cpp app.cpp)
# symbols come from the ymm process at load time
if(APPLE)
    target_link_options(y-tui PRIVATE -undefined dynamic_lookup)
endif()
target_include_directories(y-tui PRIVATE ${YLANG_DIR}/include ${YLANG_DIR}/include/ylang ${YLANG_DIR}/src ${YLIB_KIT_DIR})
target_link_libraries(y-tui PRIVATE ftxui::component ftxui::dom ftxui::screen)
