#!/bin/sh
# Visual editor of an .rml document (path relative to data/; a missing file
# starts a new one). Usage: ./edit_rml.sh rmlui_examples/01_hello.rml [release]
# Keys: Ctrl+S save, Ctrl+Z / Ctrl+Y undo/redo, Ctrl+D duplicate, Delete remove,
#       F2 check mode (the canvas works like in the game), F9 RmlUi debugger.
SCRIPT_DIR=$( cd "$( dirname "$0" )" && pwd )
[ -n "$1" ] || { echo "Usage: $0 <path relative to data/> [release]"; exit 1; }
SUFFIX=d
[ "$2" = "release" ] && SUFFIX=
export LD_LIBRARY_PATH="$SCRIPT_DIR/bin:$LD_LIBRARY_PATH"
cd "$SCRIPT_DIR/bin" || exit 1
exec "./RmlUiIntegration_x64$SUFFIX" -rmlui_editor "$1" -video_app auto -main_window_size 1600 900 -main_window_resizable 1 \
	-sound_app null -data_path ../data/ -extern_plugin RyutpRmlUi \
	-console_command "config_autosave 0 && world_load \"RmlUiIntegration\""
