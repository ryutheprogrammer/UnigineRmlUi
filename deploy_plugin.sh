#!/usr/bin/env bash
#
# Installs the prebuilt RyutpRmlUi plugin (./build.sh) into another UNIGINE
# project, the way EnhancedInput is delivered:
#   <project>/include/plugins/Ryutp/RmlUi/    public headers (RmlUi.h, RmlUiSchema.h)
#   <project>/bin/plugins/Ryutp/RmlUi/        libRyutpRmlUi_plugin[_double]_x64[d].so
#   <project>/data/plugins/Ryutp/RmlUi/       the visual editor's own UI
#
# Usage: ./deploy_plugin.sh <project dir> [--float|--double]
#   Precision: detected from <project>/bin/libUnigine[_double]_x64*.so unless given.
#   Copies the Debug and Release binaries of that precision from bin/plugins/Ryutp/RmlUi.
# Example: ./build.sh && ./deploy_plugin.sh ~/git/dc

set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PLUGIN_BIN="$REPO_DIR/bin/plugins/Ryutp/RmlUi"
PROJECT=""
PRECISION=""

while [ $# -gt 0 ]; do
	case "$1" in
		--float)   PRECISION=float; shift ;;
		--double)  PRECISION=double; shift ;;
		-*)        echo "Unknown option: $1" >&2; exit 1 ;;
		*)         PROJECT="$1"; shift ;;
	esac
done

[ -n "$PROJECT" ] || { sed -n '3,13p' "$0" | sed 's/^# \{0,1\}//'; exit 1; }
PROJECT="$(cd "$PROJECT" && pwd)"
[ -f "$PROJECT/include/UnigineEngine.h" ] || { echo "ERROR: $PROJECT/include/UnigineEngine.h not found: not a UNIGINE C++ project." >&2; exit 1; }

if [ -z "$PRECISION" ]; then
	if ls "$PROJECT"/bin/libUnigine_double_x64*.so >/dev/null 2>&1; then
		PRECISION=double
	elif ls "$PROJECT"/bin/libUnigine_x64*.so >/dev/null 2>&1; then
		PRECISION=float
	else
		echo "ERROR: no libUnigine*_x64*.so in $PROJECT/bin; pass --float or --double." >&2
		exit 1
	fi
fi
SUFFIX=""
[ "$PRECISION" = double ] && SUFFIX=_double
BINARIES=("$PLUGIN_BIN/libRyutpRmlUi_plugin${SUFFIX}_x64d.so" "$PLUGIN_BIN/libRyutpRmlUi_plugin${SUFFIX}_x64.so")
for f in "${BINARIES[@]}"; do
	[ -f "$f" ] || { echo "ERROR: $f not found: run ./build.sh first." >&2; exit 1; }
done
echo "Project: $PROJECT ($PRECISION)"

mkdir -p "$PROJECT/include/plugins/Ryutp/RmlUi"
cp "$REPO_DIR/include/plugins/Ryutp/RmlUi/RmlUi.h" "$REPO_DIR/include/plugins/Ryutp/RmlUi/RmlUiSchema.h" \
	"$PROJECT/include/plugins/Ryutp/RmlUi/"

# The editor's UI. A UNIGINE module mount of the same place (RmlUi.umount) is
# ignored by the engine once this folder exists.
mkdir -p "$PROJECT/data/plugins/Ryutp/RmlUi"
cp "$REPO_DIR"/data/plugins/Ryutp/RmlUi/* "$PROJECT/data/plugins/Ryutp/RmlUi/"

mkdir -p "$PROJECT/bin/plugins/Ryutp/RmlUi"
cp "${BINARIES[@]}" "$PROJECT/bin/plugins/Ryutp/RmlUi/"

echo "Installed:"
ls -1 "$PROJECT/bin/plugins/Ryutp/RmlUi/" | sed 's/^/  bin\/plugins\/Ryutp\/RmlUi\//'
echo "  include/plugins/Ryutp/RmlUi/{RmlUi.h,RmlUiSchema.h}"
echo "  data/plugins/Ryutp/RmlUi/"
echo "Load it with -extern_plugin RyutpRmlUi or Utils::checkPlugin(\"RyutpRmlUi\", true)."
