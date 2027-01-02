# KG8 build history

Per-build notes, checkpoints and the device logs that drove each fix.  The
short status checklist lives in the root [`README.md`](../README.md); porting
and bring-up notes for the individual drivers are in
[`kg8/README.md`](README.md).

## Build checkpoints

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
| 44 | `b1713b976` | yes | **Camera open fixed**: `open()` uses `kal_uint32 sensor_id` so the `0x2000F8D1` ID check passes. **OTG enable fixed**: `mt_usb_otg_set_host_allowed(true)` re-runs the connect work when an OTG adapter is already plugged (and the IDDIG edge was ignored while disabled). Front camera OTP from build 43 stays in. Local build, image sha256 `2276c837511675a5f09fea0fdfdf13af74a60cc53ac2de0402cdc417c2033418`. Battery percentage and fast charging still deferred. |
| 45 | `9b1ab23d8` | yes | OTG re-enable reads `AUX_IN4_CHG` directly and derives IDDIG direction from requested state; IDDIG IRQ enable/disable balanced; `FP5516WE4AF` accepts `AFIOC_S_SETPARA`; unverified OV8856 OTP disabled. |
| 46 | `efce44bea` | yes | **Back-camera AF / portrait fixed**: restored the stock `kdSensorList` order (7 sensors, `s5kgm1st` back at index 1, `s5kgm1stext2` at index 2, `ov8856ff` at index 3), restored `s5kgm1st_mipi_raw` driver, separate power-sequence entries. HAL now requests the stock motor `DW9800WAF`; focus and portrait work, front camera quality improved. |
| 47 | `ce3ba2659` | yes | AF rail kept powered across camera mode switches (Stage 2 delayed power-off cancelled on re-open); mechanical click on mode switch still audible. |
| 48 | `eb3c9bb68` | yes | AF rail never powered down (kept on permanently); `initdrv()` runs only on first open or after a real rail power-cycle; `i2c_read()` fixed so the VCM position readback works; click still audible because HAL sends `MOVETO 0` on every open. |
| 49 | `20adc5180` | yes | Release-time park ramp (16-unit steps) so the HAL's open-time `MOVETO 0` is a no-op; click became quieter but a residual tick remained. |
| 50 | `4ab54276a` | yes | No lens movement on camera open/close (match stock): release park removed, open reports current position as 0 so `MOVETO 0` is a no-op, real `hw_pos` logged; kernel version string restored to `4.14.186-g911263112f80-dirty`. |
| 51 | `b1c042e64` | yes | Slow AF ramp with end-stop margin (`KG8_POS_MARGIN`), smoothed UI SOC estimator, RT9471 VBUS detect kick; first-open click still present. |
| 52 | `595a46bb5` | yes | First-open click: AF rail kept powered from boot; UI SOC estimator flip-flop stopped; boot park added (fails with I2C NACK, click persists). |
| 53 | `d096c1400` | yes | AF rail powered and VCM parked at boot; boot park still NACKs right after rail enable, so first open still ran `initdrv()`. |
| 54 | `3ee3f5a96` | yes | Boot park retried; enumerated USB port classified as USB; click still audible on first open. |
| 55 | `37302c8e7` | yes | **First-open VCM click fixed (verified on device)**: added `initdrv_soft()` (ring-control registers only, no `PD` pulse, DAC untouched); `moveAF()` uses it on `need_init` so the lens stays at the position read from the chip; boot-time `Park()` and its retry removed, AF rail still enabled at boot. CI run `53280755615`, artifact `kg8-kernel-55`, sha256 `42bcce3659e9175cfbdc0a20aa7a59627866abeb9fba446556d7562c17b24d43`. |
| 56 | `3b0ba0464` | yes | Removed the duplicate `lens_actuator_main_af` platform device (the DT `mediatek,camera_af_lens` node already provides it), so `AF_probe()` runs once and `i2c_add_driver()` no longer fails with `-EBUSY`; README split into a short checklist plus this build history. CI run `53283585869`, artifact `kg8-kernel-56`, sha256 `f00e15bee0d320294c07ded6faeef9a193b7d0a9b140ece098995830a727498e`. |
| 57 | `79b85cf85` | no | Added the HL7138 divider-charger driver (`hl7138.c/h`, from the X663 MT6768 port, adapted to the 4.14 in-tree headers), the missing `charger_class` DPDM/I2C-trans/ADC ops and wrappers, and the `CHARGER_HL7138` Kconfig/Makefile entries. CI run `53293756736`, artifact `kg8-kernel-57`, sha256 `8e5b0de689f72bd27445ba3fcb2697a05068f9ebf85389588b9d80f1414ba270`. |
| 58 | `d6f2f646b` | no | Added the 33 W Flash Charge stack: `rfc_ta` (I2C TA at 0x1b, CRC8 command protocol), `pca_rfc_ta` (prop_chgalgo TA `pca_ta_rfc` for PE5), `tran_usb_switch` (RFC adapter detect via HL7138 DP/DM, exposes `usb_switch` psy), and `mtk_charger_wakeup()`. CI run `53294644818`, artifact `kg8-kernel-58`, sha256 `8110a3c3fbb0ab2eefe5710d969bfbc92cbf8641d4d3d4e4a64598972b150abc`. |
| 59 | `c7969b6db` | no | Build 59 fixes from build 58 logs: added `hl7138` `.enable` op (so `pca_mtk_chg` can enable the divider charger), added `rt9471` `.enable_hz` op (PE5 needs swchg HZ), and moved `tran_usb_switch` RFC detection from the atomic power_supply notifier into a workqueue (fixes RCU warning from I2C in atomic context). CI run `53297816407`, artifact `kg8-kernel-59`, sha256 `a1e4a20b7672e16c5e15377a0c6daeb2ba66411ad4822310673fa887f0f5cc0c`. |
| 60 | `4acff96bc` | yes | **PE5 33 W direct charging holds (verified on device)**: PE5 enters within ~1 s of plug and stays in `CC_CV` for the whole log — peak 9.28 V / 2.05 A at the TA, 4.48 V / 4.11 A into the battery (~18 W at 73 % SOC), tapering to ~9.1 V / 1.4 A and ~13 W at 76 % SOC. Build 60 fixes from build 59 logs: added an RT9471 VSYS ADC fallback in `pca_mtk_chg` (uses HL7138 VOUT / battery voltage, since RT9471 has no ADC) so PE5 CC/CV no longer aborts on `get vsys fail(-524)`, and made `pca_rfc_ta` wait up to 250 ms for `usb_switch` RFC detection so PE5 starts immediately instead of after a 15 s PE20 attempt. CI run `53300749052`, artifact `kg8-kernel-60`, sha256 `bb1275fc3c0805c9466baa45ceb3e17943a1028841ef4d2eaf17542dbfc9f4e1`. |
| 61 | `0629dde84` | yes | USB data-port charging fix: skip AICL (`run_aicc`) and PE+/PE+20 detection for `STANDARD_HOST`/`CHARGING_HOST` in `mtk_switch_charging.c`, so the input limit is `charging_host_charger_current` (1500 mA from DT) and the charger's MIVR/DPM loop regulates the port instead of the AICC sweep dropping AICR to 50 mA every cycle. Device log (`kg8_charge_logs_20270102_204812.zip`) now matches stock: `setting:1500 1500 type:2 ... aicl:-1`, AICR 1500 mA, no AICC sweeps, VBUS 4.428 V. |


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

