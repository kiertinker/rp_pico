# Generated Cmake Pico project file

cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Initialise pico_sdk from installed location
# (note this can come from environment, CMake cache etc)

# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.1)
set(toolchainVersion 15_2_Rel1)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
set(PICO_BOARD pico_w CACHE STRING "Board type")

# Pull in Raspberry Pi Pico SDK (must be before project)
include(pico_sdk_import.cmake)

project(GarageDoorManager C CXX ASM)

# Initialise the Raspberry Pi Pico SDK
pico_sdk_init()

add_subdirectory(
    $ENV{PICO_LIB_PATH}/configurator
    "${CMAKE_CURRENT_BINARY_DIR}/configurator_build"
)
add_subdirectory(
    $ENV{PICO_LIB_PATH}/persistor
    "${CMAKE_CURRENT_BINARY_DIR}/persistor_build"
)

# Add executable. Default name is the project name, version 0.1

add_executable(GarageDoorManager GarageDoorManager.cpp gatt_service.cpp)

pico_set_program_name(GarageDoorManager "GarageDoorManager")
pico_set_program_version(GarageDoorManager "0.1")

# Modify the below lines to enable/disable output over UART/USB
pico_enable_stdio_uart(GarageDoorManager 0)
pico_enable_stdio_usb(GarageDoorManager 1)

target_compile_definitions(GarageDoorManager PRIVATE CYW43_ENABLE_BLUETOOTH=1)

# Generate the GATT header file
pico_btstack_make_gatt_header(GarageDoorManager PRIVATE "${CMAKE_CURRENT_LIST_DIR}/gdm_ble.gatt")

# Add the standard library to the build
target_link_libraries(GarageDoorManager pico_stdlib)


# Add the standard include files to the build
target_include_directories(GarageDoorManager PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
    $ENV{PICO_LIB_PATH}/configurator
    $ENV{PICO_LIB_PATH}/persistor
)

# Add any user requested libraries
target_link_libraries(GarageDoorManager 
    configurator
    persistor
    pico_cyw43_arch_lwip_threadsafe_background
    pico_btstack_ble
    pico_btstack_cyw43
)

pico_add_extra_outputs(GarageDoorManager)

