#!/bin/sh
# Shows an .rml document and reloads it whenever it (or its .rcss) is saved.
# The path is relative to data/. Usage: ./preview_rml.sh rmlui_examples/02_values.rml [release]
# Keys: F5 reload, F9 RmlUi debugger.
SCRIPT_DIR=$( cd "$( dirname "$0" )" && pwd )
[ -n "$1" ] || { echo "Usage: $0 <path relative to data/> [release]"; exit 1; }
SUFFIX=d
[ "$2" = "release" ] && SUFFIX=
export LD_LIBRARY_PATH="$SCRIPT_DIR/bin:$LD_LIBRARY_PATH"
cd "$SCRIPT_DIR/bin" || exit 1
exec "./RmlUiIntegration_x64$SUFFIX" -rmlui_preview "$1" -video_app auto -main_window_size 1280 800 -main_window_resizable 1 \
	-sound_app null -data_path ../data/ -extern_plugin RyutpRmlUi \
	-console_command "config_autosave 0 && world_load \"RmlUiIntegration\""