### Build 39: USB OTG host mode (verified in build 40)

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


### Builds 51-55: eliminate the VCM click (first open and mode switch)

Builds 47-50 kept the AF rail powered and stopped moving the lens on open/close,
but the first camera open after boot still produced a click.  Root cause found
in the build 55 logs: the boot-time `DW9800WAF_Park()` call failed with an I2C
NACK right after `cam0_vcamaf` was enabled, so `g_vcm_initialized` stayed false
and `need_init` was true at the first open.  `initdrv()` then wrote `PD=1` and
`PD=0`, which released the voice coil motor and let the lens spring back — the
audible click.

Build 55 (`37302c8e7`) changes:
- `DW9800WAF.c`: added `initdrv_soft()` — writes only the ring-control
  registers (`0x02=0x02`, `0x06=0x40`, `0x07=0x60`), never touches `PD` and
  never changes the DAC.  `moveAF()` calls it instead of `initdrv()` when
  `need_init` is set, so the lens stays at the position just read from the
  chip.
- `main_lens.c`: removed the boot-time `DW9800WAF_Park()` call and its delayed
  retry; the AF rail is still enabled at boot in `AF_i2c_probe`, so the chip's
  power-up default (DAC 512) happens at boot rather than at first open.

Device log after flashing build 55 (`dmesg_camera.txt`):

```
[    2.666985] MAINAF [AFRegulatorCtrl] regulator_enable 0
[    2.672503] MAINAF [AF_i2c_probe] Attached!!
[  157.759693] DW9800WAF reopen: target=0 hw_pos=512 need_init=1
[  163.562412] MAINAF [AFRegulatorCtrl] AF power kept on (rail stays enabled)
[  164.322195] DW9800WAF reopen: target=0 hw_pos=410 need_init=0
[  166.088571] DW9800WAF reopen: target=0 hw_pos=159 need_init=0
```

