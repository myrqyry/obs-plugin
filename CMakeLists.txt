cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" OFF)
option(ENABLE_QT "Use Qt functionality" OFF)
option(STARTER_ENABLE_CUDA_GL_EDGE "Build optional direct CUDA/OpenGL edge filter" OFF)
option(STARTER_ENABLE_ONNX_EDGE "Enable local ONNX edge model mode in gpu-worker-filter" OFF)
option(STARTER_ENABLE_RUST_PIXELS "Use optional Rust pixel kernels (native Linux x86_64)" OFF)
option(ENABLE_TESTS "Build the starter regression tests" OFF)
option(
  STARTER_ENABLE_PORTABLE_TESTS
  "Build only the SDK-independent runtime primitive test when ENABLE_TESTS is off"
  OFF
)
option(STARTER_ENABLE_HEADLESS_TESTS "Build native libobs audio and module tests without graphics" OFF)
option(STARTER_ENABLE_HOST_PROBE "Build the non-distributed OBS frontend test module" OFF)
if("native-dock" IN_LIST STARTER_FEATURES)
  set(ENABLE_FRONTEND_API ON)
  set(ENABLE_QT ON)
endif()
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(STARTER_EXTERNAL_SDK_VERSION "" CACHE STRING "Exact OBS SDK version supplied by shared CI")
# Oldest supported libobs API (major.minor). OBS rejects plugins compiled
# against a newer API (libobs/obs-module.c), so release artifacts must be
# built against the OLDEST supported headers, not the newest installed SDK.
# The default follows buildspec.json's legacy obs-studio pin; matching
# digits are compared as major*1000+minor. An empty or "0.0" value disables
# the floor check (legacy upstream path).
string(JSON _starter_buildspec_obs_version GET "${buildspec}" dependencies obs-studio version)
string(REGEX MATCH "^[0-9]+\\.[0-9]+" _starter_buildspec_obs_api "${_starter_buildspec_obs_version}")
if(NOT _starter_buildspec_obs_api)
  message(FATAL_ERROR "buildspec obs-studio version must begin with major.minor: '${_starter_buildspec_obs_version}'")
endif()
set(
  STARTER_MIN_LIBOBS_API
  "${_starter_buildspec_obs_api}"
  CACHE STRING
  "Oldest supported libobs API as major.minor (empty disables the check; defaults to buildspec obs-studio major.minor)"
)
option(
  STARTER_STRICT_LIBOBS_FLOOR
  "Fail configure unless selected libobs headers match STARTER_MIN_LIBOBS_API exactly (release builds)"
  OFF
)
option(STARTER_SHARED_PACKAGE "Install only the module and resources for shared package staging" OFF)
include(compilerconfig)
include(external-sdk)
include(defaults)
include(helpers)

add_library(${CMAKE_PROJECT_NAME} MODULE)

if(NOT TARGET OBS::libobs)
  find_package(libobs REQUIRED)
endif()
target_link_libraries(plugin-support PUBLIC OBS::libobs)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs)

