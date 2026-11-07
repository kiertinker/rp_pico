add_library(persistor INTERFACE)

target_sources(persistor INTERFACE
    ${CMAKE_CURRENT_LIST_DIR}/persistor.cpp
)

target_include_directories(persistor INTERFACE
    ${CMAKE_CURRENT_LIST_DIR}
)

# Add the standard library to the build
target_link_libraries(persistor INTERFACE
    pico_stdlib
    hardware_flash
	hardware_sync
	pico_multicore
)
