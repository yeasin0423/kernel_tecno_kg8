#!/usr/bin/env bash
# KG8 log collector (v2) — current bring-up focus:
#   1) USB OTG / host mode (iddig, fake typec detect, MUSB, charger OTG boost)
#   2) Battery gauge + charging (fuelgauge, rt9471, power_supply)
#   3) Audio (speaker amp, BT A2DP, mic) as a sanity check
#   4) General boot state / pstore
#
# Run from the host while Android is booted (not recovery):
#   bash kg8_collect_logs.sh
#
# The OTG section is interactive: when prompted, plug your OTG device
# (USB flash drive / mouse / keyboard) into the phone and wait ~10 s.
# If you don't plug anything it just captures the unplugged state.

set -u

OUT="kg8_logs_$(date +%Y%m%d_%H%M%S)"
mkdir -p "$OUT"

if ! command -v adb >/dev/null 2>&1; then
    echo "adb not found in PATH" >&2
    exit 1
fi

adb wait-for-device
STATE="$(adb get-state 2>/dev/null || true)"
if [ "$STATE" != "device" ]; then
    echo "adb state is '$STATE' (expected 'device'). Boot Android first."
    exit 1
fi

# helper: run a command as root on device and save stdout+stderr
sh_cmd() {
    local file="$1"; shift
    # Feed the command to a root shell on stdin; avoids all nested-quote
    # mangling when the command itself contains single/double quotes.
    printf '%s\n' "$*" | adb shell "su -c sh" > "$OUT/$file" 2>&1
}

echo "Collecting into $OUT ..."

# ---------------------------------------------------------------- general
adb shell getprop > "$OUT/getprop.txt" 2>&1
sh_cmd proc_version.txt "cat /proc/version"
sh_cmd proc_cmdline.txt "cat /proc/cmdline"
sh_cmd proc_modules.txt "cat /proc/modules"
sh_cmd ps.txt "ps -A"
sh_cmd service_list.txt "service list"
sh_cmd vendor_bin_hw.txt "ls -l /vendor/bin/hw"
adb logcat -b all -d -v threadtime > "$OUT/logcat_all.txt" 2>&1

# ---------------------------------------------------------------- pstore
sh_cmd pstore_ls.txt "ls -l /sys/fs/pstore"
sh_cmd console_ramoops.txt "cat /sys/fs/pstore/console-ramoops"
sh_cmd last_kmsg.txt "cat /proc/last_kmsg"

# ---------------------------------------------------------------- camera / AF
sh_cmd dumpsys_media_camera.txt "dumpsys media.camera"
sh_cmd camera_devnodes.txt "ls -l /dev/camera* /dev/video* /dev/media* 2>&1"
sh_cmd dmesg_camera.txt "dmesg | grep -iE 'MAINAF|AF_|AFRegulator|kg8: Dummy|lens|imgsensor|sensor_idx|fp5516|DW9800WAF|TargetPosition' | tail -500"
sh_cmd camera_lenslist.txt "timeout 20 grep -rl 'FP5516WE4AF' /vendor/lib64 /vendor/lib /vendor/bin /vendor/etc 2>/dev/null; echo ==; timeout 20 grep -rl 'Dummy' /vendor/lib64/libcam*.so /vendor/bin/hw/camerahalserver 2>/dev/null; echo ==; for f in /vendor/lib64/libcameracustom.so /vendor/lib64/libcam.hal3a.v3.so; do echo -- \$f; ls -l \$f 2>&1; done"

# ---------------------------------------------------------------- OTG toggle state
sh_cmd otg_toggle.txt "echo prop=\$(getprop persist.sys.phh.transsion.usbotg); echo mode=\$(cat /sys/class/dual_role_usb/dual-role-usb20/mode 2>/dev/null); echo otg_ctl=\$(cat /sys/devices/platform/tran_battery/OTG_CTL 2>/dev/null); ls -l /sys/devices/platform/tran_battery/OTG_CTL 2>&1; echo; grep -n -A8 -i usbotg /system/bin/phh-prop-handler.sh 2>&1 | head -40"

