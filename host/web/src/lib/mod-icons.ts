import type { IconName } from "#web/components/Icon.svelte";

const MOD_ICONS = new Map<string, IconName>([
  ["pcdisplay", "monitor"],
  ["cinema_player", "play"],
  ["cockpit_launcher", "play"],
  ["head_gestures", "goggles"],
  ["kb_headphones", "bolt"],
  ["music_player", "play"],
  ["osmo_action", "camera"],
  ["realview_wide", "goggles"],
  ["background", "image"],
  ["themes", "sparkle"],
  ["sounds", "bolt"],
  ["osd_fonts", "type"],
  ["analog", "radio"],
  ["fpvos", "radio"],
  ["twotoz_analog", "radio"],
  ["network", "wifi"],
  ["screencast", "cast"],
  ["aircraft_list", "plane"],
]);

/** Resolve the icon for a mod ID, defaulting to a generic puzzle icon. */
export function modIcon(id: string): IconName {
  return MOD_ICONS.get(id) ?? "puzzle";
}