# Report (and optionally enforce) the libobs API this build targets. The
# headers are the authority: find_package(libobs) version numbers describe
# the package, not necessarily the compiled-in LIBOBS_API_VER.
if(STARTER_MIN_LIBOBS_API AND NOT STARTER_MIN_LIBOBS_API STREQUAL "0.0")
  if(NOT STARTER_MIN_LIBOBS_API MATCHES "^[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "STARTER_MIN_LIBOBS_API must be major.minor, got '${STARTER_MIN_LIBOBS_API}'")
  endif()
  string(REPLACE "." ";" _starter_min_parts "${STARTER_MIN_LIBOBS_API}")
  list(GET _starter_min_parts 0 _starter_min_major)
  list(GET _starter_min_parts 1 _starter_min_minor)
  math(EXPR _starter_min_scaled "${_starter_min_major} * 1000 + ${_starter_min_minor}")
  set(_starter_obs_config "")
  get_target_property(
    _starter_libobs_includes OBS::libobs INTERFACE_INCLUDE_DIRECTORIES
  )
  if(_starter_libobs_includes)
    foreach(_starter_include IN LISTS _starter_libobs_includes)
      if(EXISTS "${_starter_include}/obs-config.h")
        set(_starter_obs_config "${_starter_include}/obs-config.h")
        break()
      endif()
    endforeach()
  endif()
  if(_starter_obs_config)
    file(STRINGS "${_starter_obs_config}" _starter_config_lines REGEX "LIBOBS_API_(MAJOR|MINOR)_VER[ \t]+[0-9]+")
    set(_starter_api_major "")
    set(_starter_api_minor "")
    foreach(_starter_line IN LISTS _starter_config_lines)
      if(_starter_line MATCHES "LIBOBS_API_MAJOR_VER[ \t]+([0-9]+)")
        set(_starter_api_major "${CMAKE_MATCH_1}")
      elseif(_starter_line MATCHES "LIBOBS_API_MINOR_VER[ \t]+([0-9]+)")
        set(_starter_api_minor "${CMAKE_MATCH_1}")
      endif()
    endforeach()
    if(_starter_api_major STREQUAL "" OR _starter_api_minor STREQUAL "")
      message(
        WARNING
        "Could not parse LIBOBS_API_VER from ${_starter_obs_config}; "
        "build against the oldest supported OBS headers for release artifacts"
      )
    else()
      math(EXPR _starter_api_scaled "${_starter_api_major} * 1000 + ${_starter_api_minor}")
      message(
        STATUS
        "libobs API target: ${_starter_api_major}.${_starter_api_minor} "
        "(supported floor ${STARTER_MIN_LIBOBS_API})"
      )
      if(_starter_api_scaled LESS _starter_min_scaled)
        if(STARTER_STRICT_LIBOBS_FLOOR)
          message(
            FATAL_ERROR
            "Selected libobs headers ${_starter_api_major}.${_starter_api_minor} are older than the "
            "declared floor ${STARTER_MIN_LIBOBS_API}"
          )
        else()
          message(
            WARNING
            "Selected libobs headers ${_starter_api_major}.${_starter_api_minor} are older than the "
            "declared floor ${STARTER_MIN_LIBOBS_API}"
          )
        endif()
      elseif(STARTER_STRICT_LIBOBS_FLOOR AND NOT _starter_api_scaled EQUAL _starter_min_scaled)
        message(
          FATAL_ERROR
          "Selected libobs headers ${_starter_api_major}.${_starter_api_minor} are newer than the "
          "declared floor ${STARTER_MIN_LIBOBS_API}. OBS rejects binaries built against a newer "
          "libobs API on older hosts; build with headers matching the floor or declare the target "
          "floor explicitly"
        )
      endif()
    endif()
  else()
    message(WARNING "No obs-config.h found via OBS::libobs includes; libobs API floor not checked")
  endif()
endif()

if(ENABLE_FRONTEND_API)
  if(NOT TARGET OBS::obs-frontend-api)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND libobs_DIR)
      # Avoid silently mixing an explicitly selected libobs with another
      # installation's frontend ABI.
      find_package(obs-frontend-api REQUIRED CONFIG PATHS "${libobs_DIR}/../obs-frontend-api" NO_DEFAULT_PATH)
    else()
      find_package(obs-frontend-api REQUIRED)
    endif()
  endif()
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::obs-frontend-api)
endif()

if(ENABLE_QT)
  if(NOT TARGET Qt6::Widgets OR NOT TARGET Qt6::Core)
    find_package(Qt6 REQUIRED COMPONENTS Widgets Core)
  endif()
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
if(
  "audio-analysis" IN_LIST STARTER_FEATURES
  OR "async-video" IN_LIST STARTER_FEATURES
  OR "async-video-filter" IN_LIST STARTER_FEATURES
  OR "gpu-capture" IN_LIST STARTER_FEATURES
  OR "gpu-worker-filter" IN_LIST STARTER_FEATURES
)
  find_package(Threads REQUIRED)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Threads::Threads)
endif()

if(STARTER_ENABLE_RUST_PIXELS)
  include(rust-pixels)
  if(
    "gpu-capture" IN_LIST STARTER_FEATURES
    OR "async-video-filter" IN_LIST STARTER_FEATURES
    OR "gpu-worker-filter" IN_LIST STARTER_FEATURES
  )
    starter_link_rust_pixels(${CMAKE_PROJECT_NAME})
  endif()
endif()