# ---------------------------------------------------------------- OTG state (before plug)
sh_cmd otg_sysfs.txt "ls -l /sys/class/dual_role_usb /sys/class/switch /sys/class/usb_role /sys/bus/platform/devices/otg_iddig /sys/devices/platform/tran_battery 2>&1"
sh_cmd otg_dual_role.txt "for f in /sys/class/dual_role_usb/*/*; do echo == \$f; cat \$f 2>/dev/null; done"
sh_cmd otg_switch.txt "for f in /sys/class/switch/*/*; do echo == \$f; cat \$f 2>/dev/null; done"
sh_cmd otg_debugfs.txt "ls -l /sys/kernel/debug/usb 2>&1; cat /sys/kernel/debug/usb/musb-hdrc.0 2>/dev/null | head -60"
sh_cmd otg_dt.txt "for f in /sys/firmware/devicetree/base/otg_iddig/*; do echo == \$f; cat \$f 2>/dev/null; echo; done"
sh_cmd otg_params.txt "for f in /sys/module/musb_hdrc/parameters/* /sys/module/usb20/parameters/*; do echo == \$f; cat \$f 2>/dev/null; done"
sh_cmd otg_uevent.txt "uevent"
sh_cmd dmesg_before_otg.txt "dmesg"
sh_cmd auxadc_devinfo.txt "echo == chosen/atag,devinfo; ls -l /proc/device-tree/chosen/ 2>&1; for f in /proc/device-tree/chosen/*; do echo == \$f; od -An -tx1 \$f 2>/dev/null | head -4; done; echo == iio; for d in /sys/bus/iio/devices/iio:device*; do echo == \$d; cat \$d/name 2>/dev/null; for f in \$d/in_voltage*_raw \$d/in_voltage*_input; do echo -- \$f; cat \$f 2>/dev/null; done; done; echo == auxadc_proc; cat /proc/mt-auxadc/dump_auxadc_status 2>/dev/null"
# Save a device-side snapshot so OTG (host mode drops adb) cannot lose logs.
adb shell "su -c 'dmesg > /data/local/tmp/kg8_dmesg_before.txt; logcat -b all -d -v threadtime > /data/local/tmp/kg8_logcat_before.txt'" >/dev/null 2>&1 || true

echo
echo "=============================================================="
echo " OTG test: plug your OTG device (flash drive / mouse) into the"
echo " phone NOW, wait ~10 seconds, then unplug it (wait ~5 s)."
echo " Press Enter when done (or wait 20 s to skip)."
echo "=============================================================="
read -r -t 20 _ || true

# Wait for adb to come back after the OTG host session (it may have dropped)
adb wait-for-device
sleep 1
sh_cmd dmesg_after_otg.txt "dmesg"
sh_cmd dmesg_dev_before.txt "cat /data/local/tmp/kg8_dmesg_before.txt"
sh_cmd logcat_dev_before.txt "cat /data/local/tmp/kg8_logcat_before.txt"
sh_cmd auxadc_after_otg.txt "for d in /sys/bus/iio/devices/iio:device*; do echo == \$d; cat \$d/name 2>/dev/null; for f in \$d/in_voltage*_raw \$d/in_voltage*_input; do echo -- \$f; cat \$f 2>/dev/null; done; done"
sh_cmd otg_dual_role_after.txt "for f in /sys/class/dual_role_usb/*/*; do echo == \$f; cat \$f 2>/dev/null; done"
sh_cmd otg_switch_after.txt "for f in /sys/class/switch/*/*; do echo == \$f; cat \$f 2>/dev/null; done"
sh_cmd otg_usb_devices.txt "ls -l /sys/bus/usb/devices; for d in /sys/bus/usb/devices/*/; do echo == \$d; cat \$d/idVendor \$d/idProduct \$d/product 2>/dev/null; done"
sh_cmd otg_block.txt "ls -l /sys/block; ls -l /dev/block/sd* 2>&1"
sh_cmd otg_mount.txt "mount | grep -i usb; df -h 2>/dev/null | head -20"
sh_cmd otg_lsmod.txt "lsmod"