- boot: rail enabled once, no park attempt and no I2C error;
- first open: `hw_pos=512` (chip power-on default, already powered), `need_init=1`
  handled by the soft init, no `PD` pulse, no click;
- later opens: `need_init=0`, `hw_pos` tracks the last focus position
  (410/159/409/9/424/32), so the lens is never moved on mode / camera switch;
- no I2C errors in dmesg, ramoops or logcat; AF still moves normally.

The same build also removes the duplicate platform probe at boot
(`lens_actuator_main_af: probe ... failed with error -16`): the DT already
instantiates the `mediatek,camera_af_lens` device, so registering a second
platform device in `MAINAF_i2C_init()` made `AF_probe()` run twice and the
second `i2c_add_driver()` returned `-EBUSY`.  The manual platform device
registration is gone and `AF_probe()` now registers the i2c driver only once.


### Build 56: device verification

Logs collected after flashing build 56 confirm the camera side is clean:

- boot now shows a single `AF_probe` and a single `AF_i2c_probe`; the
  `Driver 'MAINAF' is already registered` / `lens_actuator_main_af ... error -16`
  messages are gone;
- camera opens, `dumpsys media.camera` reports `afAvailableModes [0 1 2 3 4]`
  for device 0, captures are submitted and the VCM reports `hw_pos=512` on the
  first open and `need_init=0` afterwards (496 / 9 / 408), no I2C errors.

One kernel panic was recorded on the previous boot (`ro.boot.bootreason =
kernel_panic`, `persist.sys.boot.reason.history = kernel_panic`): CPU6 took an
undefined instruction at `SyS_openat+0xc` at 5.204173 s, exactly 1 us after
`init` logged `[+] KP V Unwrap func: ffffff878446bea0` (the Transsion init
"KP" runtime kernel-text patch that redirects `init.rc` opens).  The same KP
sequence appears on every boot, so this is a rare race in that userspace
patching mechanism, not in the lens driver (which probes at 2.66 s), and the
phone booted normally on the automatic retry.  Keep an eye on it if it
recurs.


### Build 56 charger test: stock 33W charger stays at 5 V (AC / fast-charging analysis)

Logs: `kg8_charge_logs_20270102_173754.zip` collected with the charging-only
collector (`kg8/collect_logs.sh` v3, commit `e3b33e2c2`) on build 56
(`proc_version` `4.14.186-g911263112f80-dirty ... Sat Jan 2 10:26:00 UTC 2027`,
identical to the build 56 camera logs) with the stock Tecno 33 W charger
(5 V/3 A or 10 V/3.3 A, USB-A to C).  Battery was at 82-83 %, 22-24 C.

What the logs show:

- **BC1.2 / charger detection works.**  RT9471 `mtk_ext_chgdet` polls
  `port_stat = 0` then `port_stat = 15`, reports `chg_type = 4`
  (`STANDARD_CHARGER`, DCP) at 3941.08 s; `hw_charging_get_charger_type:
  charger type = 4`, `dump_charger_name: charger type: 4, Standard Charger`.
  `ac` and `charger` power_supply nodes are online, `usb` is offline,
  `dumpsys battery` shows `AC powered: true`.
- **Normal 5 V charging works at the stock DT limits.**  `mtk_switch_charging`
  logs `force:0 thermal:-1,-1 pe4:-1,-1,0 setting:2000 2200 type:4` and sets
  RT9471 `aicr = 2000 mA`, `ichg = 2200 mA`, `cv = 4450 mV` (stock DT
  `ac_charger_input_current = 2 A`, `ac_charger_current = 2.2 A`,
  `battery_cv = 4.45 V`).  Battery current starts at 1.64 A and settles to
  ~1.30-1.35 A with `VBAT` at 4.454 V, i.e. already in CV at 83 % SOC;
  temperature 22.3 -> 23.8 C; VBUS ADC ~4.9-5.0 V.  `usb_switch`/USB gadget
  stays disconnected (`usb_cable_connected: connected=0 type=4`).
- **PE2.0 fails (charger is not PE2.0).**  `pe20_detect_ta` sends the TA20
  current pattern 5 times targeting 8.5 V (`rt9471_send_ta20_current_pattern
  target = 8500000`, `pe_done` IRQ each time) but `VCDT`/`vchr` never leaves
  5.04-5.05 V: `pe20_set_ta_vchr: failed, vchr_org = 5043mV, vchr_after =
  5052mV, target_vchr = 8500mV`, `pe20_detect_ta: failed, ret = -5`.
