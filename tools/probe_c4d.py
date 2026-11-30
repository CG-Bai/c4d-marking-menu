"""Run with c4dpy to verify module loading and the default command IDs."""
import json
from pathlib import Path
import c4d

result = {"version": c4d.GetC4DVersion(), "plugins": {}, "commands": {}}
for plugin_id in [1000001, 1000002, 1000003]:
    plugin = c4d.plugins.FindPlugin(plugin_id, c4d.PLUGINTYPE_ANY)
    result["plugins"][str(plugin_id)] = plugin.GetName() if plugin else None

command_ids = [c4d.ID_MODELING_MOVE, c4d.ID_MODELING_SCALE, c4d.ID_MODELING_ROTATE,
               12236, 12558, 12559,
               c4d.ID_MODELING_EXTRUDE_TOOL, c4d.ID_MODELING_EXTRUDE_INNER_TOOL,
               c4d.ID_XBEVELTOOL, c4d.ID_MODELING_WELD_TOOL,
               c4d.ID_MODELING_BRIDGE_TOOL, c4d.ID_MODELING_SLIDE_TOOL,
               c4d.ID_MODELING_KNIFE_LINE, c4d.ID_MODELING_MELT_COMMAND,
               c4d.ID_MODELING_LIVESELECTION, c4d.ID_MODELING_RECTSELECTION,
               c4d.ID_MODELING_LOOP_TOOL, c4d.ID_MODELING_RING_TOOL,
               c4d.ID_MODELING_FILL_SELECTION_TOOL, c4d.ID_MODELING_SOFTSELECTION_TOGGLE_CMD]
for command_id in command_ids:
    result["commands"][str(command_id)] = c4d.GetCommandName(command_id)

output = Path(__file__).resolve().parents[1] / "build" / "runtime_probe.json"
output.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding="utf-8")
print(json.dumps(result, ensure_ascii=False, indent=2))
assert all(result["plugins"].values()), "One or more plugins failed to register"
assert all(result["commands"].values()), "One or more default commands could not be resolved"
