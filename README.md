# RmlUi
Unigine RmlUi plugin (RyutpRmlUi): [RmlUi](https://github.com/mikke89/RmlUi) documents rendered by the engine, bound to C++ through a schema struct.

- UNIGINE module (`unigine_module.json`): `add_unigine_module(RmlUi ...)` from `UnigineModules.cmake` builds it with the game project and mounts `data/plugins/Ryutp/RmlUi`.
- `./build.sh` (`build.ps1` on Windows) — prebuilt Debug/Release x float/double against the SDK into `bin/plugins/Ryutp/RmlUi`; `./deploy_plugin.sh <project>` copies them with headers and data.
- Usage: `include/plugins/Ryutp/RmlUi/RmlUi.h`, examples and docs in `source/examples/README.md`.
