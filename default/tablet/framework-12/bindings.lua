o.rebind("switch:on:gpio-keys", "Framework tablet on", "systemctl --user start framework-tablet.service", { locked = true })
o.rebind("switch:off:gpio-keys", "Framework tablet off", "systemctl --user stop framework-tablet.service", { locked = true })

-- A theme change reloads this file even when the hinge and screen are still.
-- Reapply the same transform to all three devices in that very configuration.
local runtime, signature = os.getenv("XDG_RUNTIME_DIR"), os.getenv("HYPRLAND_INSTANCE_SIGNATURE")
if not runtime or not signature then return end
local file = io.open(runtime .. "/framework-tablet-" .. signature, "r")
if not file then return end
local scale, turn = file:read("*n", "*n")
file:close()
if not scale or scale <= 0 or not turn or turn < 1 or turn > 3 or turn % 1 ~= 0 then return end
local screens = hl.get_monitors()
if #screens ~= 1 or screens[1].name ~= "eDP-1" then return end
-- Keep the display panel’s current scale when restoring the rotation.
hl.monitor({ output = "eDP-1", transform = turn })
hl.config({ input = { touchdevice = { transform = turn }, tablet = { transform = turn } } })
