# Sourced by the pinned obs-plugin-ci Linux caller driver.
# Local and hosted default to bounded pairwise qualification.
# Hosted workflow dispatch selects a bounded, visible test profile.
ci_select_profile(){
    if [[ "${GITHUB_ACTIONS:-}" == true ]]; then
        case "${GITHUB_EVENT_NAME:-}" in
            push|pull_request)
                export OBS_TEMPLATE_MATRIX_FOCUS=pairwise OBS_TEMPLATE_RUST_PIXELS=0
                return 0 ;;
            workflow_dispatch) ;;
            *) return 2 ;;
        esac
        local selection focus rust
        selection="$(python3 - "$CI_ROOT/buildspec.schema.json" "${GITHUB_EVENT_PATH:?}" <<'PYPROFILE'
import json, sys
schema = json.load(open(sys.argv[1], encoding="utf-8"))
inputs = json.load(open(sys.argv[2], encoding="utf-8")).get("inputs") or {}
features = schema["properties"]["starter"]["properties"]["features"]["items"]["enum"]
focus = inputs.get("linux-feature-focus", "pairwise")
rust = inputs.get("linux-rust-pixels", "false")
if focus not in [*features, "all", "pairwise"] or (type(rust) is not bool and rust not in ("true", "false")):
    raise SystemExit("Invalid starter Linux qualification profile")
print(focus, "1" if rust in ("true", True) else "0")
PYPROFILE
        )" || return 2
        read -r focus rust <<< "$selection"
        export OBS_TEMPLATE_MATRIX_FOCUS="$focus" OBS_TEMPLATE_RUST_PIXELS="$rust"
    else
        export OBS_TEMPLATE_MATRIX_FOCUS="${OBS_TEMPLATE_MATRIX_FOCUS:-pairwise}"
        export OBS_TEMPLATE_RUST_PIXELS="${OBS_TEMPLATE_RUST_PIXELS:-0}"
    fi
}
# The shared engine deliberately replaces HOME before native tests.
# Preserve only the explicitly selected toolchain directory, not the
# user's OBS configuration or other caches.
ci_preserve_rust_home(){
    if [[ "$OBS_TEMPLATE_RUST_PIXELS" == 1 ]]; then
        local toolchain
        toolchain="$(realpath -e "${RUSTUP_HOME:-$HOME/.rustup}")" || return 2
        [[ -d "$toolchain" ]] || return 2
        export RUSTUP_HOME="$toolchain"
    fi
}
ci_dependencies(){
    ci_select_profile
    if [[ "$OBS_TEMPLATE_RUST_PIXELS" == 1 && "${GITHUB_ACTIONS:-}" == true ]]; then
        rustup toolchain install 1.93.1 --profile minimal
    fi
}
ci_build(){
    [[ "$MODULE" == "$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["name"])' "$CI_ROOT/buildspec.json")" ]]
    cmake -S "$CI_ROOT" -B "$CI_BUILD" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release -DENABLE_TESTS=ON \
        -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_INSTALL_DATAROOTDIR=share \
        -Dlibobs_DIR="$CI_SDK/lib/cmake/libobs" -DSTARTER_TEST_SDK_PREFIX="$CI_SDK"
    cmake --build "$CI_BUILD" --parallel 2
}
ci_test(){
    ci_select_profile
    export MESA_SHADER_CACHE_DISABLE=true
    python3 "$CI_ROOT/tests/test_ci_profile.py"
    python3 "$CI_ROOT/tests/test_matrix_plan.py"
    python3 "$CI_ROOT/tests/test_init.py"
    python3 "$CI_ROOT/tests/test_buildspec.py"
    python3 "$CI_ROOT/tests/test_libobs_version_gate.py"
    if [[ -f "$CI_ROOT/tests/test_evals_consistency.py" ]]; then
        python3 "$CI_ROOT/tests/test_evals_consistency.py"
    fi
    python3 "$CI_ROOT/tests/test_dependency_cache.py"
    python3 "$CI_ROOT/tests/test_native_adapter.py"
    OBS_TEMPLATE_LIBOBS_DIR="$CI_SDK/lib/cmake/libobs" python3 "$CI_ROOT/tests/test_source_package.py"
    OBS_TEMPLATE_LIBOBS_DIR="$CI_SDK/lib/cmake/libobs" python3 "$CI_ROOT/tests/test_feature_matrix.py"
    verify_ctest
}
ci_stage(){
    local installed base bin
    installed="$CI_WORK/installed"
    cmake --install "$CI_BUILD" --prefix "$installed"
    base="$CI_STAGE/$MODULE"
    bin="$base/bin/64bit"
    [[ "$CI_LAYOUT" != modern ]] || bin="$base"
    mkdir -p "$bin" "$base/data"
    cp "$installed/lib/obs-plugins/$MODULE.so" "$bin/$MODULE.so"
    cp -a "$installed/share/obs/obs-plugins/$MODULE/." "$base/data/"
    cp "$CI_ROOT/LICENSE" "$base/LICENSE"
    # Check staged content against source resources and execute the actual packaged module.
    diff -r "$CI_ROOT/data" "$base/data"
    cmp "$CI_ROOT/LICENSE" "$base/LICENSE"
    (cd "$CI_SDK" && xvfb-run -a "$CI_BUILD/template-module-test" "$bin/$MODULE.so" "$base/data")
}
