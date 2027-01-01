# kernel_tecno_kg8

Custom Linux kernel source for the **Tecno Spark 8 Pro (KG8 / H698)** — MediaTek
Helio G85 (MT6768), Android 11, mainline-free 4.14.186 tree, built in GitHub
Actions with the exact compiler the stock kernel used (AOSP clang r383902).

There is no official TECNO kernel source for KG8, so this tree is a port:
base is the **Realme C25 / C25s / Narzo 50A (MT6768) Android S kernel source**
(`4.14.186`), configured with the **KG8 stock kernel config** extracted from the
device's own `boot.img`, plus KG8-specific driver work under `kg8/`.

## Device

| Item | Value |
|---|---|
| Device | Tecno Spark 8 Pro (KG8 / H698) |
| SoC | MediaTek MT6768 (Helio G85), ARM64 |
| Shipped Android | 11 (RP1A.200720.011) |
| Stock kernel | `4.14.186-g911263112f80-dirty`, clang 11.0.1 (r383902) |
| Build | `KG8-H698CDEFGH-R-GL` / `KG8-H6110...` |
| Display | 1080x2460, nt36672c 60Hz vdo panel (`hx_sharp_kg8`, `tm_tm_kg8`) |
| Touch | Novatek NT36xxx (SPI, no-flash) + Synaptics TCM |
| Charger | RT9470D + HL7138, MT6358 PMIC |
| Storage | eMMC, A/B slots, dynamic partitions, f2fs with `tran_gc` |
| Boot image | Android boot v2, page 2048, base `0x40080000`, ramdisk `0x47c80000`, tags `0x4bc80000` |

## Repository layout

```
arch/arm64/configs/kg8_defconfig   KG8 kernel config (from stock boot.img)
kg8/build.sh                       build script (clang r383902 + ld.lld)
kg8/repack_boot.py                 replace kernel in stock boot.img (v2)
kg8/prebuilt/boot.img              stock boot.img (ramdisk + dtb + cmdline)
kg8/README.md                      porting notes / roadmap
.github/workflows/build.yml        GitHub Actions build
...                                kernel tree (4.14.186, MT6768)
```

## Building

### GitHub Actions (recommended)

Every push to `main` (and manual **Run workflow** in the Actions tab) builds:

1. downloads/caches clang r383902,
2. runs `make kg8_defconfig` + `make Image.gz`,
3. repacks `boot-kg8.img` from `kg8/prebuilt/boot.img`,
4. uploads artifacts (`boot-kg8.img`, `Image.gz`, `.config`, `System.map`,
   `SHA256SUMS`, `build-info.txt`).

Download the artifact from the workflow run page.

### Locally

```bash
# deps (Debian/Ubuntu)
sudo apt install bc bison flex libssl-dev libelf-dev gcc-aarch64-linux-gnu

# clang r383902 (same compiler as stock)
mkdir -p /opt/clang-r383902
curl -fL -o /tmp/clang.tar.gz \
  "https://android.googlesource.com/platform/prebuilts/clang/host/linux-x86/+archive/refs/tags/android-11.0.0_r48/clang-r383902.tar.gz"
tar -xzf /tmp/clang.tar.gz -C /opt/clang-r383902

bash kg8/build.sh                 # -> out/arch/arm64/boot/Image.gz
python3 kg8/repack_boot.py --stock kg8/prebuilt/boot.img \
  --kernel out/arch/arm64/boot/Image.gz --out out/boot-kg8.img
```

Options: `DEBUG=1` keeps `CONFIG_DEBUG_INFO` (slow), `JOBS=N`, `OUT=dir`,
`CLANG_DIR=dir`.

## Flashing

The bootloader must be unlocked (the device already needs a patched `lk` for the
Power + Volume Down fastboot combo, see the `kg8-lk-fastboot` repo).

```bash
adb reboot bootloader
fastboot devices
fastboot flash boot out/boot-kg8.img     # writes the active boot slot (boot_a)
fastboot reboot
```

Rollback:

```bash
fastboot flash boot stock-boot.img
```

`vbmeta` is not touched; the unlocked bootloader skips AVB verification. If you
ever re-lock, restore stock `boot.img`, `dtbo.img`, `vbmeta.img` first.

## Status

The port boots a fully usable userspace on the KG8 (Android 11 vendor /
Android 16 GSI). Everything below was verified on the device unless marked
otherwise.

### Verified working

- [x] Stock config extracted, tree builds with clang r383902 (GitHub Actions)
- [x] `boot.img` v2 repack tooling (APatch-patched image flashes and boots)
- [x] Display: both KG8 panels (`hx_sharp_kg8` / `tm_tm_kg8`), AAL/PQ
- [x] Touch: Novatek NT36675 no-flash over SPI, firmware download, orientation
- [x] Volume / power keys; reboot / recovery / bootloader / power-off
- [x] Wi-Fi (in-tree gen4m driver; stock vendor `.ko` modules blacklisted)
- [x] Cameras: rear + front (image capture; mirror and colour fixed)
- [x] Camera auto-focus / portrait / manual focus (build 46 restored the stock
      sensor-list order so the HAL maps the AF config to the right sensor;
      back-camera focus and portrait work, front camera quality improved)
- [x] USB OTG host mode (build 47/48: balanced IDDIG IRQ, direct ADC check,
      RT9471 boost; confirmed working on device)
