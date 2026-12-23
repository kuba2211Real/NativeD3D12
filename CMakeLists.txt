cmake_minimum_required(VERSION 3.20)
project(NativeD3D12 VERSION 0.1.0 LANGUAGES CXX)

option(NATIVED3D12_BUILD_TESTS "Build NativeD3D12 milestone tests" ON)
option(NATIVED3D12_BUILD_GUI "Build the Qt .exe launcher" ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Public D3D12/DXGI declarations only. Wine is not linked into the renderer.
find_path(NATIVED3D12_WINE_WINDOWS_INCLUDE_DIR d3d12.h
    HINTS /usr/include/wine /usr/include/wine/wine /usr/include/wine/windows
    PATH_SUFFIXES windows wine/windows)
if(NOT NATIVED3D12_WINE_WINDOWS_INCLUDE_DIR OR
   NOT EXISTS "${NATIVED3D12_WINE_WINDOWS_INCLUDE_DIR}/dxgi1_6.h")
    message(FATAL_ERROR "D3D12/DXGI headers are required (install Wine development headers).")
endif()
get_filename_component(NATIVED3D12_WINE_INCLUDE_DIR
    "${NATIVED3D12_WINE_WINDOWS_INCLUDE_DIR}" DIRECTORY)
get_filename_component(NATIVED3D12_WINE_INCLUDE_ROOT
    "${NATIVED3D12_WINE_INCLUDE_DIR}" DIRECTORY)
set(NATIVED3D12_INCLUDE_DIRS
    "${NATIVED3D12_WINE_WINDOWS_INCLUDE_DIR}"
    "${NATIVED3D12_WINE_INCLUDE_DIR}"
    "${NATIVED3D12_WINE_INCLUDE_ROOT}")

find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBDRM REQUIRED IMPORTED_TARGET libdrm)
pkg_check_modules(LIBDRM_AMDGPU REQUIRED IMPORTED_TARGET libdrm_amdgpu)
find_program(NATIVED3D12_WINEBUILD winebuild REQUIRED)

add_library(natived3d12 SHARED
    src/abi/guid_definitions.cpp
    src/backend/drm_runtime.cpp
    src/dxgi/factory.cpp
    src/dxgi/adapter.cpp
    src/d3d12/command_objects.cpp
    src/d3d12/command_queue.cpp
    src/d3d12/device.cpp)
add_library(NativeD3D12::runtime ALIAS natived3d12)
target_include_directories(natived3d12
    PUBLIC ${NATIVED3D12_INCLUDE_DIRS}
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(natived3d12 PRIVATE PkgConfig::LIBDRM PkgConfig::LIBDRM_AMDGPU)
target_compile_definitions(natived3d12 PUBLIC NATIVED3D12_WINE_HEADERS=1)
target_compile_options(natived3d12 PRIVATE
    -Wall -Wextra -Wpedantic -fpermissive -Wno-ignored-attributes -Wno-pedantic)
set_target_properties(natived3d12 PROPERTIES
    OUTPUT_NAME natived3d12 VERSION ${PROJECT_VERSION} SOVERSION 0)

function(add_natived3d12_wine_builtin module)
    set(spec "${CMAKE_CURRENT_SOURCE_DIR}/src/wine/${module}.spec")
    set(assembly "${CMAKE_CURRENT_BINARY_DIR}/${module}_wine_builtin.S")
    add_custom_command(OUTPUT "${assembly}"
        COMMAND "${NATIVED3D12_WINEBUILD}" --dll --external-symbols --entry=DllMain
            -F "${module}.dll" -E "${spec}" -o "${assembly}"
        DEPENDS "${spec}"
        VERBATIM)
    set_source_files_properties("${assembly}" PROPERTIES GENERATED TRUE)
    add_library("natived3d12_${module}_builtin" MODULE
        "${assembly}" src/wine/dllmain.cpp)
    target_include_directories("natived3d12_${module}_builtin" PRIVATE ${NATIVED3D12_INCLUDE_DIRS})
    target_compile_options("natived3d12_${module}_builtin" PRIVATE
        -fpermissive -Wno-ignored-attributes -Wno-pedantic)
    target_link_libraries("natived3d12_${module}_builtin" PRIVATE natived3d12)
    set_target_properties("natived3d12_${module}_builtin" PROPERTIES
        PREFIX ""
        OUTPUT_NAME "${module}"
        SUFFIX ".dll.so"
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/wine_modules"
        BUILD_RPATH "$ORIGIN/.."
        INSTALL_RPATH "$ORIGIN/../..")
    install(TARGETS "natived3d12_${module}_builtin"
        LIBRARY DESTINATION lib/natived3d12/wine)
endfunction()

add_natived3d12_wine_builtin(d3d12)
add_natived3d12_wine_builtin(dxgi)

if(NATIVED3D12_BUILD_GUI)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets)
    add_executable(natived3d12-launcher src/gui/launcher.cpp)
    target_link_libraries(natived3d12-launcher PRIVATE Qt6::Widgets)
    target_compile_options(natived3d12-launcher PRIVATE -Wall -Wextra -Wpedantic)
    set_target_properties(natived3d12-launcher PROPERTIES POSITION_INDEPENDENT_CODE ON)
    install(TARGETS natived3d12-launcher RUNTIME DESTINATION bin)
    install(FILES packaging/natived3d12.desktop DESTINATION share/applications)
endif()

if(NATIVED3D12_BUILD_TESTS)
    include(CTest)
    add_executable(natived3d12_tests tests/runtime_tests.cpp)
    target_include_directories(natived3d12_tests PRIVATE
        ${NATIVED3D12_INCLUDE_DIRS} "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(natived3d12_tests PRIVATE NativeD3D12::runtime)
    target_compile_options(natived3d12_tests PRIVATE
        -Wall -Wextra -Wpedantic -fpermissive -Wno-ignored-attributes -Wno-pedantic)
    foreach(test_name IN ITEMS com_factory adapter_enumeration command_objects d3d12_device gpu_detection command_queue)
        add_test(NAME "${test_name}" COMMAND natived3d12_tests "${test_name}")
    endforeach()
    set_tests_properties(d3d12_device gpu_detection command_queue PROPERTIES SKIP_RETURN_CODE 77)
endif()

install(TARGETS natived3d12 LIBRARY DESTINATION lib)
