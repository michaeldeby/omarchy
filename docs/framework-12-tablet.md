# Framework Laptop 12 tablet prototype

This is an opt-in experiment for the 13th Gen Intel Framework Laptop 12.
The test setup used Omarchy 4.6.3 and Hyprland 0.57.2. The internal eDP-1
panel, touch input and pen rotate together when using one display. The
session provides an on-screen keyboard, touch gestures, window dividers
and a long-press edit menu. Double-tap Shift for Caps Lock. Fn opens
punctuation and function keys without duplicating the number row.

## Build and test without installing

Use GCC with C++26 support, make, pkgconf, patch, Python, Wayland and
wayland-scanner, xkbcommon, Pango, Cairo and matching Hyprland headers.
From the root of this checkout, supply the unmodified wvkbd v0.21 archive
and a new destination directory.

```bash
OMARCHY_PATH="$PWD" bash default/tablet/framework-12/build /path/to/wvkbd-v0.21.tar.gz /tmp/framework-tablet
```

The build verifies the archive SHA-256, applies the patches and runs
keyboard layout, rotation and gesture checks. It stages the session and
links to this checkout's shell components. Rebuild the native module after
a Hyprland update. The session also uses Quickshell, jq, socat and
wl-clipboard. Packaging the keyboard and module separately and localizing
the remaining Dutch labels are follow-up work before distribution.

## Trying the session

Use the shell from this checkout. Only use these bindings if gpio-keys
reports the tablet switch (SW=2) and a separate Lid Switch reports lid
closure (SW=1). They replace both gpio-keys actions. Keep a backup of any
existing tablet setup.

1. Copy the staged directory, preserving symlinks, to
   `~/.local/share/framework-tablet`. Link its `framework-tablet.service`
   into `~/.config/systemd/user/` and run `systemctl --user daemon-reload`.
2. From `default/tablet/framework-12/`, install `theme-keyboard` as
   `~/.config/omarchy/hooks/theme-set.d/50-framework-keyboard`. Optionally
   copy `widget/` to `~/.config/omarchy/plugins/framework.keyboard/` and add
   the widget to the bar.
3. Add the line below to `~/.config/hypr/input.lua`, reload Hyprland,
   fold the screen back and unfold it to return to laptop mode.

```lua
dofile(os.getenv("HOME") .. "/.local/share/framework-tablet/bindings.lua")
```

To revert, unfold the laptop, stop the user service, remove the line and
reload Hyprland. Remove the added hook, optional widget and service link,
then reload the user service manager.

## Credits

The launcher builds on [molotovgit's keyboard contribution](https://github.com/omacom/omarchy/pull/22521)
at `fe758552`. The output selection patch comes from
[omarchy-pkgs#3114](https://github.com/omacom/omarchy-pkgs/pull/3114).
See [the wvkbd license](../default/tablet/framework-12/keyboard-src/COPYING)
and the accompanying notices in the same directory.