- **PE+ fails (no ibus ADC on RT9471).**  `pe_increase_ta_vchr: get ibus
  fail`, `pe_detect_ta: failed, is_connect = 0`.  PE4/PD is not applicable
  (USB-A charger, `can't find PD adapter`, `pe40_ready:0 ... pps:0`).
- **PE5 never initialises (missing drivers).**  Boot log:
  `Found primary charger [rt9471_chg]`, `can't find primary divider charger`,
  `can't find secondary divider charger`; `pca_mtk_chg_probe get
  primary_divider_chg fail / secondary_divider_chg fail /
  primary_hv_divider_chg fail / primary_load_switch fail`;
  `pca_pps_ta: pca_pps_probe get tcpc dev fail`; then
  `[PCA]dv2_init_algo ++`, `[PCA]dv2_init_algo no pca_ta_pps`,
  `[PCA]dv2_init_algo no pca_ta_rfc`, `[PE50] Init algo fail`.
- **No HL7138 / RFC / TC30 activity at all.**  No `hl7138` line in dmesg
  (driver absent); stock DT has the HL7138 nodes on i2c8 (`slave@5d`,
  `master@6f`, `master@55`, `richtek,hl7138`, `primary_divider_chg` /
  `secondary_divider_chg`), the `pca_rfc_ta` node (`richtek,pca_rfc_ta`,
  `vta_step=20`, `ita_step=30`, `ita_gap_per_vstep=20`,
  `support_meas_cap`, `support_status`), and the DTBO adds `rfc_ta@1b`
  (`richtek,rfc_ta`) on i2c8.  Stock `boot.img` kernel contains `hl7138`,
  `pca_rfc_ta`, `rfc_ta`, `tc30`, `hvdcp20` and `tran_usb_switch`.

Interpretation (facts vs hypothesis):

- Fact: the charger enumerates as a 5 V DCP and ignores PE2.0; our kernel
  charges it at the stock 5 V limits (~10 W input, ~5.8 W into the battery at
  83 % SOC in CV).  This is "normal charging", not 33 W.
- Hypothesis: the 10 V/3.3 A (33 W) mode is TECNO's proprietary Flash Charge,
  which on this Transsion MT6768 platform is the Richtek PCA-RFC TA
  (`pca_rfc_ta` + `rfc_ta` I2C at 0x1b through the HL7138 bridge) driving
  PE5 direct charge through the dual HL7138 divider chargers
  (`mtk_pe50` has `vta_cap_max = 10.5 V`, `ita_level_dual` up to 4 A).
  TC30 (7.5 V) and HVDCP20 (9 V) are also in stock but target lower
  voltages and are absent from this tree.
- Missing in this tree for the 33 W path: `hl7138.c/h` (divider chargers),
  `pca_rfc_ta` (prop_chgalgo TA `pca_ta_rfc`), `rfc_ta` (I2C transport), and
  the `charger_class` DPDM/I2C-trans ops used by HL7138/RFC.  `mtk_pe50`,
  `pca_dv2_algo`, `pca_mtk_chg` and `pca_pps_ta` are already built.

Next: add the HL7138 divider-charger driver first (build 57) and verify the
chips probe on i2c8, then add `rfc_ta` + `pca_rfc_ta` for the PE5 direct
charge path (build 58) and re-test with the same collector.


### Build 57: HL7138 divider charger driver added (pending device test)

Build 57 (commit `79b85cf85`, CI run `53293756736`, artifact
`kg8-kernel-57`, sha256
`8e5b0de689f72bd27445ba3fcb2697a05068f9ebf85389588b9d80f1414ba270`)
adds the missing HL7138 dual divider-charger driver so the stock DT nodes on
i2c8 (`hl7138_slave@5d`, `hl7138_master@6f`, `hl7138_master@55`) can probe and
register `primary_divider_chg` / `secondary_divider_chg`.

Changes:

- `drivers/power/supply/mediatek/charger/hl7138.c` + `hl7138.h` (driver
  version `1.0.7_MTK`), ported from the X663 MT6768 4.19 tree to this 4.14
  tree: include path changed to `<mt-plat/charger_class.h>`, `pm_wakeup.h` /
  `wait.h` added, and the 4.14-missing `of_property_read_u8()` replaced with
  `of_property_read_u8_array()`.
