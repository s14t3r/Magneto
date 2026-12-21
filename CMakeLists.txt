cmake_minimum_required(VERSION 3.21)
project(MagnetoPress LANGUAGES CXX)

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR MSVC_CXX_ARCHITECTURE_ID MATCHES "ARM")
  message(FATAL_ERROR "Use the x64 Native Tools Command Prompt for Visual Studio.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(VICEHOOK_SDK "$ENV{VICEHOOK_SDK}" CACHE PATH "ViceHook SDK directory")
file(TO_CMAKE_PATH "${VICEHOOK_SDK}" VICEHOOK_SDK)
include(CTest)

set(sdk_files inc/natives.h lib/ViceHook.lib)
if(BUILD_TESTING)
  list(APPEND sdk_files sim/CMakeLists.txt)
endif()
foreach(file IN LISTS sdk_files)
  if(NOT EXISTS "${VICEHOOK_SDK}/${file}")
    message(FATAL_ERROR
      "Missing ${file}. Set VICEHOOK_SDK or pass -DVICEHOOK_SDK=<path> "
      "to the extracted ViceHook SDK directory.")
  endif()
endforeach()

function(configure_plugin_target target)
  target_include_directories(${target} PRIVATE "${VICEHOOK_SDK}/inc")
  target_link_libraries(${target} PRIVATE "${VICEHOOK_SDK}/lib/ViceHook.lib")
  target_compile_definitions(${target} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_compile_options(${target} PRIVATE /W4 /WX /utf-8)
endfunction()

# Keep OverkillVI's C++20 requirements local to its translation unit.
add_library(MagnetoPed OBJECT ped_damage.cpp)
set_target_properties(MagnetoPed PROPERTIES CXX_STANDARD 20)
target_compile_definitions(MagnetoPed PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(MagnetoPed PRIVATE /W3 /utf-8 /EHsc)
target_include_directories(MagnetoPed PRIVATE
  "${VICEHOOK_SDK}/inc" vendor/OverkillVI vendor/OverkillVI/include)

add_library(MagnetoPress SHARED press.cpp $<TARGET_OBJECTS:MagnetoPed>)
configure_plugin_target(MagnetoPress)
set_target_properties(MagnetoPress PROPERTIES SUFFIX ".asi")

if(BUILD_TESTING)
  add_subdirectory("${VICEHOOK_SDK}/sim" vhsim-build)
  add_executable(PressTest press_test.cpp)
  configure_plugin_target(PressTest)
  # The simulator's ViceHook.dll must sit beside the test executable.
  add_dependencies(PressTest vhsim_vicehook)
  set_target_properties(PressTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/vhsim$<0:>")
  add_test(NAME PressTest COMMAND PressTest)
  add_executable(OccupantTest occupant_test.cpp)
  configure_plugin_target(OccupantTest)
  add_dependencies(OccupantTest vhsim_vicehook)
  set_target_properties(OccupantTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/vhsim$<0:>")
  add_test(NAME OccupantTest COMMAND OccupantTest)
  add_executable(RamCarrierTest ram_carrier_test.cpp)
  configure_plugin_target(RamCarrierTest)
  add_dependencies(RamCarrierTest vhsim_vicehook)
  set_target_properties(RamCarrierTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/vhsim$<0:>")
  add_test(NAME RamCarrierTest COMMAND RamCarrierTest)
  add_executable(PedAdapterTest ped_adapter_test.cpp)
  set_target_properties(PedAdapterTest PROPERTIES CXX_STANDARD 20
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/vhsim$<0:>")
  target_compile_definitions(PedAdapterTest PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_compile_options(PedAdapterTest PRIVATE /W3 /utf-8 /EHsc)
  target_include_directories(PedAdapterTest PRIVATE
    "${VICEHOOK_SDK}/inc" vendor/OverkillVI vendor/OverkillVI/include)
  target_link_libraries(PedAdapterTest PRIVATE "${VICEHOOK_SDK}/lib/ViceHook.lib")
  add_dependencies(PedAdapterTest vhsim_vicehook)
  add_test(NAME PedAdapterTest COMMAND PedAdapterTest)
endif()

install(TARGETS MagnetoPress RUNTIME DESTINATION mods)
install(FILES main.lua manifest.ini ped_effects.ini DESTINATION mods/scripts/magneto)
install(FILES
  VICEHOOK-MIT.txt
  VICEHOOK-NOTICE.md
  vendor/OverkillVI/LICENSE
  vendor/OverkillVI/CREDITS.md
  vendor/OverkillVI/LICENSES/VISE-MIT.txt
  DESTINATION mods/scripts/magneto/licenses)