# ---------------------------------------------------------------- battery / charging
sh_cmd dumpsys_battery.txt "dumpsys battery"
sh_cmd power_supply_ls.txt "ls -l /sys/class/power_supply"
sh_cmd power_supply_uevent.txt "for f in /sys/class/power_supply/*/uevent; do echo === \$f; cat \$f; done"
sh_cmd power_supply_extra.txt "for d in /sys/class/power_supply/*; do echo === \$d; for f in \$d/*; do case \$f in */uevent|*/subsystem|*/device|*/power) ;; *) echo \"-- \$f\"; cat \$f 2>/dev/null;; esac; done; done"
sh_cmd battery_stats.txt "dumpsys batterystats --charged 2>/dev/null | head -120"
sh_cmd healthd_log.txt "logcat -d -b all 2>/dev/null | grep -iE 'healthd|charger|battery|fuelgauge' | tail -200"

# ---------------------------------------------------------------- audio (sanity)
sh_cmd audio_cards.txt "cat /proc/asound/cards"
sh_cmd audio_tinymix.txt "tinymix -D 0 2>&1 | head -200"
sh_cmd audio_pcm.txt "cat /proc/asound/pcm"
sh_cmd dumpsys_audio.txt "dumpsys audio"
sh_cmd dumpsys_audio_flinger.txt "dumpsys media.audio_flinger"

# ---------------------------------------------------------------- host-side filtered views
dmesg_full="$OUT/dmesg_after_otg.txt"
[ -s "$dmesg_full" ] || dmesg_full="$OUT/dmesg_before_otg.txt"

grep -i -E 'musb|MUSB|otg|iddig|usb20|dual.role|host_work|fake_typec|AUX_IN4|xhci|vbus' \
    "$dmesg_full" > "$OUT/dmesg_usb_otg.txt" 2>/dev/null || true
grep -i -E 'gauge|battery|charger|mt6358|rt9471|fg_|ocv|soc|power_supply|tran_bat|SW_JEITA|iavg' \
    "$dmesg_full" > "$OUT/dmesg_battery.txt" 2>/dev/null || true
grep -i -E 'mt6358_snd|mt6768-mt6358|tran_|speaker|snd_|asoc|dai|headset|bt|a2dp' \
    "$dmesg_full" > "$OUT/dmesg_audio.txt" 2>/dev/null || true

grep -i -E 'musb|otg|usb host|usbhost|UsbHostManager|usb_device|dual_role|UsbPortManager|vold|sd[a-z]' \
    "$OUT/logcat_all.txt" > "$OUT/logcat_usb_otg.txt" 2>/dev/null || true
grep -i -E 'healthd|charger|battery|fuelgauge|rt9471|CAPACITY|CYCLE_COUNT' \
    "$OUT/logcat_all.txt" > "$OUT/logcat_battery.txt" 2>/dev/null || true
grep -i -E 'AudioFlinger|AudioPolicy|audio_hw|AudioTrack|SmartPa|speaker|a2dp|bluetooth.*audio|bt_a2dp' \
    "$OUT/logcat_all.txt" > "$OUT/logcat_audio.txt" 2>/dev/null || true

# diff before/after OTG dmesg (only new lines)
if [ -f "$OUT/dmesg_before_otg.txt" ] && [ -f "$OUT/dmesg_after_otg.txt" ]; then
    before_lines=$(wc -l < "$OUT/dmesg_before_otg.txt")
    tail -n +"$((before_lines + 1))" "$OUT/dmesg_after_otg.txt" > "$OUT/dmesg_otg_plug_event.txt" 2>/dev/null || true
fi

if command -v zip >/dev/null 2>&1; then
    zip -qr "$OUT.zip" "$OUT"
    echo "Done: $OUT.zip"
else
    tar -czf "$OUT.tar.gz" "$OUT"
    echo "Done: $OUT.tar.gz"
fi