- `drivers/misc/mediatek/include/mt-plat/charger_class.h`: added
  `ADC_CHANNEL_TSBUS`, `enum dpdm_ctrl_status`, and the `charger_ops` hooks
  used by HL7138 (`set_dp_dm`, `get_dp_dm`, `i2c_trans`, `is_vbushigerr`,
  `cp_rfc_detect`, `init_adc`, `soft_reset`, and the direct-charging
  ibatoc/vbatov/alarm hooks).
- `charger_class.c`: added `charger_dev_set_dp_dm()`,
  `charger_dev_get_dp_dm()`, `charger_dev_i2c_trans()`,
  `charger_dev_soft_reset()`, `charger_dev_cp_rfc_detect()`,
  `charger_dev_init_adc()` and `charger_dev_is_vbushigerr()`.
- Kconfig: added the missing `CHARGER_HL7138` symbol (the defconfig already
  had `CONFIG_CHARGER_HL7138=y`, but without a Kconfig entry it was silently
  dropped); Makefile builds `hl7138.o` when enabled.

CI log confirms `CC drivers/power/supply/mediatek/charger/hl7138.o` and a
successful link. Not yet device-tested: expected dmesg lines are
`hl7138_i2c_probe(1.0.7_MTK)`, `hl7138_check_devinfo rev(...) type(...)`,
`hl7138_parse_dt`, `hl7138_register_chgdev`, `hl7138_i2c_probe successfully`,
and `mtk_charger` should stop printing `can't find primary/secondary divider
charger`. The 33 W path still needs `rfc_ta` + `pca_rfc_ta` (next build 58).


### Build 58: RFC TA + PCA RFC TA + usb switch added (pending device test)

Build 58 (commit `d6f2f646b`, CI run `53294644818`, artifact
`kg8-kernel-58`, sha256
`8110a3c3fbb0ab2eefe5710d969bfbc92cbf8641d4d3d4e4a64598972b150abc`)
adds the remaining drivers for the 33 W Flash Charge path on top of build 57's
HL7138 divider chargers.

Changes:

- `rfc_ta.c` + `rfc_ta.h`: I2C driver for the DTBO `rfc_ta@1b`
  (`richtek,rfc_ta`) on i2c8.  Speaks the RFC command protocol
  (`0xa0` VERINFO/FWCODE/MFINFO/DATECODE/PWR_LMT/MAX_VI/MIN_VI/OUT_VI/
  STATUS/TEMP, `0xb0` OUT_CTRL, `0xb1` MODE, `0xb2` SET_VI, `0xb3` WDT) with
  CRC8 (poly `0x07`).  Before each I2C transfer it calls
  `charger_dev_i2c_trans(primary_divider_chg, true/false)` so the HL7138
  switches its GPP/DP-DM pins into I2C mode, and checks the `charger` psy
  ONLINE before talking.  Exposes read/write helpers to `pca_rfc_ta`.
- `pca_rfc_ta.c`: platform driver for the stock `pca_rfc_ta`
  (`richtek,pca_rfc_ta`) node.  Registers a `prop_chgalgo` TA named
  `pca_ta_rfc` (matching stock DT `mtk_pe50` `support_ta = "pca_ta_pps",
  "pca_ta_rfc"`).  Authentication requires `usb_switch` psy ONLINE, then
  reads MFINFO (sends 5.5 V/2.2 A if `ABCDIP33`), FWCODE, min/max voltage,
  max current, power limit and max power duration; implements
  `enable_charging`, `set_cap`, `get_measure_cap`, `get_temperature`,
  `get_status`, `is_cc`, `send_hardreset`, `enable_wdt`, `set_wdt` and
  `sync_vta`.  Probe defers until `rfc_ta` is ready.
- `tran_usb_switch.c`: platform driver for the stock `usb_switch` node
  (`tran,usb_switch`, `switch_built_in_ic`).  Detects the RFC adapter through
  HL7138 `set_dp_dm`/`get_dp_dm` (`DPDM_CTRL_0V/3.3V` pulse sequence) and
  exposes the `usb_switch` power_supply with ONLINE (RFC detected) and
  TECHNOLOGY.  Adapted to this tree's `charger` psy, which reports
  `POWER_SUPPLY_PROP_CHARGE_TYPE` (not `TYPE`) and has no TECHNOLOGY setter.
  On RFC detection it calls `mtk_charger_wakeup()` to wake the charger
  manager.
- `mtk_charger.c` / `mtk_charger_intf.h`: added and exported
  `mtk_charger_wakeup()`.
