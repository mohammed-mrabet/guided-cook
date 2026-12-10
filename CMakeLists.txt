cmake_minimum_required(VERSION 3.16)
project(guided_cook VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(GC_BUILD_TESTS "Construire les tests GoogleTest" ON)
option(GC_WERROR "Avertissements traités comme des erreurs" ON)
set(GC_SANITIZE "" CACHE STRING "Sanitizers, par exemple address,undefined")

include(FetchContent)
find_package(Threads REQUIRED)

# --- Dépendances : paquets installés (Conan, système) sinon téléchargement par FetchContent
find_package(nlohmann_json 3.10 QUIET)
if(NOT nlohmann_json_FOUND)
  FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz)
  FetchContent_MakeAvailable(json)
endif()

function(gc_warnings target)
  target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual -Wnull-dereference)
  if(GC_WERROR)
    target_compile_options(${target} PRIVATE -Werror)
  endif()
endfunction()

if(GC_SANITIZE)
  add_compile_options(-fsanitize=${GC_SANITIZE} -fno-omit-frame-pointer)
  add_link_options(-fsanitize=${GC_SANITIZE})
endif()

# --- Bibliothèque : configuration, moteur, couche matérielle
add_library(gc_core
  src/config/recipe_loader.cpp
  src/core/recipe_engine.cpp
  src/hal/simulated_power_stage.cpp
  src/hal/protocol.cpp
  src/hal/serial_port.cpp
  src/hal/uart_power_stage.cpp
  src/hal/board_emulator.cpp
  src/hal/can.cpp)
target_include_directories(gc_core PUBLIC include)
target_link_libraries(gc_core PUBLIC Threads::Threads PRIVATE nlohmann_json::nlohmann_json util)
gc_warnings(gc_core)

# --- Application
add_executable(guided_cook app/main.cpp)
target_link_libraries(guided_cook PRIVATE gc_core)
gc_warnings(guided_cook)
install(TARGETS guided_cook RUNTIME DESTINATION bin)
install(DIRECTORY recipes/ DESTINATION share/guided_cook/recipes)

# --- Tests
if(GC_BUILD_TESTS)
  enable_testing()
  find_package(GTest CONFIG QUIET)
  if(NOT TARGET GTest::gmock)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(googletest URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip)
    FetchContent_MakeAvailable(googletest)
  endif()
  include(GoogleTest)
  file(GLOB GC_TEST_SOURCES CONFIGURE_DEPENDS tests/unit/*.cpp tests/integration/*.cpp)
  add_executable(gc_tests ${GC_TEST_SOURCES})
  target_link_libraries(gc_tests PRIVATE gc_core GTest::gmock_main)
  target_include_directories(gc_tests PRIVATE tests/support)
  target_compile_definitions(gc_tests PRIVATE GC_RECIPES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/recipes")
  gtest_discover_tests(gc_tests DISCOVERY_MODE PRE_TEST)
endif()
