#!/usr/bin/env bash
# KG8 charging / battery log collector (v3)
#
# Focus: AC charging and fast charging (RT9471 + HL7138), battery gauge,
# power_supply state, MTK charger framework sysfs/proc.
# (Camera / OTG / audio sections were removed: those bring-up items are verified.)
#
# Run on the PC while Android is booted and root is available
# (APatch / KernelSU: `adb shell su -c id` must print uid=0):
#   bash collect_logs.sh
#
# Interactive flow:
#   1) unplugged baseline snapshot
#   2) plug in the STOCK charger (5V/3A or 10V/3.3A, USB-A to C)
#   3) 3-minute charge time series (one sample every 10 s) + plugged snapshot
# Output: kg8_charge_logs_<timestamp>.zip
#
# Device state changes: temporarily sets
# /sys/devices/platform/charger/charger_log_level to 2 (more chr_debug lines
# in dmesg) and restores the original value before exiting.

set -u

OUT="kg8_charge_logs_$(date +%Y%m%d_%H%M%S)"
mkdir -p "$OUT"

if ! command -v adb >/dev/null 2>&1; then
    echo "adb not found in PATH" >&2
    exit 1
fi

# Pick the target device.  With more than one adb device attached (emulator,
# second phone, ...) plain `adb shell` fails with "more than one device", so
# prefer the USB-attached one and pin every call to its serial.
SERIAL="${ANDROID_SERIAL:-}"
if [ -z "$SERIAL" ]; then
    USB_SERIALS="$(adb devices -l 2>/dev/null | awk '/ usb:/ {print $1}')"
    ALL_SERIALS="$(adb devices 2>/dev/null | awk 'NR>1 && $2=="device" {print $1}')"
    if [ -n "$USB_SERIALS" ]; then
        SERIAL="$(printf '%s\n' "$USB_SERIALS" | head -n1)"
    elif [ "$(printf '%s\n' "$ALL_SERIALS" | grep -c .)" = "1" ]; then
        SERIAL="$ALL_SERIALS"
    elif [ -n "$ALL_SERIALS" ]; then
        echo "multiple adb devices, none over USB:" >&2
        printf '%s\n' "$ALL_SERIALS" >&2
        echo "set ANDROID_SERIAL=<serial> and retry." >&2
        exit 1
    fi
fi
ADB="adb"
[ -n "$SERIAL" ] && ADB="adb -s $SERIAL"

$ADB wait-for-device
STATE="$($ADB get-state 2>/dev/null || true)"
if [ "$STATE" != "device" ]; then
    echo "adb state is '$STATE' (expected 'device'). Boot Android first." >&2
    exit 1
fi

# helper: feed a command to a root shell on stdin (works with APatch su and
# avoids nested-quote mangling)
sh_cmd() {
    local file="$1"; shift
    printf '%s\n' "$*" | $ADB shell "su -c sh" > "$OUT/$file" 2>&1
}

# verify root shell
ROOT_ID="$(printf 'id\n' | $ADB shell "su -c sh" 2>&1 | tr -d '\r')"
case "$ROOT_ID" in
    *uid=0*) : ;;
    *)
        echo "root shell not available (got: '$ROOT_ID')." >&2
        echo "Grant su to shell in APatch/KernelSU and retry." >&2
        exit 1
        ;;
esac

echo "Collecting into $OUT ..."

# ---------------------------------------------------------------- device / boot state
$ADB shell getprop > "$OUT/getprop.txt" 2>&1
sh_cmd proc_version.txt "cat /proc/version"
sh_cmd proc_cmdline.txt "cat /proc/cmdline"
sh_cmd uptime.txt "cat /proc/uptime"
$ADB logcat -b all -d -v threadtime > "$OUT/logcat_boot.txt" 2>&1

# ---------------------------------------------------------------- pstore / previous boot
sh_cmd pstore_ls.txt "ls -l /sys/fs/pstore"
sh_cmd console_ramoops.txt "cat /sys/fs/pstore/console-ramoops"
sh_cmd last_kmsg.txt "cat /proc/last_kmsg 2>/dev/null"

# write a marker into the kernel log so the plug event can be sliced reliably
kmsg_mark() {
    printf 'echo "KG8_CHARGE_MARK %s" > /dev/kmsg 2>/dev/null || true\n' "$1" \
        | $ADB shell "su -c sh" >/dev/null 2>&1
}

# full charging-relevant snapshot, tagged with a kmsg marker
snap() {
    local p="$1"
    kmsg_mark "$p"
    sh_cmd "dmesg_${p}.txt" "dmesg"
    $ADB logcat -b all -d -v threadtime > "$OUT/logcat_${p}.txt" 2>&1
    sh_cmd "power_supply_ls_${p}.txt" "ls -l /sys/class/power_supply"
    sh_cmd "power_supply_uevent_${p}.txt" 'for f in /sys/class/power_supply/*/uevent; do echo "=== $f"; cat "$f" 2>/dev/null; done'
    sh_cmd "power_supply_extra_${p}.txt" 'for d in /sys/class/power_supply/*; do [ -d "$d" ] || continue; echo "=== $d"; for f in "$d"/*; do case "$f" in */uevent|*/subsystem|*/device|*/power|*/wakeup*) ;; *) echo "-- $f"; cat "$f" 2>/dev/null;; esac; done; done'
    sh_cmd "charger_sysfs_${p}.txt" 'for f in /sys/devices/platform/charger/*; do [ -f "$f" ] && { echo "-- $f"; cat "$f" 2>/dev/null; }; done'
    sh_cmd "charger_proc_${p}.txt" 'echo "== /proc/charger/dump_log"; cat /proc/charger/dump_log 2>/dev/null; for f in /proc/mtk_battery_cmd/*; do echo "== $f"; cat "$f" 2>/dev/null; done'
    sh_cmd "dumpsys_battery_${p}.txt" "dumpsys battery"
    sh_cmd "dumpsys_usb_${p}.txt" "dumpsys usb 2>&1 | head -120"
}