- Kconfig/Makefile: `TRAN_CHARGER_USB_SWITCH`, `RFC_TA` (the defconfig
  already had `CONFIG_RFC_TA=y`), and `pca_rfc_ta.o` under
  `CONFIG_RT_PROP_CHGALGO`.

CI log confirms `mtk_charger.o`, `tran_usb_switch.o`, `rfc_ta.o` and
`pca_rfc_ta.o` all compile and link.  Not yet device-tested.  Expected dmesg
on plugging the stock 33 W charger: `tran_usb_switch_probe`, `rfc_ta probed
successfully`, `pca_rfc_ta registered successfully`, `hl7138_set_dp_dm`
during RFC detection, `pca_rfc_authenticate_ta` / `RFC auth ok`, and the PE5
algo (`[PCA]dv2_init_algo`) selecting `pca_ta_rfc`.  Build 57
(`kg8-kernel-57`) is kept as the HL7138-only checkpoint if isolation is
needed.


### Build 58 device test: RFC TA authenticates, PE5 starts, but direct charging aborts

Build 58 logs (`kg8_charge_logs_20270102_182507.zip`) confirm the new stack
works up to PE5 start:

- `hl7138 8-0055` probes as `rev(0x01), type(standalone)` and registers
  `primary_divider_chg`; `8-005d` and `8-006f` are not populated and fail
  probe with `-121` (expected on this board, only one divider chip present).
- `rfc_ta 8-001b` probes, `pca_rfc_ta` registers `pca_ta_rfc`, and
  `pca_dv2_algo` finds `pca_ta_rfc` from the stock DT `support_ta` list.
- On plugging the stock 33 W charger: `usb_switch` goes online (RFC adapter
  detected via HL7138 DP/DM), `pca_rfc_authenticate_ta` succeeds
  (`RFC auth ok: fw=CNAB V=[4000..12000] Imax=3300 pdp=33W dur=1200s`),
  `enter PE5.0`, PE5 stops PE20/PE+, and `dv2_start_algo` runs.
- PE5 then aborted in `__dv2_algo_init_with_ta_cv` at
  `set swchg hz fail(-524)` (`-ENOTSUPP`): `rt9471` `charger_ops` had no
  `.enable_hz`.  `pca_mtk_chg_enable_charging()` also calls
  `charger_dev_enable()`, while `hl7138` only provided
  `.enable_direct_charging`, so the divider enable would have failed next.
- Boot log also showed an RCU warning from `hl7138_rfc_reset` called via
  `tran_usb_switch` notifier in atomic context (I2C sleep in
  `power_supply_changed_work`).
- Charging stayed at 5 V / ~1.2 A on RT9471 after PE5 aborted.

### Build 59: fix PE5 enable ops and defer usb switch I2C (pending device test)

Build 59 (commit `c7969b6db`, CI run `53297816407`, artifact
`kg8-kernel-59`, sha256
`a1e4a20b7672e16c5e15377a0c6daeb2ba66411ad4822310673fa887f0f5cc0c`)
makes the minimal fixes to let PE5 direct charging proceed:

- `hl7138.c`: added `.enable = hl7138_enable_chg` alongside
  `.enable_direct_charging`, so `prop_chgalgo_enable_charging()` on
  `primary_divider_chg` works.
- `rt9471.c`: added `rt9471_enable_hz_dev()` and `.enable_hz`, so
  `prop_chgalgo_enable_hz(pca_swchg, ...)` can put RT9471 in high-impedance
  mode while the divider charger runs.
- `tran_usb_switch.c`: the power_supply notifier now only schedules a
  workqueue; RFC DP/DM detection runs in process context, removing the
  atomic-context I2C warning.

Expected on plugging the stock 33 W charger: RFC auth ok, `enter PE5.0`,
`set swchg hz` no longer fails, `hl7138_enable_chg 1`, `en[dvchg] = 1`,
TA voltage ramps above 5 V, and battery current rises well above the 1.3 A
5 V limit.  Build 58 remains the fallback checkpoint if needed.


### Build 59 device test: PE5 direct charging ramps to 33 W path, then stops on VSYS query

Build 59 logs (`kg8_charge_logs_20270102_185331.zip`) show the full 33 W
direct-charge path finally working:

- RFC auth ok (`fw=CNAB V=[4000..12000] Imax=3300 pdp=33W`), `enter PE5.0`,
  `rt9471` enters HZ, `hl7138_enable_chg 1`, `en[master] = 1`.
- TA ramps to 9.83 V / 2.48 A set (1.85 A measured), VBUS 9.26 V, HL7138
  IBAT 3.92 A, VBAT 4.48 V — ~17 W into the battery from 75 % SOC.
