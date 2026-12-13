cmake_minimum_required(VERSION 3.21)
project(LibreRED VERSION 0.1.0 LANGUAGES CXX)

# LibreRED: reverse electrodialysis (and electrodialysis) bench, PCCell RED/BED systems.
# Layout:  src/core  library: MCC data acquisition (vendor library loaded at run time), Modbus RTU (conductivity
#                    transmitters), the power supply over serial, the station (channels, scaling, logging), simulator
#          src/cli   LibreREDCLI: devices, single readings and a simulated run from the command line (JSON)
#          tests     QtTest unit tests (synthetic data only)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

option(LIBRERED_TESTS "Build the tests" ON)
option(LIBRERED_GUI "Build the program window" ON)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core SerialPort)

add_compile_definitions(LIBRERED_VERSION="${PROJECT_VERSION}")
if(MSVC)
  add_compile_options(/W4 /permissive- /utf-8)
  add_compile_definitions(_USE_MATH_DEFINES NOMINMAX)
else()
  add_compile_options(-Wall -Wextra)
endif()

file(GLOB_RECURSE CORE_SOURCES CONFIGURE_DEPENDS src/core/*.cpp src/core/*.h)
add_library(librered_core STATIC ${CORE_SOURCES})
target_include_directories(librered_core PUBLIC src)
target_link_libraries(librered_core PUBLIC Qt6::Core Qt6::SerialPort)
# USB-HID multimeters: system libraries only
if(WIN32)
  target_link_libraries(librered_core PUBLIC hid setupapi)
elseif(APPLE)
  target_link_libraries(librered_core PUBLIC "-framework IOKit" "-framework CoreFoundation")
endif()

add_executable(librered-cli src/cli/main.cpp)
target_link_libraries(librered-cli PRIVATE librered_core)
set_target_properties(librered-cli PROPERTIES OUTPUT_NAME LibreREDCLI)

if(LIBRERED_GUI)
  find_package(Qt6 REQUIRED COMPONENTS Gui Widgets)
  file(GLOB GUI_SOURCES CONFIGURE_DEPENDS src/gui/*.cpp src/gui/*.h)
  qt_add_executable(librered-gui WIN32 MACOSX_BUNDLE ${GUI_SOURCES})
  # the stylesheet and the bundled fonts (Inter, JetBrains Mono: SIL Open Font License 1.1)
  qt_add_resources(librered-gui res PREFIX "/" BASE resources FILES resources/theme.qss
                   resources/fonts/Inter-Regular.ttf resources/fonts/Inter-Medium.ttf resources/fonts/Inter-SemiBold.ttf
                   resources/fonts/Inter-Bold.ttf resources/fonts/JetBrainsMono-Regular.ttf
                   resources/fonts/JetBrainsMono-SemiBold.ttf resources/fonts/Inter-OFL.txt
                   resources/fonts/JetBrainsMono-OFL.txt)
  target_link_libraries(librered-gui PRIVATE librered_core Qt6::Gui Qt6::Widgets)
  set_target_properties(librered-gui PROPERTIES OUTPUT_NAME LibreRED)
endif()

if(LIBRERED_TESTS)
  enable_testing()
  find_package(Qt6 REQUIRED COMPONENTS Test)
  file(GLOB TEST_SOURCES CONFIGURE_DEPENDS tests/test_*.cpp)
  foreach(src ${TEST_SOURCES})
    get_filename_component(name ${src} NAME_WE)
    add_executable(${name} ${src})
    target_link_libraries(${name} PRIVATE librered_core Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
  endforeach()
endif()