if(STARTER_ENABLE_ONNX_EDGE)
  if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_CROSSCOMPILING OR NOT "gpu-worker-filter" IN_LIST STARTER_FEATURES)
    message(FATAL_ERROR "ONNX edge mode requires native Linux and gpu-worker-filter")
  endif()
  set(STARTER_ONNX_INCLUDE_DIR "" CACHE PATH "Existing ONNX Runtime C API 17 header directory")
  if(NOT EXISTS "${STARTER_ONNX_INCLUDE_DIR}/onnxruntime_c_api.h")
    message(FATAL_ERROR "Set STARTER_ONNX_INCLUDE_DIR to a local ONNX Runtime SDK include directory")
  endif()
  target_include_directories(${CMAKE_PROJECT_NAME} SYSTEM PRIVATE "${STARTER_ONNX_INCLUDE_DIR}")
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE STARTER_ONNX_EDGE)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_DL_LIBS})
endif()

if(STARTER_ENABLE_CUDA_GL_EDGE)
  if(NOT STARTER_ENABLE_ONNX_EDGE)
    message(FATAL_ERROR "Direct CUDA GL requires STARTER_ENABLE_ONNX_EDGE")
  endif()
  find_package(CUDAToolkit REQUIRED)
  set(STARTER_CUDA_GL_ARCH "sm_75" CACHE STRING "CUDA architecture for direct GL filter")
  if(NOT STARTER_CUDA_GL_ARCH MATCHES "^sm_[0-9]+[a-z]?$")
    message(FATAL_ERROR "Invalid STARTER_CUDA_GL_ARCH")
  endif()
  set(_cuda_obj "${CMAKE_CURRENT_BINARY_DIR}/starter-cuda-gl-edge.o")
  file(
    GLOB _cuda_headers
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/runtime/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/runtime/*.cuh"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/runtime/*.h"
  )
  add_custom_command(
    OUTPUT "${_cuda_obj}"
    COMMAND
      "${CUDAToolkit_NVCC_EXECUTABLE}" -std=c++17 -O3 --fmad=false -arch=${STARTER_CUDA_GL_ARCH}
      -Xcompiler=-fPIC,-fvisibility=hidden "$<$<BOOL:${STARTER_ENABLE_RUST_PIXELS}>:-DSTARTER_RUST_PIXELS>"
      "-DSTARTER_MODULE_ID=\"${_name}\"" "-I${STARTER_ONNX_INCLUDE_DIR}"
      "$<$<BOOL:$<TARGET_PROPERTY:OBS::libobs,INTERFACE_INCLUDE_DIRECTORIES>>:-I$<JOIN:$<TARGET_PROPERTY:OBS::libobs,INTERFACE_INCLUDE_DIRECTORIES>,;-I>>"
      -c "${CMAKE_CURRENT_SOURCE_DIR}/src/features/cuda-gl-edge.cu" -o "${_cuda_obj}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/features/cuda-gl-edge.cu" ${_cuda_headers}
    VERBATIM
    COMMAND_EXPAND_LISTS
  )
  set_source_files_properties("${_cuda_obj}" PROPERTIES GENERATED TRUE EXTERNAL_OBJECT TRUE)
  target_sources(${CMAKE_PROJECT_NAME} PRIVATE "${_cuda_obj}")
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE STARTER_CUDA_GL_EDGE)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE CUDA::cudart)
endif()

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})

if(ENABLE_TESTS OR STARTER_ENABLE_PORTABLE_TESTS OR STARTER_ENABLE_HEADLESS_TESTS)
  enable_testing()
  find_package(Threads REQUIRED)
  add_executable(template-runtime-test tests/runtime.cpp)
  target_include_directories(template-runtime-test PRIVATE src)
  target_link_libraries(template-runtime-test PRIVATE Threads::Threads)
  if(STARTER_ENABLE_RUST_PIXELS)
    starter_link_rust_pixels(template-runtime-test)
    starter_add_rust_pixel_tests()
  endif()
  add_test(NAME runtime-primitives COMMAND template-runtime-test)
  set_tests_properties(runtime-primitives PROPERTIES TIMEOUT 60)
  if(UNIX)
    add_executable(template-posix-child-test tests/posix-child.cpp)
    target_include_directories(template-posix-child-test PRIVATE src)
    target_link_libraries(template-posix-child-test PRIVATE Threads::Threads)
    add_test(NAME posix-child COMMAND template-posix-child-test)
    set_tests_properties(posix-child PROPERTIES TIMEOUT 10)
  endif()
endif()

if(ENABLE_TESTS)
  if(STARTER_ENABLE_ONNX_EDGE)
    set(STARTER_TEST_ONNX_RUNTIME "" CACHE FILEPATH "Local ONNX Runtime library for actual model test")
    set(STARTER_TEST_ONNX_MODEL "" CACHE FILEPATH "Local fixed-shape PiDiNet ONNX model for actual model test")
    set(STARTER_TEST_MODNET_MODEL "" CACHE FILEPATH "Optional local MODNet model for profile qualification")
    set(STARTER_TEST_MODNET_REFERENCE "" CACHE FILEPATH "Optional independent MODNet RGBA oracle")
    if(STARTER_TEST_MODNET_MODEL AND (NOT STARTER_TEST_ONNX_RUNTIME OR NOT STARTER_TEST_ONNX_MODEL))
      message(FATAL_ERROR "MODNet tests require the existing PiDiNet/runtime test paths")
    endif()
    if(STARTER_TEST_MODNET_REFERENCE AND NOT STARTER_TEST_MODNET_MODEL)
      message(FATAL_ERROR "MODNet reference requires MODNet model")
    endif()
    set(STARTER_TEST_ANIMEGAN_MODEL "" CACHE FILEPATH "Optional local AnimeGAN model for profile qualification")
    set(STARTER_TEST_ANIMEGAN_REFERENCE "" CACHE FILEPATH "Optional independent AnimeGAN RGBA oracle")
    if(STARTER_TEST_ANIMEGAN_MODEL AND (NOT STARTER_TEST_ONNX_RUNTIME OR NOT STARTER_TEST_ONNX_MODEL))
      message(FATAL_ERROR "AnimeGAN tests require the existing PiDiNet/runtime test paths")
    endif()
    if(STARTER_TEST_ANIMEGAN_REFERENCE AND NOT STARTER_TEST_ANIMEGAN_MODEL)
      message(FATAL_ERROR "AnimeGAN reference requires AnimeGAN model")
    endif()
    set(STARTER_TEST_IAT_MODEL "" CACHE FILEPATH "Optional local IAT model for profile qualification")
    set(STARTER_TEST_IAT_REFERENCE "" CACHE FILEPATH "Optional independent IAT RGBA oracle")
    if(STARTER_TEST_IAT_MODEL AND (NOT STARTER_TEST_ONNX_RUNTIME OR NOT STARTER_TEST_ONNX_MODEL))
      message(FATAL_ERROR "IAT tests require the existing PiDiNet/runtime test paths")
    endif()
    if(STARTER_TEST_IAT_REFERENCE AND NOT STARTER_TEST_IAT_MODEL)
      message(FATAL_ERROR "IAT reference requires IAT model")
    endif()
    set(STARTER_TEST_IAT_EXPOSURE_MODEL "" CACHE FILEPATH "Optional local IAT exposure model for profile qualification")
    set(STARTER_TEST_IAT_EXPOSURE_REFERENCE "" CACHE FILEPATH "Optional independent IAT exposure RGBA oracle")
    if(STARTER_TEST_IAT_EXPOSURE_MODEL AND (NOT STARTER_TEST_ONNX_RUNTIME OR NOT STARTER_TEST_ONNX_MODEL))
      message(FATAL_ERROR "IAT exposure tests require the existing PiDiNet/runtime test paths")
    endif()
    if(STARTER_TEST_IAT_EXPOSURE_REFERENCE AND NOT STARTER_TEST_IAT_EXPOSURE_MODEL)
      message(FATAL_ERROR "IAT exposure reference requires IAT exposure model")
    endif()
    option(STARTER_TEST_DIRECT_GL "Run physical NVIDIA OpenGL direct filter test" OFF)
    option(STARTER_TEST_CUDA_BINDING "Exercise persistent CUDA tensor binding in model tests" OFF)
    set(STARTER_TEST_ONNX_PROVIDER "cpu" CACHE STRING "Explicit ONNX test provider: cpu or cuda")
    if(NOT STARTER_TEST_ONNX_PROVIDER MATCHES "^(cpu|cuda)$")
      message(FATAL_ERROR "Invalid STARTER_TEST_ONNX_PROVIDER")
    endif()
    if(
      (STARTER_TEST_ONNX_RUNTIME AND NOT STARTER_TEST_ONNX_MODEL)
      OR (STARTER_TEST_ONNX_MODEL AND NOT STARTER_TEST_ONNX_RUNTIME)
    )
      message(FATAL_ERROR "Specify both actual-model test paths or neither")
    endif()
    if(
      STARTER_TEST_DIRECT_GL
      AND
        (
          NOT STARTER_ENABLE_CUDA_GL_EDGE
          OR NOT STARTER_TEST_ONNX_PROVIDER STREQUAL "cuda"
          OR NOT STARTER_TEST_ONNX_RUNTIME
          OR NOT STARTER_TEST_ONNX_MODEL
        )
    )
      message(FATAL_ERROR "Direct GL test requires enabled filter, CUDA and both actual-model test paths")
    endif()
    add_executable(template-onnx-test tests/onnx-model.cpp)
    target_include_directories(template-onnx-test PRIVATE src)
    target_include_directories(template-onnx-test SYSTEM PRIVATE "${STARTER_ONNX_INCLUDE_DIR}")
    target_link_libraries(template-onnx-test PRIVATE ${CMAKE_DL_LIBS})
    if(STARTER_ENABLE_RUST_PIXELS)
      starter_link_rust_pixels(template-onnx-test)
    endif()
    if(STARTER_TEST_ONNX_RUNTIME AND STARTER_TEST_ONNX_MODEL)
      add_test(
        NAME onnx-actual-model
        COMMAND
          template-onnx-test "${STARTER_TEST_ONNX_RUNTIME}" "${STARTER_TEST_ONNX_MODEL}" "${STARTER_TEST_ONNX_PROVIDER}"
      )
      set_tests_properties(onnx-actual-model PROPERTIES TIMEOUT 60)
      if(STARTER_TEST_CUDA_BINDING)
        if(NOT STARTER_TEST_ONNX_PROVIDER STREQUAL "cuda")
          message(FATAL_ERROR "CUDA binding test requires CUDA provider")
        endif()
        set_tests_properties(onnx-actual-model PROPERTIES ENVIRONMENT "STARTER_TEST_CUDA_BINDING=1")
      endif()
      if(STARTER_TEST_MODNET_MODEL)
        set_property(
          TEST onnx-actual-model
          APPEND
          PROPERTY ENVIRONMENT "STARTER_TEST_MODNET_MODEL=${STARTER_TEST_MODNET_MODEL}"
        )
        if(STARTER_TEST_MODNET_REFERENCE)
          set_property(
            TEST onnx-actual-model
            APPEND
            PROPERTY ENVIRONMENT "STARTER_TEST_MODNET_REFERENCE=${STARTER_TEST_MODNET_REFERENCE}"
          )
        endif()
      endif()
      if(STARTER_TEST_ANIMEGAN_MODEL)
        set_property(
          TEST onnx-actual-model
          APPEND
          PROPERTY ENVIRONMENT "STARTER_TEST_ANIMEGAN_MODEL=${STARTER_TEST_ANIMEGAN_MODEL}"
        )
        if(STARTER_TEST_ANIMEGAN_REFERENCE)
          set_property(
            TEST onnx-actual-model
            APPEND
            PROPERTY ENVIRONMENT "STARTER_TEST_ANIMEGAN_REFERENCE=${STARTER_TEST_ANIMEGAN_REFERENCE}"
          )
        endif()
      endif()
      if(STARTER_TEST_IAT_MODEL)
        set_property(
          TEST onnx-actual-model
          APPEND
          PROPERTY ENVIRONMENT "STARTER_TEST_IAT_MODEL=${STARTER_TEST_IAT_MODEL}"
        )
        if(STARTER_TEST_IAT_REFERENCE)
          set_property(
            TEST onnx-actual-model
            APPEND
            PROPERTY ENVIRONMENT "STARTER_TEST_IAT_REFERENCE=${STARTER_TEST_IAT_REFERENCE}"
          )
        endif()
      endif()
      if(STARTER_TEST_IAT_EXPOSURE_MODEL)
        set_property(
          TEST onnx-actual-model
          APPEND
          PROPERTY ENVIRONMENT "STARTER_TEST_IAT_EXPOSURE_MODEL=${STARTER_TEST_IAT_EXPOSURE_MODEL}"
        )
        if(STARTER_TEST_IAT_EXPOSURE_REFERENCE)
          set_property(
            TEST onnx-actual-model
            APPEND
            PROPERTY ENVIRONMENT "STARTER_TEST_IAT_EXPOSURE_REFERENCE=${STARTER_TEST_IAT_EXPOSURE_REFERENCE}"
          )
        endif()
      endif()
    endif()
  endif()
endif()

if(ENABLE_TESTS OR STARTER_ENABLE_HEADLESS_TESTS)
  add_executable(template-logging-test tests/logging.c)
  target_link_libraries(template-logging-test PRIVATE plugin-support)
  add_test(NAME logging-format COMMAND template-logging-test)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR STARTER_ENABLE_HEADLESS_TESTS)
    add_executable(template-runtime-obs-test tests/runtime-obs.cpp)
    target_include_directories(template-runtime-obs-test PRIVATE src)
    target_link_libraries(template-runtime-obs-test PRIVATE OBS::libobs Threads::Threads)
    add_test(NAME runtime-obs-audio COMMAND template-runtime-obs-test)
    set_tests_properties(runtime-obs-audio PROPERTIES TIMEOUT 30)
    add_executable(template-module-test tests/module-load.c)
    target_link_libraries(template-module-test PRIVATE OBS::libobs)
    target_compile_definitions(template-module-test PRIVATE STARTER_MODULE_ID="${_name}")
    set(_media_features ${STARTER_FEATURES})
    list(REMOVE_ITEM _media_features native-dock)
    foreach(_feature IN LISTS _media_features)
      string(REPLACE "-" "_" _define "${_feature}")
      string(TOUPPER "${_define}" _define)
      target_compile_definitions(template-module-test PRIVATE "STARTER_${_define}")
    endforeach()
    if(_media_features AND ENABLE_TESTS AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
      # The C probe loads a C++ module. Use the C++ link driver so sanitizer
      # builds carry the complete C++ runtime, including UBSan vptr checks.
      set_property(TARGET template-module-test PROPERTY LINKER_LANGUAGE CXX)
      target_sources(template-module-test PRIVATE tests/features.c)
      target_compile_definitions(template-module-test PRIVATE STARTER_HAS_FEATURES)
    endif()
    if(NOT ENABLE_TESTS OR NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
      target_compile_definitions(template-module-test PRIVATE STARTER_HEADLESS_PROBE)
    endif()
    if(ENABLE_TESTS AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND "gpu-capture" IN_LIST STARTER_FEATURES)
      target_sources(template-module-test PRIVATE tests/preprocess-readback.cpp)
      target_include_directories(template-module-test PRIVATE src)
      target_link_libraries(template-module-test PRIVATE Threads::Threads)
      if(STARTER_ENABLE_RUST_PIXELS)
        starter_link_rust_pixels(template-module-test)
      endif()
    endif()
    if(STARTER_ENABLE_CUDA_GL_EDGE)
      target_compile_definitions(template-module-test PRIVATE STARTER_CUDA_GL_EDGE)
      if(ENABLE_TESTS AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_compile_definitions(template-module-test PRIVATE STARTER_TEST_CUDA_CREATE_FAILURE)
        target_link_libraries(template-module-test PRIVATE Threads::Threads ${CMAKE_DL_LIBS})
        set_target_properties(template-module-test PROPERTIES ENABLE_EXPORTS ON)
      endif()
    endif()
    add_test(
      NAME module-load
      COMMAND template-module-test "$<TARGET_FILE:${CMAKE_PROJECT_NAME}>" "${CMAKE_CURRENT_SOURCE_DIR}/data"
    )
    if(STARTER_ENABLE_ONNX_EDGE AND STARTER_TEST_ONNX_RUNTIME AND STARTER_TEST_ONNX_MODEL)
      target_compile_definitions(template-module-test PRIVATE STARTER_TEST_ONNX_EDGE)
      target_sources(template-module-test PRIVATE tests/onnx-readback.cpp)
      target_include_directories(template-module-test PRIVATE src)
      target_include_directories(template-module-test SYSTEM PRIVATE "${STARTER_ONNX_INCLUDE_DIR}")
      target_link_libraries(template-module-test PRIVATE ${CMAKE_DL_LIBS})
      if(STARTER_ENABLE_RUST_PIXELS AND NOT "gpu-capture" IN_LIST STARTER_FEATURES)
        starter_link_rust_pixels(template-module-test)
      endif()
      set_tests_properties(
        module-load
        PROPERTIES
          ENVIRONMENT
            "STARTER_ONNX_RUNTIME=${STARTER_TEST_ONNX_RUNTIME};STARTER_TEST_ONNX_MODEL=${STARTER_TEST_ONNX_MODEL};STARTER_TEST_ONNX_PROVIDER=${STARTER_TEST_ONNX_PROVIDER}"
      )
    endif()
    if(STARTER_ENABLE_ONNX_EDGE AND STARTER_TEST_ONNX_RUNTIME AND STARTER_TEST_ONNX_MODEL AND STARTER_TEST_CUDA_BINDING)
      set_property(TEST module-load APPEND PROPERTY ENVIRONMENT "STARTER_TEST_CUDA_BINDING=1")
    endif()
    if(STARTER_ENABLE_ONNX_EDGE AND STARTER_TEST_MODNET_MODEL)
      set_property(
        TEST module-load
        APPEND
        PROPERTY ENVIRONMENT "STARTER_TEST_MODNET_MODEL=${STARTER_TEST_MODNET_MODEL}"
      )
    endif()
    if(STARTER_ENABLE_ONNX_EDGE AND STARTER_TEST_ANIMEGAN_MODEL)
      set_property(
        TEST module-load
        APPEND
        PROPERTY ENVIRONMENT "STARTER_TEST_ANIMEGAN_MODEL=${STARTER_TEST_ANIMEGAN_MODEL}"
      )
    endif()
    if(STARTER_ENABLE_ONNX_EDGE AND STARTER_TEST_IAT_MODEL)
      set_property(TEST module-load APPEND PROPERTY ENVIRONMENT "STARTER_TEST_IAT_MODEL=${STARTER_TEST_IAT_MODEL}")
    endif()
    if(STARTER_ENABLE_ONNX_EDGE AND STARTER_TEST_IAT_EXPOSURE_MODEL)
      set_property(
        TEST module-load
        APPEND
        PROPERTY ENVIRONMENT "STARTER_TEST_IAT_EXPOSURE_MODEL=${STARTER_TEST_IAT_EXPOSURE_MODEL}"
      )
    endif()
    if(STARTER_ENABLE_CUDA_GL_EDGE AND STARTER_TEST_DIRECT_GL)
      set_property(TEST module-load APPEND PROPERTY ENVIRONMENT "STARTER_TEST_DIRECT_GL=1")
    endif()
    # Relocated SDKs can have baked-in data paths from the machine that
    # built them. OBS also searches the process cwd for share/obs/libobs.
    set(STARTER_TEST_SDK_PREFIX "" CACHE PATH "Exact SDK prefix for native feature test assets")
    if(ENABLE_TESTS AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND _media_features AND STARTER_TEST_SDK_PREFIX)
      if(NOT EXISTS "${STARTER_TEST_SDK_PREFIX}/share/obs/libobs/default.effect")
        message(FATAL_ERROR "Selected test SDK does not contain libobs graphics assets")
      endif()
      set_tests_properties(module-load PROPERTIES WORKING_DIRECTORY "${STARTER_TEST_SDK_PREFIX}")
      target_compile_definitions(
        template-module-test
        PRIVATE STARTER_TEST_LIBOBS_DATA="${STARTER_TEST_SDK_PREFIX}/share/obs/libobs/default.effect"
      )
    endif()
  endif()
  if(ENABLE_TESTS AND "native-dock" IN_LIST STARTER_FEATURES)
    add_executable(template-dock-test tests/dock-widget.cpp)
    target_link_libraries(template-dock-test PRIVATE Qt6::Widgets)
    target_include_directories(template-dock-test PRIVATE src/features)
    add_test(NAME dock-widget COMMAND template-dock-test)
    set_tests_properties(dock-widget PROPERTIES TIMEOUT 20)
    if(STARTER_ENABLE_HOST_PROBE)
      add_library(template-dock-host-probe MODULE tests/dock-host.cpp)
      target_link_libraries(template-dock-host-probe PRIVATE OBS::libobs OBS::obs-frontend-api Qt6::Widgets)
      target_compile_definitions(template-dock-host-probe PRIVATE STARTER_MODULE_ID="${_name}")
      set_target_properties(template-dock-host-probe PROPERTIES PREFIX "")
    endif()
  endif()
  if(ENABLE_TESTS AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_definitions(template-logging-test PRIVATE TEST_WRAP_MALLOC)
    target_link_options(template-logging-test PRIVATE "LINKER:--wrap=malloc")
    add_test(NAME logging-allocation-failure COMMAND template-logging-test oom)
  endif()
endif()