- Then in `DV2_ALGO_CC_CV` the algorithm calls
  `prop_chgalgo_get_adc(pca_swchg, PCA_ADCCHAN_VSYS)`; RT9471 has no ADC,
  so it returns `-ENOTSUPP` → `get vsys fail(-524)` → `__dv2_stop` and PE5
  never restarts (`run once(1)`), leaving the phone at 5 V / ~1.2 A.
- The RCU warning from build 58 is gone (workqueue fix verified).
- PE5 also started ~15 s after plug because `dv2_is_algo_ready` ran before
  the usb_switch workqueue finished RFC detection, so PE20/PE+ ran and
  failed first.

### Build 60: VSYS fallback for RT9471 and faster PE5 entry (device-verified)

Build 60 (commit `4acff96bc`, CI run `53300749052`, artifact
`kg8-kernel-60`, sha256
`bb1275fc3c0805c9466baa45ceb3e17943a1028841ef4d2eaf17542dbfc9f4e1`)
fixes both issues:

- `pca_mtk_chg.c`: for `MTK_CHGTYP_SWCHG` + `ADC_CHANNEL_VSYS`, if the
  charger returns `-ENOTSUPP`, read `ADC_CHANNEL_VOUT` from
  `primary_divider_chg` (HL7138) or fall back to
  `battery_get_bat_voltage()` (converted to uV).  This keeps PE5 in CC/CV
  instead of stopping.
- `pca_rfc_ta.c`: `pca_rfc_authenticate_ta()` now polls `usb_switch` ONLINE
  for up to 250 ms so it catches the workqueue RFC detection on the first
  PE5 readiness check, skipping the PE20/PE+ 15 s attempt.

Expected: PE5 enters within ~1 s of plug and stays in CC/CV regulating VBAT
near 4.47 V, with battery current well above 1.3 A until taper.

### Build 60 device test: PE5 direct charging holds in CC/CV

Build 60 logs (`kg8_charge_logs_20270102_191824.zip`, kernel
`4.14.186-g911263112f80-dirty`, Jan 2 13:07 UTC) confirm the fix:

- PE5 entered right after plug (no 15 s PE20 detour) and stayed in
  `state = CC_CV` for the entire 178 s capture — no `get vsys fail`, no
  `__dv2_stop`, no re-run.
- Peak power at 73 % SOC: `vbus 9.28 V / ibus 2.05 A` at the TA, HL7138
  `vbat 4.48 V / ibat 4.11 A` -> ~18.4 W into the battery.
- Then the TA tapered as designed (CV region): `vta,ita` 9.66 V / 1.42 A set,
  9.56 V / 1.38 A measured, battery ~4.46 V / 2.9 A (~13 W) at 76 % SOC,
  thermal throttling stays `-1`.
- `battery/uevent` current 2.3-2.9 A, `capacity` 73 -> 75 in 170 s
  (~0.7 %/min), `temp` 29-31 C — the gauge tracks the real charge rate.

The stock TECNO charger is 5 V/3 A (15 W) or 10 V/3.3 A (33 W) over USB-A,
so the full 33 W only applies at low SOC; 18 W at 73 % SOC is the expected
CV taper, not a limit.  A low-SOC (<=30 %) capture is still needed to see the
full 10 V / 3.3 A peak.

### Stock kernel A/B check (stock boot.img, same charger/cable/script)

Stock vendor kernel (`4.14.186-g911263112f80-dirty`, `Tue Oct 10 19:23:26 CST 2023`,
`kg8_charge_logs_20270102_194100.zip`) was flashed and logged with the same
collector to compare against build 60:

| | Stock (74 -> 76 %) | Build 60 (73 -> 75 %) |
|---|---|---|
| `ita` (org) | 2250 mA (icp_lmt from `dv2_ffc_ibat`) | 2500 mA (`ita_level`) |
| `vta` set / meas | 9.75-9.81 V | 9.1-9.66 V |
| TA input at start | 9.23 V / 1.91 A (16.2 W) | 9.28 V / 2.05 A (18.4 W) |
| Battery peak | 4.47 V / 3.63 A (16.2 W) | 4.48 V / 4.11 A (18.4 W) |
| Battery @ ~74 % | 3.31 A (20 s), 2.88 A (50 s), 2.53 A (120 s) | 3.56 A (20 s), 2.79 A (50 s), 2.45 A (120 s) |
| Taper to 76 % | 1.27-1.33 A in, 2.44-2.46 A battery | 1.40 A in, 2.6-2.7 A battery |
| `CC_CV` state | 220 dumps, no stop | 419 dumps, no stop |
| Battery temp | 28.7-29.5 C | 29.0-30.9 C |

