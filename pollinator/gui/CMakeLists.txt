cmake_minimum_required(VERSION 3.16)
project(pollinator-gui C)

# Locate SDL3. With vcpkg or a system install, plain find_package works;
# SDL3 ships its own CMake config.
find_package(SDL3 REQUIRED)

add_executable(pollinator-gui
    src/main.c
    src/pollinator.c
)
target_include_directories(pollinator-gui PRIVATE src)
target_link_libraries(pollinator-gui PRIVATE SDL3::SDL3)

if (WIN32)
    target_link_libraries(pollinator-gui PRIVATE ws2_32)
    # Build without a console window for normal use; --send still shows
    # progress in its own console (AllocConsole in main.c).
    set_target_properties(pollinator-gui PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

if (APPLE)
    set_target_properties(pollinator-gui PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
    )
endif()

if (CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(pollinator-gui PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

install(TARGETS pollinator-gui
    RUNTIME DESTINATION bin
    BUNDLE DESTINATION .
)
