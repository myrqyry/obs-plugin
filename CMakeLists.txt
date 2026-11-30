cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})
include(starter-features)

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" OFF)
option(ENABLE_QT "Use Qt functionality" OFF)
option(ENABLE_TESTS "Build the starter regression tests" OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(compilerconfig)
include(defaults)
include(helpers)

add_library(${CMAKE_PROJECT_NAME} MODULE)

if(NOT TARGET OBS::libobs)
  find_package(libobs REQUIRED)
endif()
target_link_libraries(plugin-support PUBLIC OBS::libobs)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs)

if(ENABLE_FRONTEND_API)
  if(NOT TARGET OBS::obs-frontend-api)
    find_package(obs-frontend-api REQUIRED)
  endif()
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::obs-frontend-api)
endif()

if(ENABLE_QT)
  find_package(Qt6 REQUIRED COMPONENTS Widgets Core)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Qt6::Core Qt6::Widgets)
  target_compile_options(
    ${CMAKE_PROJECT_NAME}
    PRIVATE $<$<CXX_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
  )
  set_target_properties(
    ${CMAKE_PROJECT_NAME}
    PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON
  )
endif()

target_sources(${CMAKE_PROJECT_NAME} PRIVATE src/plugin-main.c)

# Unselected features have no compiled code or linked dependencies.
foreach(_feature IN LISTS STARTER_FEATURES)
  string(REPLACE "-" "_" _define "${_feature}")
  string(TOUPPER "${_define}" _define)
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE "src/features/${_feature}.cpp")
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE "STARTER_${_define}")
endforeach()
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE STARTER_MODULE_ID="${_name}")

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})

if(ENABLE_TESTS)
  enable_testing()
  add_executable(template-logging-test tests/logging.c)
  target_link_libraries(template-logging-test PRIVATE plugin-support)
  add_test(NAME logging-format COMMAND template-logging-test)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(template-module-test tests/module-load.c)
    target_link_libraries(template-module-test PRIVATE OBS::libobs)
    target_compile_definitions(template-module-test PRIVATE STARTER_MODULE_ID="${_name}")
    if(STARTER_FEATURES)
      target_sources(template-module-test PRIVATE tests/features.c)
      target_compile_definitions(template-module-test PRIVATE STARTER_HAS_FEATURES)
      foreach(_feature IN LISTS STARTER_FEATURES)
        string(REPLACE "-" "_" _define "${_feature}")
        string(TOUPPER "${_define}" _define)
        target_compile_definitions(template-module-test PRIVATE "STARTER_${_define}")
      endforeach()
    endif()
    add_test(NAME module-load COMMAND template-module-test
      "$<TARGET_FILE:${CMAKE_PROJECT_NAME}>" "${CMAKE_CURRENT_SOURCE_DIR}/data")
    # Relocated SDKs can have baked-in data paths from the machine that
    # built them. OBS also searches the process cwd for share/obs/libobs.
    set(STARTER_TEST_SDK_PREFIX "" CACHE PATH "Exact SDK prefix for native feature test assets")
    if(STARTER_FEATURES AND STARTER_TEST_SDK_PREFIX)
      if(NOT EXISTS "${STARTER_TEST_SDK_PREFIX}/share/obs/libobs/default.effect")
        message(FATAL_ERROR "Selected test SDK does not contain libobs graphics assets")
      endif()
      set_tests_properties(module-load PROPERTIES WORKING_DIRECTORY "${STARTER_TEST_SDK_PREFIX}")
      target_compile_definitions(template-module-test PRIVATE
        STARTER_TEST_LIBOBS_DATA="${STARTER_TEST_SDK_PREFIX}/share/obs/libobs/default.effect")
    endif()
  endif()
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_definitions(template-logging-test PRIVATE TEST_WRAP_MALLOC)
    target_link_options(template-logging-test PRIVATE "LINKER:--wrap=malloc")
    add_test(NAME logging-allocation-failure COMMAND template-logging-test oom)
  endif()
endif()