Conclusion: build 60 reproduces the stock charging curve — same PE5 entry, same
CC/CV taper shape, same ~11-18 W window at 73-76 % SOC, and slightly higher
current because it started 1 % lower.  The 2500 mA `ita_level` cap in the stock
DT is confirmed by the stock run itself (it requests 2250-2500 mA, never 3.3 A).

Two cosmetic differences, no effect in screen-off charging:

- Stock's `dv2` driver has Transsion extensions (`icp_lmt` from `dv2_ffc_ibat`,
  `tran_game_mode`, `lcd_on`/`fb_on`, `tpcb`) that lower `ita` when the screen
  is on / game mode; the ported driver lacks them, so it does not derate in
  those cases (same or slightly faster, slightly warmer).
- Stock runs VBUS ~0.3-0.5 V higher for the same battery voltage; measured
  power is equal.

### USB (PC / hub) charging: 0.45 W <-> 1.8 W sawtooth on build 60

Two captures on the same PC -> USB hub -> cable path
(`kg8_charge_logs_20270102_200829.zip` build 60,
`kg8_charge_logs_20270102_201655.zip` stock vendor kernel) show:

- Both kernels classify the port as `charger type = 2, Charging USB Host`
  (SDP), VBUS at the phone ~4.43 V while drawing ~0.6 A — the hub/cable sags
  ~0.5 V, so the port sits right on the 4.4 V MIVR threshold.
- Stock: `setting:1500 1500 type:2 ... aicl:-1` — input limit is
  `charging_host_charger_current` (1500 mA from DT), AICL is never run and
  PE+/PE+20 are not probed on this port.  Battery ~0.6 A / 2.5 W, steady.
- Build 60: `swchg_select_charging_current_limit()` ran AICL
  (`rt9471_run_aicc`) every 10 s.  With MIVR active the sweep sets AICR to
  50 mA (0.45 W), measures the port at 550-600 mA (1.8 W), and because the
  result sits on the MIVR edge the next cycle sweeps again -> the sawtooth.
  PE+/PE+20 probing also ran on plug (50 mA then 1500 mA AICR), adding dips
  and MIVR trips.
- Root cause is framework behaviour, not the RT9471 driver: the MTK
  `mtk_switch_charging.c` runs AICL/PE checks for USB data ports, the
  Transsion stock framework does not.

### Build 61: USB data ports skip AICL and PE checks

Build 61 (commit `0629dde84`) changes `mtk_switch_charging.c`:

- `swchg_select_charging_current_limit()`: for `STANDARD_HOST` /
  `CHARGING_HOST` set `input_current_limit_by_aicl = -1` and do not call
  `charger_dev_run_aicl()`; the limit comes from
  `charging_host_charger_current` (1500 mA) and MIVR/DPM regulates the port,
  as on stock.
- `mtk_switch_charging_run()`: do not run `mtk_pe20_check_charger()` /
  `mtk_pe_check_charger()` for those port types (removes the plug-time
  50 mA / 1500 mA AICR swings).

Expected: stable ~0.6 A / ~2.5 W on the PC hub port, no periodic dip.

### Build 61 device test: USB charging matches stock

Build 61 log (`kg8_charge_logs_20270102_204812.zip`, kernel `Sat Jan 2 14:37:29 UTC 2027`)
on the same PC -> hub -> cable:

| | Stock | Build 60 | Build 61 |
|---|---|---|---|
| `setting` line | `1500 1500 type:2 aicl:-1` | `550/600 ... aicl:550` | `1500 1500 type:2 aicl:-1` |
| AICR | 1500 mA | 550-600 mA | 1500 mA |
| AICC sweeps | 0 | 3 (50 mA each) | 0 |
| VBUS at phone | 4.428 V | 4.53-4.64 V | 4.428 V |
| Battery current (gauge) | 0.28-0.65 A | 0.39-0.56 A | 0.19-0.59 A |
| MIVR irqs | 1 | 150 | 96 (one 10 s burst when USB was configured) |

The framework parameters and the regulator behaviour are now identical to stock.
The remaining wobble in `current_now` is the fuel gauge's own noise — the stock
capture shows the same (0.65 -> 0.01 -> 0.44 -> 0.08 A).  Build 61 still has one
short MIVR interrupt burst (~10 s, 96 irqs) right after the USB device is
configured; charging continues at VBUS 4.428 V and the current matches stock,
so it is cosmetic (irq/log churn only).