- [x] Fingerprint (Silead HAL + in-kernel `tran_fp`), responsive after build 31
- [x] Flashlight: rear LED from Quick Settings torch **and** camera flash
- [x] Audio: speaker + earpiece playback (build 38, external speaker PA / AW
      amp driven from `tran_audio,audio`), microphone, Bluetooth A2DP audio
- [x] Sensors: proximity (auto-rotate) and ambient light (auto-brightness)
- [x] Vibration, mobile data, calls and SMS
- [x] GPS
- [ ] Battery percentage / cycle count — not fully fixed; still inaccurate on
      device. Needs more testing, logs and work; deferred for now (see below).
- [x] Basic charging through the MTK PMIC path (USB), battery temperature
- [ ] AC / fast charging — RT9471 driver + BC1.2 detection are built, but fast
      charging still does not work on device. Deferred for now (see below).

### Not working / open

- [ ] Camera VCM click on mode / camera switch — build 50 matches stock: the
      AF rail stays on and the lens is not moved at all on open/close
      (pending device test)
- [ ] Battery percentage / cycle count — still inaccurate on device; deferred
- [ ] AC / fast charging — still does not work on device; deferred
- [ ] Wired headset detection / FM radio — not verified yet

### Build 36: fuelgauge daemon ABI translation (battery percentage not fully fixed)

Build 36 (commit `f90947b05`) added a translation layer for the stock
`fuelgauged` daemon ABI. Run 36 logs showed:

- no `FG Version not match` / `size is different` lines in dmesg;
- `POWER_SUPPLY_CAPACITY` came from the daemon (`level 80`, `ui_soc 8013`) and
  `POWER_SUPPLY_CYCLE_COUNT=933`;
- brightness, rear/front flashlight, fingerprint and camera still worked.

However, **battery percentage is still not fully fixed**: on-device use shows
the reported percentage is still inaccurate. This needs more testing, logs and
work, and is deferred for now (see "Deferred work" below).

- [x] **Stock daemon ABI (build 36)**: kernel now translates at the daemon
      boundary:
      - enum counts reduced to stock values 87 / 14 / 10 by excluding the
        donor-only entries (`FG_DAEMON_CMD_GET_BH_DATA`,
        `FG_KERNEL_CMD_FORCE_BAT_TEMP`, `FG_KERNEL_CMD_SEND_BH_DATA`,
        `FG_GET_ZCV_INTR_CURR`, `FG_GET_CHARGE_POWER_SEL`);
      - `GET_CUSTOM_SETTING` returns a 664-byte stock-layout buffer with
        `versionID1=87`, `versionID2=664`, `versionID3=14`,
        `fg_get_max=10`, `fg_set_max=1016`;
      - `GET_DATA` type 0 returns a 14820-byte stock-layout profile table
        (12-byte entries: mah, voltage, resistance, charge_r; no
        `r_pseudo100`), translated from the internal structs;
      - `SEND_DATA` accepts the stock 15484-byte blob (664 + 14820);
      - the kernel OCV fallback turns itself off once the daemon sends
        `SET_KERNEL_UISOC` (and resumes only if the daemon is silent > 60 s).

### Build 37: networking fix + charger bring-up (fast charging still not working)

Build 37 (commits `1ee6ea51f`, `cbd39f304`; CI run `52987331643`, artifact
`kg8-kernel-37`, sha256 `bac538f683470eed1141f57e5c6216c0a71bc5fbe814039642e653fac95ef164`)
contains two changes:

- **GSI networking**: reverted MediaTek's `bpf: fix ubsan error` patch
  (ALPS05247589 / gist `8af7735c6c38`). Its
  `sizeof(array->value) < elem_size * index` check in
  `array_map_update_elem()` always fails for `index > 0` because `array->value`
  is a flexible array member, so `netd` BPF maps were never populated and the
  device had no connectivity on GSI.
