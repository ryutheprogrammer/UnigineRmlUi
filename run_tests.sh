#!/bin/sh
# RmlUi plugin tests: unit tests (no engine), then integration tests in the
# engine (offscreen window). Build first. Usage: ./run_tests.sh [release]
SCRIPT_DIR=$( cd "$( dirname "$0" )" && pwd )
SUFFIX=d
[ "$1" = "release" ] && SUFFIX=
export LD_LIBRARY_PATH="$SCRIPT_DIR/bin:$LD_LIBRARY_PATH"
cd "$SCRIPT_DIR/bin" || exit 1

echo "== Unit tests =="
"./RmlUiTests_x64$SUFFIX" || { echo "Unit tests FAILED"; exit 1; }

echo "== Integration tests =="
"./RmlUiIntegration_x64$SUFFIX" -rmlui_tests -video_app auto -video_offscreen 1 -main_window_size 1280 800 \
	-sound_app null -data_path ../data/ -extern_plugin RyutpRmlUi \
	-console_command "config_autosave 0 && world_load \"RmlUiIntegration\"" > integration_tests.log 2>&1
STATUS=$?
grep -E "RMLUI_TESTS" integration_tests.log
[ $STATUS -eq 0 ] || { echo "Integration tests FAILED (exit $STATUS), see bin/integration_tests.log"; exit 1; }
echo "All tests passed."
