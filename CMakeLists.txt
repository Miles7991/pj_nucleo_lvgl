cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME pj_nucleo_lvgl)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# Propagate user include paths & definitions to CubeMX targets (safe across CubeMX regeneration)
target_include_directories(stm32cubemx INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/RTT
    ${CMAKE_CURRENT_SOURCE_DIR}/Screen/Library/Config
    ${CMAKE_CURRENT_SOURCE_DIR}/Screen/Library/lcd
    ${CMAKE_CURRENT_SOURCE_DIR}/Screen/lvgl
    ${CMAKE_CURRENT_SOURCE_DIR}/App
)

target_compile_definitions(stm32cubemx INTERFACE
    SCREENSTM
)

# LCD & Touch hardware driver library (exclude unused Waveshare GUI/Fonts)
add_library(Screen OBJECT
    ${CMAKE_CURRENT_SOURCE_DIR}/Screen/Library/Config/DEV_Config.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Screen/Library/lcd/st7789.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Screen/Library/lcd/cst816d.c
)
target_link_libraries(Screen PUBLIC stm32cubemx)

# LVGL library (compile src/ only, skip examples/)
file(GLOB_RECURSE LVGL_LIBRARY_SRC CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Screen/lvgl/src/*.c"
)
add_library(lvgl OBJECT ${LVGL_LIBRARY_SRC})
target_link_libraries(lvgl PUBLIC stm32cubemx)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # SEGGER RTT logging
    ${CMAKE_CURRENT_SOURCE_DIR}/RTT/SEGGER_RTT.c
    ${CMAKE_CURRENT_SOURCE_DIR}/RTT/SEGGER_RTT_printf.c
    # LVGL display & input porting
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/Src/lcd.c
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/Src/touchpad.c
    # Application layer
    ${CMAKE_CURRENT_SOURCE_DIR}/App/app_storage.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/app_gfx.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/app_demo.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/app_launcher.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/app_game_maze3d.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/app_game_shooter.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/app_3d_sandbox.c
    ${CMAKE_CURRENT_SOURCE_DIR}/App/app_tools.c
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined include paths
)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
)

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx
    Screen
    lvgl
)