- **Charger bring-up**: enabled `CONFIG_CHARGER_RT9471=y` and built
  `rt9471.o` (the stock symbol `CONFIG_CHARGER_RT9470D` does not exist in this
  tree's Kconfig and `rt9471.o` was missing from the charger Makefile). Added
  the `get_ext_chgtyp` charger op and `mtk_ext_chgdet()` in `rt9471.c`
  (DPDMDET BC1.2 toggle + STATUS port poll, matching the stock vmlinux), and
  made MT6358 `hw_charging_get_charger_type()` query `primary_chg`. This
  restores `primary_chg` and BC1.2 detection, but **fast charging still does
  not work on device** after build 37 — it needs more testing, logs and work
  and is deferred for now. The HL7138 divider-charger driver is also still
  missing.

### Build 38: external speaker amp GPIO control (audio) — verified on device

Build 38 (commit `9e62fe72b`; CI run `53005724407`, artifact `kg8-kernel-38`,
sha256 `6b8f6c08a9dbbcbb252cbcfce1461f0ce5e002742b43eee743c9d74f45d2aafa`)
fixed the silent speaker: video played but no sound came from the speaker
because the tree carried the Oplus variant of `mt6768-mt6358.c`, which never
drove the external speaker PA GPIO.

Ported from the stock vmlinux:
- parse the `tran_audio,audio` DT node in probe (`extamp_gpio` = GPIO 476,
  `amp_type_gpio` = GPIO 405, AW/FS PA detection, extamp mode counts, probe
  pulse for FS PA);
- pulse `extamp_gpio` on `SND_SOC_DAPM_POST_PMU` and drive it low on
  `SND_SOC_DAPM_PRE_PMD`;
- expose `Tran_2N1_Speaker_Switch`, `Tran_LoopBack_Switch` and
  `Tran_Amp_PA_Type` mixer controls.

Device log after flashing build 38:

```
mt6768-mt6358 sound: tran_parse_dts_node() pa_type_gpio = 405, value = 1
mt6768-mt6358 sound: tran_parse_dts_node() use aw pa
mt6768-mt6358 sound: tran_parse_dts_node gpio = 476 dualspeaker_gpio -2 speech_mode = 2, normal_mode = 2
mt6768-mt6358 sound: mt6768_mt6358_spk_amp_event(), event 2
mt6768-mt6358 sound: tran_ext_amp_switch+++ ON
mt6768-mt6358 sound: tran_ext_amp_switch+++ OFF
```

Speaker playback works (video with sound), and Bluetooth earbuds connect and
play audio (A2DP) fine.

### Build 39: USB OTG host mode (pending device verification)

Build 39 (commit `a2faf0117`; CI run `53146209507`, artifact `kg8-kernel-39`,
sha256 `9120b2fdbcd6ca92428517b7098e2b85eb444b602e3221cfc0838043650a6686`)
fixes USB OTG: the port worked only as a device (adb/MTP), because the tree's
`mt6768/usb20_host.c` registered the `otg_iddig` platform driver (which drives
MUSB host mode) only inside `OPLUS_FEATURE_CHG_BASIC`, a macro that is disabled
for KG8. So `iddig_int_init()` never ran, no IDDIG interrupt was requested,
`vbus_control` stayed 0 and host mode could never be entered.

Ported from the stock vmlinux:
- `mt_usb_otg_init()` now always registers the `otg_iddig` driver and sets
  `vbus_control = 1` (`CONFIG_MTK_USB_TYPEC` is off, so the IDDIG path is
  used);
- `otg_iddig_probe()` parses `fake_typec_otg_detect` and grabs the
  `AUX_IN4_CHG` IIO channel (KG8 has no real IDDIG pin; the charger side
  reports OTG insert as a fake typec detect);
- `do_host_work()` validates `CONNECTION_OPS_CONN` by reading `AUX_IN4_CHG`:
  only 180..400 mV is treated as a real OTG adapter, anything else re-arms the
  interrupt for the opposite edge and stays in device mode.

With `vbus_control = 1` the existing `_set_vbus()` path enables the RT9471 OTG
boost through `charger_dev_enable_otg()` / `set_boost_current_limit()`.

Expected dmesg after boot: `iddig_eint_num<...>`, `fake_typec_otg_detect = 1`;
when an OTG device is plugged: `id pin assert, connect`, `ret = <mV>`,
`work start, is_host=0, host_on=1`, `rt9471_enable_otg en = 1`.

### Deferred work (battery percentage + fast charging)

Battery percentage and fast charging are **not fixed** and are being skipped
for now. Both need more testing, more logs and more work; we will come back to
them later. Speaker + Bluetooth audio are fixed (build 38); focus moves to the remaining
items below.

### Known gaps / next steps

- [ ] Battery percentage / cycle count: still inaccurate on device; needs more
      testing/logs, deferred for now.
- [ ] AC / fast charging: still not working after RT9471/BC1.2 bring-up; needs
      more work and logs, deferred for now (HL7138 divider charger also missing).
- [ ] Transsion extras: `TRAN_*` drivers, `F2FS_TRAN_GC`, `tran_gc`
- [ ] USB OTG host mode: fix in build 39, pending device test.
- [ ] Wired headset detection / FM radio: not verified yet.
- [ ] Vendor `.ko` modules: align vermagic/CRCs or build in-tree equivalents
- [ ] Recovery `adb shell` SELinux context (userspace sepolicy, not kernel)

### Build checkpoints

| Build | Commit | Device-tested | Result |
|---|---|---|---|
| 30 | `751158066` | yes | Display, touch, keys, Wi-Fi, cameras, fingerprint (slow), charging. Flashlight lit the front LED only; brightness 1 % too bright and 50–100 % flat; battery jumped; thermal SELinux denials. |
| 31 | `7815f96c0` | yes | Rear flashlight works (torch + camera); fingerprint fine; 1 % brightness fixed. 50–100 % still identical; battery % still wrong; front-camera flash dead; thermal HAL works in enforcing. |
| 32 | `43d328c9d` | yes | 50–100 % brightness now differ (12-bit input accepted), but brightness ramps/jumps because the rest of the pipeline stayed 10-bit; front-camera flash still dead; battery % still drops too fast (daemon overrides kernel fallback). |
| 33 | `defbc5bca` | yes | **Brightness fixed** (1/25/50/75/100 % all distinct, no jumps); rear torch + camera flash + fingerprint fine. Battery % still dropped 100 -> 98 in 3 min while plugged in (fallback used instantaneous current + per-call OCV correction). Front flash still dead: camera HAL uses vendor ioctl nr 254, which the kernel rejected with `-ENOTTY`. |
| 34 | `90d92a5f8` | yes | **Front flash fixed** (vendor ioctl nr 254 slide control works, 0 ioctl errors, no crashes). Battery SOC still rose 76 -> 83 in 2 min: the average-current helper returns 0.1 mA units and the IR drop was 10x too large. |
| 35 | `8afa5eb06` | no | Built (CI run `52972191675`, artifact `kg8-kernel-35`, sha256 `5f9a7ff78447f7d852f771beb6654ce58c65197479b6373e0a50bd5eea749d44`): battery SOC with instantaneous current in mA, measured 150 mOhm ESR, filtered OCV, 1 % deadband, avg current /10, expanded `kg8_soc` log. Expected ~89 % at 4.306 V rested OCV. |
| 36 | `f90947b05` | yes | Fuelgauge daemon ABI translation added (no daemon version/size errors, `CYCLE_COUNT=933`), but **battery percentage still inaccurate on device** — needs more testing/logs, deferred. Brightness, flashlight, camera, fingerprint still fine. Charging stuck at USB SDP 500 mA. |
| 37 | `cbd39f304` | yes | Revert MTK BPF array-map bounds check (GSI networking); RT9471 charger + BC1.2 charger-type detection built. **Fast charging still does not work on device** — deferred, needs more testing/logs; HL7138 divider charger still missing. Battery percentage still inaccurate. |
| 38 | `9e62fe72b` | yes | **Speaker audio fixed** (AW PA on `tran_audio,audio` node: `pa_type_gpio = 405` value 1, `extamp_gpio = 476`, `tran_ext_amp_switch+++ ON/OFF` on playback); video plays with sound, Bluetooth earbuds connect and A2DP audio works. Battery percentage and fast charging still deferred. |
| 39 | `a2faf0117` | yes | USB OTG host mode: always register `otg_iddig` driver, set `vbus_control = 1`, parse `fake_typec_otg_detect` + `AUX_IN4_CHG` IIO channel, validate OTG insert (180..400 mV) in `do_host_work()` before enabling MUSB host mode + RT9471 OTG boost. OTG adapter triggers IDDIG but reads ~510 mV, rejected by 180..400 mV window. Battery percentage and fast charging still deferred. |
| 40 | `74b4df0d4` | yes | **USB OTG works** (IDDIG + 180..800 mV window, RT9471 OTG boost, host enumerates). AF power rail now comes up (`regulator_get cam0_vcamaf`, no more `pmic_camaf set 2800 fail`), but **focus / portrait / manual modes still dead**: the vendor HAL asks for motor name `Dummy` (its lens-list lookup fails), which the kernel rejects. OTG is not controlled by the Settings toggle. Battery percentage and fast charging still deferred. |
| 41 | `6a0932482` | yes | AF: `Dummy` motor request mapped to `FP5516WE4AF` (motor opens, `initAF` succeeds), but `dumpsys` still reports `afAvailableModes [0]` and the HAL crashes in `AfMgr::getFocusRange` because the vendor HAL identifies the main sensor as `S5KGM1STEXT2` while the kernel reported `S5KGM1ST` (`0xF8D1`). USB OTG still works, but the Phh toggle writes `tran_battery/OTG_CTL`, which did not exist, so the toggle still did nothing. Battery percentage and fast charging still deferred. |
| 42 | `3ca8911a0` | yes | Camera AF rename to `S5KGM1STEXT2` works for the HAL lens list, but **the back camera no longer starts**: the power-sequence table in `imgsensor_cfg_table.c` was still guarded by `S5KGM1ST_MIPI_RAW`, so the new `s5kgm1stext2_mipi_raw` name matched no power entry (`enable list NULL`, `get_imgsensor_id failed`, `No imgsensor alive`). OTG toggle still did nothing: `platform_device_register_simple("tran_battery")` fails with `-EEXIST` because the DT already has a `tran_battery` device, so `OTG_CTL` never appeared. Front camera quality still below stock (OTP/LSC disabled). CI run `53166152165`, image sha256 `faec00ab420dceb01e13fba75261a3a109bca7f26d241a6ba8d7f9df897db8df`. |
| 43 | `6fe384807` | yes | OTG_CTL node now exists (`kg8: OTG_CTL ready`) and the Phh toggle writes 0/1, but **OTG still did not start**: the driver only reacts to a new IDDIG edge, so enabling host mode while the adapter was already plugged (the IDDIG edge had been ignored) did nothing. **Camera still did not open**: `open()` stored `imgsensor_info.sensor_id` (`0x2000F8D1`) in a `kal_uint16`, truncating it to `0xF8D1`, so the ID check right after the "open success" print failed and returned `ERROR_SENSOR_CONNECT_FAIL` (HAL logged `configure - No such device`). Front camera OTP could not be evaluated because the camera HAL never got past the main sensor. Local build, image sha256 `b58ab3776a5b13f09e303185616aabed932b8b5b5d6bbf23d41986be3f0a2758`. |
| 44 | pending | **Camera open fixed**: `open()` uses `kal_uint32 sensor_id` so the `0x2000F8D1` ID check passes. **OTG enable fixed**: `mt_usb_otg_set_host_allowed(true)` re-runs the connect work when an OTG adapter is already plugged (and the IDDIG edge was ignored while disabled). Front camera OTP from build 43 stays in. Local build, image sha256 `2276c837511675a5f09fea0fdfdf13af74a60cc53ac2de0402cdc417c2033418`. Battery percentage and fast charging still deferred. |

### Build 40: camera AF (FP5516WE4AF + vldo28) and OTG detection diagnostics

Build 40 fixes camera auto-focus / portrait mode and improves USB OTG
detection:

- **AF power**: the lens driver force-defined `OPLUS_FEATURE_CAMERA_COMMON`,
  so `AFRegulatorCtrl()` took the OPLUS `pmic_ldo_set_voltage_mv(7, 2800)`
  path and failed on KG8 (no fan53870/wl2868). It now uses the stock regulator
  logic, resolving the VCM rail from DT (`camera_hw` `cam0_vcamaf`/`vcamaf`,
  `camera_af_lens` `camaf_m1_pmic` or `CAMERA_MAIN_AF` `vldo28`) and
  enabling it at 2.8 V.
- **AF motor driver**: the stock KG8 kernel ships `FP5516WE4AF` (not
  `FP5516AF`). The HAL-requested motor name therefore never matched the OPLUS
  list and `AF_SetMotorName()` left `g_pstAF_CurDrv` NULL, disabling focus,
  manual focus and portrait mode. Added `FP5516WE4AF` (ported from stock
  vmlinux: init sequence `02/01, 02/00, 02/02, 06/40, 07/60`, register
  0x03/0x04 position read, 3-byte position write, mid-stroke park on release,
  folder name `fp5516we4af`) and registered it in `g_stAF_DrvList`. The
  requested motor name is now logged (`requested Motor Name : ...`).
- **USB OTG**: the run39 test showed the IDDIG interrupt firing only for the
  OTG adapter, but `AUX_IN4_CHG` read ~506-510 mV on this board, outside the
  stock 180..400 mV window, so host mode was rejected. The acceptance window
  is widened to 180..800 mV and the raw/calibrated ADC value plus
  `devinfo[0x6a]` are logged (`ret = <mV> (val=<adc> devinfo6a=0x...)`).
- Log collector now snapshots `dmesg`/`logcat` on-device before the OTG step
  and waits for adb to return, so host-mode adb disconnect no longer loses
  logs; it also dumps `chosen/atag,devinfo` and IIO auxadc channels.

Expected on device:
- Camera: `MAINAF [AF_Open] ... regulator_get ...`, `Motor Name : FP5516WE4AF`,
  `TargetPosition = ...` on focus; `afAvailableModes` in `dumpsys` should list
  focus modes instead of only OFF.
- OTG: `do_host_work ... ret = <mV> (val=... devinfo6a=...)`,
  `work start, is_host=0, host_on=1`, `rt9471_enable_otg en = 1`.

### Build 41: camera AF via `Dummy` mapping + OTG toggle control

Build 40 run logs (kernel `#3 SMP PREEMPT Fri Jan 1 23:00:50 CST 2027`) showed:

- `MAINAF [AFRegulatorCtrl] Camera Power enable` — the AF rail now powers up.
- `MAINAF [AF_SetMotorName] requested Motor Name : Dummy` — the stock vendor
  HAL never asks for `FP5516WE4AF`; its lens-list lookup falls back to the
  `Dummy` entry. The kernel returned `-1`, so AF init aborted and
  `dumpsys` reported `afAvailableModes [0]` (OFF only) for the back camera.
- OTG host mode works: IDDIG insert → `do_host_work ... ret = 511` →
  `work start, is_host=0, host_on=1` → `rt9471_enable_otg en = 1`. But the
  Phh "USB OTG" toggle only sets `persist.sys.phh.transsion.usbotg`; the
  `dual-role-usb20` `mode` attribute is read-only (`property_is_writeable`
  returned 0), so the toggle had no effect.

Build 41 changes:

- `drivers/misc/mediatek/lens/main/main_lens.c` — when the HAL requests the
  `Dummy` motor name (and no list entry matches), bind it to the KG8 main
  motor `FP5516WE4AF` instead of failing, and log
  `kg8: Dummy request -> FP5516WE4AF`.
- `drivers/misc/mediatek/usb20/mtk_dual_role.c` — `mode`, `power_role` and
  `data_role` are now writable. `dfp` / `source` / `host` allow OTG host mode,
  `ufp` / `sink` / `device` block it and tear down an active host session.
- `drivers/misc/mediatek/usb20/mt6768/usb20_host.c` — host mode stays allowed
  by default (so OTG works without touching Settings); `do_host_work()` drops
  IDDIG inserts while OTG is disabled and re-arms the interrupt.

Expected on device:
- Camera: `MAINAF [AF_SetMotorName] kg8: Dummy request -> FP5516WE4AF`,
  `TargetPosition = ...` on focus, and `afAvailableModes` listing focus modes.
- OTG: `kg8: otg host allowed = 0` when the Settings toggle is off (OTG
  adapter ignored), `kg8: otg host allowed = 1` when on.

### Build 42: main sensor as `S5KGM1STEXT2` + `tran_battery/OTG_CTL`

Run 41 logs showed the `Dummy` → `FP5516WE4AF` mapping works
(`FP5516WE4AF_DRV [initAF]` runs), but the HAL still reports
`afAvailableModes [0]` for the back camera and later crashes in
`NS3Av3::AfMgr::getFocusRange` (null lens). The vendor HAL's sensor list
identifies the main camera as `S5KGM1STEXT2_MIPI_RAW` (ID `0x2000F8D1`, same
as the stock KG8 kernel's dedicated `s5kgm1stext2` driver), while this tree
reported the donor `S5KGM1ST` identity (`0xF8D1`). The HAL's lens-list lookup
therefore missed and fell back to `Dummy`.

Build 42 changes:
- main sensor driver folder renamed to `s5kgm1stext2_mipi_raw`, reports
  `S5KGM1STEXT2_SENSOR_ID` (`0x2000F8D1`) in `get_imgsensor_id`, `open` and
  `SENSOR_FEATURE_CHECK_SENSOR_ID`; `kdSensorList` and
  `CONFIG_CUSTOM_KERNEL_IMGSENSOR` use `s5kgm1stext2_mipi_raw`;
- added `kg8_otg_ctl.c` exposing `/sys/devices/platform/tran_battery/OTG_CTL`
  (the exact path the Phh handler's `find /sys/ -path *tran_battery/OTG_CTL`
  looks for), wired to `mt_usb_otg_set_host_allowed()`; `0` blocks OTG and
  tears down an active host session, `1` allows it;
- log collector now feeds commands to the device root shell on stdin (fixes
  the broken `dmesg_camera.txt` quoting) and records the `OTG_CTL` node.

Expected on device:
- Camera: `S5KGM1STEXT2 open success: 0x2000f8d1`, HAL requests
  `FP5516WE4AF` (or the `Dummy` mapping still catches it), `dumpsys
  media.camera` shows `afAvailableModes [0 1 2 3 4]` for device 0, and
  `TargetPosition` appears on focus.
- OTG: `/sys/devices/platform/tran_battery/OTG_CTL` exists; toggling Settings
  "USB OTG" writes 0/1 and logs `kg8: otg host allowed = 0/1`.

### Build 43: back camera power table, OTG_CTL on the DT device, ov8856 OTP

Run 42 logs showed three regressions/gaps:

1. **Back camera dead**: `sensor_idx 0 ... enable list NULL` and
   `S5KGM1STEXT2 get_imgsensor_id failed` → `No imgsensor alive`. The
   `sensor_power_sequence[]` table in
   `camera_project/kg8_h698/camera_hw/imgsensor_cfg_table.c` was still guarded
   by `#if defined(S5KGM1ST_MIPI_RAW)` with the old driver name, so the renamed
   `s5kgm1stext2_mipi_raw` matched no power entry (confirmed in vmlinux: the
   ext2 name string had only one pointer, in `kdSensorList`). The entry now
   covers `S5KGM1STEXT2_MIPI_RAW` and uses `SENSOR_DRVNAME_S5KGM1STEXT2_MIPI_RAW`.
2. **OTG toggle dead**: `kg8_otg_ctl.c` used
   `platform_device_register_simple("tran_battery")`, which returns `-EEXIST`
   because the KG8 DT already defines a `tran_battery` device (compatible
   `tran,chg_fun`) with no driver bound — so `OTG_CTL` never appeared. It now
   finds that device with `bus_find_device_by_name(&platform_bus_type, NULL,
   "tran_battery")` and creates `OTG_CTL` on its kobject (fallback to the
   simple registration only if absent), and logs `kg8: OTG_CTL ready` /
   `kg8: OTG_CTL set to %d`.
3. **Front camera quality**: the local `ov8856ff_mipi_raw` driver had the OTP
   code commented out and three init-table values differing from stock
   (`0x3614` 0x60→0x50, `0x3D85` 0x17→0x14, missing `0x3837=0x10`). Restored
   the stock values and ported `read_otp`/`apply_otp` from the stock
   disassembly: OTP load 0x7010–0x720D via 0x3D84/0x3D88..8B/0x3D81, AWB block
   at 0x7010 → 0x7011 or 0x701E with checksum at +12, gains to 0x5019–0x501E
   and 0x59F0..0x59F8, LSC block at 0x702B → 0x702C or 0x711D (240 bytes,
   checksum at +240) written to 0x5900.. and `0x5000 |= 0x20`; `open()` now
   runs stream-on → `read_otp` → `apply_otp` → stream-off.

Expected on device:
- Back camera: `S5KGM1STEXT2 get_imgsensor_id success` / `open success`,
  `dumpsys media.camera` device 0 `afAvailableModes [0 1 2 3 4]`.
- OTG: `/sys/devices/platform/tran_battery/OTG_CTL` exists (0/1); toggle OFF
  + plug is ignored, toggle ON + plug enters host mode.
- Front camera: `dmesg | grep OV8856` shows `Apply the sensor OTP`; color and
  shading should match stock.

### Build 44: camera open ID truncation + OTG enable-while-plugged

Run 43 logs showed the previous two fixes were only half working:

- **Camera still did not open**: dmesg printed
  `S5KGM1STEXT2 open success: 0xf8d1` instead of `0x2000f8d1`. `open()` declared
  `kal_uint16 sensor_id`, so assigning `imgsensor_info.sensor_id` (`0x2000F8D1`)
  truncated it to `0xF8D1`; the check `if (imgsensor_info.sensor_id != sensor_id)`
  immediately returned `ERROR_SENSOR_CONNECT_FAIL`, and the HAL reported
  `configure (operationMode:0) - No such device`. Fixed by making it
  `kal_uint32`.
- **OTG did not start when enabled after plugging**: `OTG_CTL` worked
  (`kg8: OTG_CTL set to 1` → `otg host allowed = 1`), but the driver only acts
  on a new IDDIG edge. Timeline from the log: adapter plugged at 292 s while
  host was disabled → `OTG host disabled, ignore insert`; toggle set to 1 at
  297 s → nothing; toggle off/plug again at 318 s → ignored; toggle to 1 at
  322 s → still nothing. `mt_usb_otg_set_host_allowed(true)` now checks
  `iddig_req_host || fake_otg_insert` and re-issues `mt_usb_host_connect(0)`
  with the IRQ disabled so the connect work re-arms it cleanly.
- Front camera OTP from build 43 remains in place and can now be tested.

Expected on device:
- Camera: `S5KGM1STEXT2 open success: 0x2000f8d1`, no `No such device` in
  `dumpsys media.camera`, preview works, `afAvailableModes [0 1 2 3 4]`.
- OTG: enable the toggle, plug the adapter (or enable it while already
  plugged) → `do_host_work ... work start`, `rt9471_enable_otg`, USB device
  enumerates.

### Build 45: OTG re-enable ADC check, IDDIG IRQ balance, AF SETPARA

Run 44 logs (`dmesg_camera.txt`, `dumpsys_media_camera.txt`):

- **AF still dead**: `MAINAF [AF_SetMotorName] requested Motor Name : Dummy`
  and `dumpsys` device 0 (BACK) still reported `afAvailableModes [0]`, while
  devices 1 and 2 (FRONT) reported `[0 1 2 3 4]`.  The HAL then crashed in
  `NS3Av3::AfMgr::getFocusRange` (null lens) when the front camera ran AF.
- **OTG**: `Unbalanced enable for IRQ 67` on repeated toggles.

Build 45 changes:
- `usb20_host.c`: IDDIG IRQ enable/disable is tracked and balanced; enabling
  host mode reads `AUX_IN4_CHG` directly and only starts host mode when an
  adapter is present; the IDDIG direction is derived from the requested state.
- `FP5516WE4AF.c`: accept `AFIOC_S_SETPARA` instead of returning `-EPERM`.
- `ov8856ff`: OTP (AWB/LSC) load/apply disabled again (unverified port).

### Build 46: restore the stock KG8 sensor list order (AF / portrait fix)

Root cause of the dead auto-focus and the front-camera AF crash:

The vendor camera HAL keeps its per-sensor configuration (AF motor name,
`afAvailableModes`, lens metadata) in a table indexed by the **index of the
sensor in the kernel's `kdSensorList`**.  Stock KG8 order (extracted from the
stock kernel image at `0x1888048`, 48-byte entries `{u32 id, char name[32]}`):

| idx | name | id |
|---|---|---|
| 0 | `ov02b1b_mipi_raw` | `0x02b1` |
| 1 | `s5kgm1st_mipi_raw` | `0xf8d1` |
| 2 | `s5kgm1stext2_mipi_raw` | `0x2000f8d1` |
| 3 | `ov8856ff_mipi_raw` | `0x885b` |
| 4 | `gc08a3_mipi_raw` | `0x08a3` |
| 5 | `gc02m1b_mipi_raw` | `0x02e1` |
| 6 | `gc6153_serial_yuv` | `0x6153` |

Build 42 renamed the main driver and dropped `s5kgm1st_mipi_raw`, leaving
`kdSensorList` as `[s5kgm1stext2, ov8856ff, gc02m1b, ov02b1b, gc6153,
gc08a3]`.  Every sensor therefore landed on another sensor's configuration:

- index 0 (main) -> stock entry 0 = `ov02b1b` -> no AF, motor `Dummy`,
  `afAvailableModes [0]`;
- index 1 (front) -> stock entry 1 = `s5kgm1st` -> AF enabled on a camera with
  no VCM -> `AfMgr::getFocusRange` null-lens crash.

Build 46 changes:
- restore `kg8_h698/s5kgm1st_mipi_raw/` (stock driver, `S5KGM1ST_SENSOR_ID`
  `0xF8D1`, 16-bit module-id read) and rename the ext2 driver's init symbol to
  `S5KGM1STEXT2_MIPI_RAW_SensorInit`;
- reorder `kdSensorList` in `common/v1/imgsensor_sensor_list.c` to the exact
  stock order above;
- `kg8_defconfig`: `CONFIG_CUSTOM_KERNEL_IMGSENSOR` back to the stock string
  `"s5kgm1st_mipi_raw s5kgm1stext2_mipi_raw gc08a3_mipi_raw ov8856ff_mipi_raw
  gc02m1b_mipi_raw ov02b1b_mipi_raw gc6153_serial_yuv"` (probe order);
- `imgsensor_cfg_table.c`: separate power-sequence entries for
  `s5kgm1st_mipi_raw` and `s5kgm1stext2_mipi_raw`.

Expected on device:
- `dmesg`: `S5KGM1ST get_imgsensor_id success: 0xf8d1`, `imgsensor_set_driver:
  [0][1][s5kgm1st_mipi_raw]` and `[1][3][ov8856ff_mipi_raw]`;
- `dumpsys media.camera`: device 0 `afAvailableModes [0 1 2 3 4]`, devices 1/2
  `[0]`;
- `MAINAF [AF_SetMotorName] requested Motor Name : FP5516WE4AF` and
  `TargetPosition = ...` when focusing; no `AfMgr::getFocusRange` crash.

### Build 47: keep the AF rail up across camera mode switches

Run 46 device logs confirmed the sensor list fix:
`S5KGM1ST get_imgsensor_id success: 0xf8d1`, the HAL now requests the stock
motor `DW9800WAF` (the FP5516WE4AF VCM is register compatible), back-camera
focus and portrait work and the front camera quality improved.

Remaining problem reported on device: an audible mechanical click inside the
phone every time the camera app switches modes on the back camera.

Cause: every mode switch closes and re-opens the camera, and the HAL calls
`AF_Release` -> `AF_Open` on each switch.  `AFRegulatorCtrl(Stage 2)` disabled
`cam0_vcamaf` immediately, so the VCM lost power for ~0.4 s and the lens
snapped between positions on every switch (stock does not power-cycle the
rail here).

Build 47 changes:
- `drivers/misc/mediatek/lens/main/main_lens.c`: `AFRegulatorCtrl` Stage 2 no
  longer disables the AF regulator immediately; it schedules a delayed work
  that turns the rail off after 2 s.  Stage 1 cancels the pending work before
  enabling, so a quick re-open (mode switch) never power-cycles the VCM.  The
  rail is still cut 2 s after the camera is closed for real.

OTG note: the kernel handles a toggle in ~0.2 s (work start -> RT9471 enable
-> work end); the remaining delay is in the userspace property handler and
USB enumeration, matching stock behaviour.

### Build 48: stop re-initialising the VCM on every mode switch

Run 47 device logs: the AF rail stayed powered across back-camera mode
switches (`AF power off scheduled in 2000 ms`, no delayed off between the
sub-2 s switches) and OTG is confirmed fixed, but the mechanical click was
still audible when switching modes/camera.

Two remaining causes in the lens path:

1. `main_lens.c` still powered the AF rail down after a 2 s idle (cutting it
   while the front camera was open, and again after closing the camera), so
   the back-camera VCM snapped to rest and back.
2. `DW9800WAF.c` ran `initdrv()` on the first `AFIOC_T_MOVETO` after every
   `AF_Open` (`*g_pAF_Opened == 1`).  `initdrv()` pulses the VCM control
   register 0x02 (standby/active), which releases the lens and produces the
   click, and the HAL re-opens the AF device on every mode/camera switch.
   In addition `i2c_read()` checked for a 2-byte send instead of 1, so the
   position readback always failed and the cached position was reset to 0
   on every open.

Build 48 changes:
- `main_lens.c`: the AF rail (`cam0_vcamaf`) is enabled once and left on
  (no delayed power-off); Stage 2 only logs `AF power kept on`.
- `DW9800WAF.c`: `initdrv()` runs only the first time or when the rail was
  actually power-cycled; otherwise the current position is read back from
  the VCM (with `i2c_read()` fixed) and the lens is not touched when the
  HAL requests the position it already holds.
- New dmesg line `DW9800WAF reopen: target=... pos=... need_init=...`
  (once per AF open) shows what the HAL requests and whether the driver had
  to re-initialise.
- `collect_logs.sh`: include `DW9800WAF` lines in `dmesg_camera.txt`.

### Build 49: park the VCM gently instead of slamming it to 0 on mode switch

Run 48 device logs showed the last remaining click source.  The AF rail stayed
powered and `initdrv()` was skipped as intended (`need_init=0`), but the
vendor HAL starts every camera session with `MOVETO 0`:

```
DW9800WAF reopen: target=0 pos=512 need_init=1
DW9800WAF reopen: target=0 pos=452 need_init=0
DW9800WAF reopen: target=0 pos=366 need_init=0
```

Because the rail stayed on, the lens was still held at its last focus position
(~450 of 1023) when the HAL asked for 0, so the driver wrote 0 in one DAC step
and the lens slammed into the infinity stop (the audible click).

Build 49 changes (`DW9800WAF.c`):
- on `AF_Release` the driver now ramps the lens down to 0 in small steps
  (`KG8_PARK_STEP` 16 units, ~1.5 ms per step, ~45 ms for a mid-range
  position), which is silent;
- the next session's open-time `MOVETO 0` then matches the current position and
  is a no-op, so nothing moves when switching modes or cameras;
- new dmesg line `DW9800WAF parked lens at 0` once per camera close.

### Build 50: no lens movement on camera open/close (stock behaviour), stock version string

Run 49 logs: the park ramp worked (`DW9800WAF parked lens at 0`, 69 ms) and the
click became quieter, but the next open still read `hw_pos=35/56` and the HAL's
`MOVETO 0` wrote 0 in one step, leaving a residual tick.

Stock does not move the lens at all between sessions: its `AFRegulatorCtrl`
for this project ends up on a dummy regulator (no `MAINAF`/vldo28 supply in
the KG8 DTB), so the AF rail is never cut, and the broken position readback
makes the HAL's open-time `MOVETO 0` a no-op.  The lens simply stays where the
last session left it.

Build 50 changes:
- `DW9800WAF.c`: removed the release-time park ramp; on `AF_Open` the driver
  keeps the rail on, does not re-run `initdrv()`, logs the real hardware
  position (`DW9800WAF reopen: target=0 hw_pos=... need_init=...`) and reports
  the current position as 0, so the HAL's first `MOVETO 0` is a no-op and the
  lens does not move at all on mode / camera switch.
- kernel version string back to stock: `CONFIG_LOCALVERSION` is again
  `"-g911263112f80-dirty"` (`uname -r` -> `4.14.186-g911263112f80-dirty`,
  matching the stock kernel).

## Credits / license

- Kernel: Linux 4.14.186, GPL-2.0 (see `COPYING`).
- Base tree: [realme-kernel-opensource/realme_C25_C25s_Narzo-50A-AndroidS-kernel-source](https://github.com/realme-kernel-opensource/realme_C25_C25s_Narzo-50A-AndroidS-kernel-source)
  (GPL-2.0). Reference consulted: [ramabondanp/kernel_samsung_a32_dump](https://github.com/ramabondanp/kernel_samsung_a32_dump).
- KG8 config, DTBO/vbmeta/boot layout and patches: derived from the device's own
  firmware dumps.
- Fastboot key-combo patch for the KG8 bootloader: [kg8-lk-fastboot](https://github.com/yeasin0423/kg8-lk-fastboot)
  (32-bit port of [RapliVx/Tachikoma](https://github.com/RapliVx/Tachikoma)).
