# Explicitly opt in; keep the original C++ path dependency-free.
include_guard(GLOBAL)
if(
  NOT CMAKE_SYSTEM_NAME STREQUAL "Linux"
  OR CMAKE_CROSSCOMPILING
  OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$"
)
  message(FATAL_ERROR "STARTER_ENABLE_RUST_PIXELS currently qualifies native Linux x86_64 only")
endif()
find_program(STARTER_RUSTUP rustup REQUIRED)
set(_rust_src "${CMAKE_CURRENT_SOURCE_DIR}/src/rust/pixels/src/lib.rs")
set(_rust_archive "${CMAKE_CURRENT_BINARY_DIR}/libstarter_pixels.a")
execute_process(
  COMMAND "${STARTER_RUSTUP}" run 1.93.1 rustc --version
  RESULT_VARIABLE _rust_result
  OUTPUT_VARIABLE _rust_version
  ERROR_VARIABLE _rust_error
)
if(NOT _rust_result EQUAL 0 OR NOT _rust_version MATCHES "^rustc 1\\.93\\.1 ")
  message(FATAL_ERROR "Rust pixels requires the installed rustup 1.93.1 toolchain: ${_rust_error}")
endif()
add_custom_command(
  OUTPUT "${_rust_archive}"
  COMMAND
    "${STARTER_RUSTUP}" run 1.93.1 rustc --crate-name starter_pixels --edition 2024 --crate-type staticlib --target
    x86_64-unknown-linux-gnu -C opt-level=3 -C panic=abort -C target-cpu=x86-64 -C relocation-model=pic "${_rust_src}"
    -o "${_rust_archive}"
  DEPENDS
    "${_rust_src}"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/rust/pixels/src/preprocess.rs"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/rust/pixels/Cargo.toml"
  VERBATIM
  COMMENT "Building portable Rust pixel kernels with runtime AVX2 dispatch"
)
add_custom_target(starter-rust-pixels-build DEPENDS "${_rust_archive}")
add_library(starter-rust-pixels STATIC IMPORTED GLOBAL)
set_target_properties(starter-rust-pixels PROPERTIES IMPORTED_LOCATION "${_rust_archive}")
add_dependencies(starter-rust-pixels starter-rust-pixels-build)
find_package(Threads REQUIRED)
target_link_libraries(
  starter-rust-pixels
  INTERFACE gcc_s util rt Threads::Threads m ${CMAKE_DL_LIBS}
)
function(starter_link_rust_pixels target)
  target_link_libraries(${target} PRIVATE starter-rust-pixels)
  target_compile_definitions(${target} PRIVATE STARTER_RUST_PIXELS)
  # Do not expose common Rust symbols from multiple OBS plugins.
  target_link_options(${target} PRIVATE "LINKER:--exclude-libs,libstarter_pixels.a" "LINKER:--gc-sections")
endfunction()

function(starter_add_rust_pixel_tests)
  set(_rust_test "${CMAKE_CURRENT_BINARY_DIR}/starter-rust-pixel-tests")
  set(_rust_src "${CMAKE_CURRENT_SOURCE_DIR}/src/rust/pixels/src/lib.rs")
  add_custom_command(
    OUTPUT "${_rust_test}"
    COMMAND
      "${STARTER_RUSTUP}" run 1.93.1 rustc --crate-name starter_pixels_tests --edition 2024 --test --target
      x86_64-unknown-linux-gnu -C opt-level=3 -C target-cpu=x86-64 "${_rust_src}" -o "${_rust_test}"
    DEPENDS "${_rust_src}" "${CMAKE_CURRENT_SOURCE_DIR}/src/rust/pixels/src/preprocess.rs"
    VERBATIM
    COMMENT "Building Rust pixel kernel regression tests"
  )
  add_custom_target(starter-rust-pixels-test-build ALL DEPENDS "${_rust_test}")
  add_test(NAME rust-pixel-kernels COMMAND "${_rust_test}")
  set_tests_properties(rust-pixel-kernels PROPERTIES TIMEOUT 30)
endfunction()