# save original charger log level so we can restore it
sh_cmd charger_log_level_orig.txt "cat /sys/devices/platform/charger/charger_log_level 2>/dev/null"
ORIG_LVL="$(tr -d '\r\n ' < "$OUT/charger_log_level_orig.txt" 2>/dev/null || true)"

# ---------------------------------------------------------------- phase 1: unplugged
echo
echo "=============================================================="
echo " Phase 1: unplugged baseline"
echo " Unplug the USB cable / charger from the phone, then press Enter."
echo "=============================================================="
read -r _ || true

snap unplugged

# enable verbose charger debug logs for the plug event
if [ -n "${ORIG_LVL:-}" ] && [ "$ORIG_LVL" != "2" ]; then
    sh_cmd set_log_level.txt "echo 2 > /sys/devices/platform/charger/charger_log_level"
fi

# ---------------------------------------------------------------- phase 2: plug in
echo
echo "=============================================================="
echo " Phase 2: plug in the STOCK charger"
echo " Press Enter, then plug the STOCK charger (USB-A to C) into the"
echo " phone within ~5 seconds."
echo " The script samples every 10 s for 3 minutes. Keep the phone"
echo " idle and do NOT unplug the charger during sampling."
echo "=============================================================="
read -r _ || true

cat > "$OUT/.trace_loop.sh" <<'LOOP'
: > /data/local/tmp/kg8_charge_trace.txt
i=0
while [ "$i" -lt 18 ]; do
  {
    echo "=== sample $i  t=$((i*10))s  $(date '+%H:%M:%S')"
    for d in /sys/class/power_supply/*; do
      [ -d "$d" ] || continue
      echo "-- $d"
      for f in online status type present voltage_now current_now power_now capacity temp health charge_type constant_charge_current constant_charge_current_max input_current_limit voltage_max current_max; do
        [ -f "$d/$f" ] && echo "$f=$(cat "$d/$f" 2>/dev/null)"
      done
    done
    echo "-- charger input_current=$(cat /sys/devices/platform/charger/input_current 2>/dev/null)"
    echo "-- charger ADC_Charger_Voltage=$(cat /sys/devices/platform/charger/ADC_Charger_Voltage 2>/dev/null)"
    echo "-- charger sw_jeita=$(cat /sys/devices/platform/charger/sw_jeita 2>/dev/null)"
  } >> /data/local/tmp/kg8_charge_trace.txt
  i=$((i+1))
  sleep 10
done
cat /data/local/tmp/kg8_charge_trace.txt
LOOP

$ADB shell "su -c sh" < "$OUT/.trace_loop.sh" > "$OUT/charge_trace.txt" 2>&1
rm -f "$OUT/.trace_loop.sh"

snap plugged

# restore original charger log level
if [ -n "${ORIG_LVL:-}" ] && [ "$ORIG_LVL" != "2" ]; then
    sh_cmd restore_log_level.txt "echo $ORIG_LVL > /sys/devices/platform/charger/charger_log_level"
fi

# ---------------------------------------------------------------- host-side filtered views
dmesg_plugged="$OUT/dmesg_plugged.txt"

grep -i -E 'rt9471|hl7138|charger|chg_type|charger_type|bc1|bc12|dpdm|vbus|ibus|pe20|pe50|pe40|aicr|aicl|jeita|power_supply|mtk_charger|mt6358|gauge|battery|soc|ocv|CHG_|tran_bat' \
    "$dmesg_plugged" > "$OUT/dmesg_charging.txt" 2>/dev/null || true

grep -i -E 'healthd|charger|battery|fuelgauge|rt9471|hl7138|power_supply|BatteryService|Charge' \
    "$OUT/logcat_plugged.txt" > "$OUT/logcat_battery.txt" 2>/dev/null || true

# slice kernel log from the unplugged marker to the end (plug event + 3 min)
if grep -q 'KG8_CHARGE_MARK unplugged' "$dmesg_plugged" 2>/dev/null; then
    awk '/KG8_CHARGE_MARK unplugged/{buf=""} {buf=buf $0 "\n"} END{printf "%s", buf}' \
        "$dmesg_plugged" > "$OUT/dmesg_plug_event.txt" 2>/dev/null || true
fi

if command -v zip >/dev/null 2>&1; then
    zip -qr "$OUT.zip" "$OUT"
    echo
    echo "Done: $OUT.zip"
else
    tar -czf "$OUT.tar.gz" "$OUT"
    echo
    echo "Done: $OUT.tar.gz"
fi
