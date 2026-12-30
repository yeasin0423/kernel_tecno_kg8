# KG8 porting notes

Everything device-specific lives here; the rest of the tree is upstream 4.14.186
MT6768 code from the Realme C25 OSS release.

## Source of truth: stock firmware

| File | sha256 | Notes |
|---|---|---|
| `prebuilt/boot.img` | `c3712fe15ba24e040f229c94661523515feaef58c7e2a4e390646cf687d81ca2` | stock boot v2, board `CY-KG8-H698-C` |
| stock `lk.img` | `c64432f81302344d98f8ad3542490011a7793da8af6fe6eedf21e24c119ec1f7` | v1 container, 32-bit Thumb-2 |
| `dtbo.img` | `f1f629b3dcf62ad70967d342f7713afa95b6f14ae8393908c08759720b130842` | single overlay, 90 KB |
| `vbmeta.img` | `ce2ba6896e602efabcf4d02019083dc62eaa6ce14e80b17a2d2b638afc5f4ac2` | flags 0, chains system/vendor + boot hash |

Partition map (from `/dev/block/by-name`): `boot_a p28`, `dtbo_a p30`,
`lk_a p26`, `vendor_boot_a p29`, `vbmeta_a p7`, `tee_a p31`, `super p45`.

## Boot chain facts that matter

- `dtbo.img` is a DTBO table with one FDT; it carries panel/touch/charger/keymap
  overlays. **Keymap confirmed**: `kpd-hw-factory-key = 1` (Volume Down),
  `kpd-hw-recovery-key = 0` (Volume Up) — matches the `lk` fastboot patch.
- `vbmeta.img` flags = 0 (verity + verification enabled) and chains
  `vbmeta_system`, `vbmeta_vendor`, plus a hash descriptor for `boot`. Flashing
  a modified `boot.img` only works because the bootloader is unlocked.
- Stock `boot.img` v2 header: `kernel_addr=0x40080000`, `ramdisk_addr=0x47c80000`,
  `tags_addr=0x4bc80000`, `page_size=2048`, kernel payload is gzip, the `dtb`
  section is 125710 bytes and is actually a DTBO blob (starts `d7b7ab1e`).
  `repack_boot.py` keeps dtb and cmdline untouched and patches the ramdisk
  `default.prop` (`ro.adb.secure=0`, `ro.debuggable=1`) so recovery always
  exposes an unauthenticated root adb shell.

## Defconfig decisions (`arch/arm64/configs/kg8_defconfig`)

Derived from the stock config (IKCONFIG, 4279 options) with these changes:

| Change | Why |
|---|---|
| `CONFIG_LOCALVERSION="-yeasin0423"` | identifies our builds (stock reports `4.14.186-g911263112f80-dirty`). Only 3 `=m` options exist in the config and no vendor `.ko` modules ship on the device, so matching stock vermagic is not needed |
| `# CONFIG_LOCALVERSION_AUTO is not set` | otherwise git SHA is appended to the version |
| `CONFIG_CUSTOM_KERNEL_LCM="nt36672c_fhdp_dsi_vdo_hx_sharp_kg8 nt36672c_fhdp_dsi_vdo_tm_tm_kg8"` | the two KG8 panels, reconstructed from the stock kernel image (see below) |
| `CONFIG_CUSTOM_KERNEL_IMGSENSOR=""` | none of the KG8 sensor drivers are in this tree yet |
| `CONFIG_CUSTOM_KERNEL_CAM_CAL_DRV=""` | camera calibration EEPROM drivers missing |
| appended DTB disabled | KG8 DTB/DTBO comes from `dtbo`/boot header, not appended to the kernel |

Symbols that only exist in Transsion's tree (`CONFIG_TRAN_*`,
`TOUCHSCREEN_MTK_NT36xxx_NOFLASH_COMMON`, `CHARGER_RT9470D`, `CHARGER_HL7138`,
`TRAN_FP_*`, `MTK_FLASHLIGHT_*`, `F2FS_TRAN_GC`, ...) are dropped by
`olddefconfig` — their code has to be ported before they can be enabled.

## Tree patches (Oplus code disabled for KG8)

This tree comes from the Realme C25 (ColorOS) OSS release, so a few MTK core
files contain unconditional calls into Oplus-only drivers. Those drivers are
not built for KG8, so the call sites were made neutral:

| File | Change |
|---|---|
| `drivers/misc/kg8_compat.c` (new) | Stub implementations of the Oplus functions the MTK core still calls: `is_project()`, `get_project()`, `phx_is_system_boot_completed()`, `register_device_proc()`, `test_task_ux()`, `oplus_chg_*()`, `prj_*()`, ... |
| `drivers/misc/Makefile` | Builds `kg8_compat.o` |
| `kernel/Makefile` | `sched_assist/` not built |
| `drivers/misc/mediatek/sensors-1.0/Makefile` | `oplus_sensor_devinfo/` and `oplus_virtual_sensor/` not built |
| `mm/Makefile` | `process_mm_reclaim.o` not built |
| `kernel/sched/tune.c`, `drivers/misc/mediatek/sched/sched_ctl.c` | `CONFIG_MTK_SCHED_BOOST` hooks now also require `OPLUS_FEATURE_SCHED_ASSIST` |
| `drivers/power/supply/mediatek/battery/mtk_battery_internal.h` | no longer force-defines `OPLUS_FEATURE_CHG_BASIC` |
| `drivers/power/supply/mediatek/battery/mtk_battery_core.c` | `fg_read_dts_val()` exported unconditionally (thermal code calls it) |
| `drivers/misc/mediatek/include/.../mtk_battery_table.h` | `g_FG_PSEUDO100` defined unconditionally |
| `drivers/power/supply/mediatek/charger/mtk_chg_type_det.c` | `bypass_chgdet` moved out of the Oplus `#ifdef` |
| `mm/slub.c` | `setup_page_debug()` stub added for the `!CONFIG_SLUB_DEBUG` path |
| `drivers/media/platform/mtk-vcu/Makefile` | `mtk_vcodec_mem.o` linked once (was both inside `mtk-vcu.o` and standalone; lld rejects the duplicate) |
| `fs/f2fs/super.c` | accepts `tran_gc` as a no-op mount option (KG8's stock `fstab.mt6768` mounts `/data` with `...,tran_gc`) |

## Build

```bash
# local
CLANG_DIR=/opt/clang-r383902 bash kg8/build.sh          # -> out/arch/arm64/boot/Image.gz
python3 kg8/repack_boot.py --stock kg8/prebuilt/boot.img \
    --kernel out/arch/arm64/boot/Image.gz --out out/boot-kg8.img
```

`kg8/build.sh` passes `CC=clang LD=ld.lld ...` on the make command line
(4.14 kbuild overrides exported `CC` with `$(CROSS_COMPILE)gcc` otherwise) and
uses Android clang r383902, the compiler the stock kernel was built with.

GitHub Actions (`.github/workflows/build.yml`) runs the same steps on push to
`main` or on manual dispatch, downloads clang r383902 (cached), and uploads
`boot-kg8.img`, `Image.gz`, `.config`, `System.map` and `SHA256SUMS` as the
`kg8-kernel-<run>` artifact.

`kg8/build.sh` exports `LOCALVERSION=""` so `scripts/setlocalversion` does not
append `+` to the release string; the kernel reports the exact stock version
`4.14.186-g911263112f80-dirty`, built with the stock clang r383902 / LLD 11.0.1.

## Flashing

Boot the phone into fastboot (Power + Volume Down with the patched `lk`) and:

```bash
fastboot flash boot out/boot-kg8.img
fastboot reboot
```

Keep the stock `boot.img` around; restore with
`fastboot flash boot kg8/prebuilt/boot.img` if the kernel does not boot.

## Vendor modules

`/vendor/lib/modules` contains prebuilt modules: `wlan_drv_gen4m.ko`,
`wmt_drv.ko`, `wmt_chrdev_wifi.ko`, `bt_drv.ko`, `fmradio_drv.ko`,
`gps_drv.ko`, `met.ko`, `fpsgo.ko`, `udc_lib.ko`, `kheaders.ko`.
They are built against the stock kernel with `MODVERSIONS=y`, so symbol CRCs
must match to load. Expect them to fail with "disagrees about version of
symbol" until the config/compiler match is close; Wi-Fi/BT/GPS will not work in
the first builds. The kernel itself is monolithic (only 4 `=m` options in stock).

## KG8 panel drivers (reconstructed from the stock kernel)

The stock `boot.img` kernel is not stripped: `stock_vmlinux.elf` has 55k
symbols, including the two KG8 panel drivers. Everything device specific was
read out of it instead of guessed:

| Item | hx_sharp_kg8 | tm_tm_kg8 |
|---|---|---|
| DSI mode | `SYNC_PULSE_VDO_MODE` | `BURST_VDO_MODE` |
| Resolution | 1080x2460 | 1080x2460 |
| vsa / vbp / vfp | 10 / 10 / 54 | 4 / 32 / 32 |
| hsa / hbp / hfp | 12 / 51 / 21 | 4 / 20 / 25 |
| PLL_CLOCK | 569 MHz | 552 MHz |
| HS_TRAIL | 0x00 | 0x0F |
| ESD check | disabled | enabled (0x0A == 0x9C) |
| Init table | 222 entries | 385 entries |
| Suspend | 0x3A=0x04, 0x10, 120 ms | 0x28, 0x10, 120 ms |

How it was recovered (all from `stock_vmlinux.elf`):

- `lcm_init()` of each panel walks a fixed-stride command table
  (`{u32 cmd; u8 count; u8 para[]}`, stride 0x80 for hx_sharp, 0x48 for
  tm_tm, 0xFFFC = delay, 0xFFFD = end) — the tables were dumped verbatim and
  emitted as `struct LCM_setting_table`.
- `lcm_get_params()` writes the DSI timings / PLL clock / physical size
  (69 x 157 mm) directly into `struct LCM_PARAMS`; the stores were decoded
  against the field offsets of this tree's `LCM_PARAMS`.
- `lcm_init_power()` enables the LCD bias pins (ENP -> ENN) and programs the
  OCP2130 bias IC on I2C 0x3e (`0x00=0x12, 0x01=0x12, 0x03=0x33, 0xFF=0x80`)
  through `_lcm_i2c_client`; `lcm_suspend_power()` turns ENN/ENP off.
- `lcm_init()`/`lcm_resume()` do the reset pulse through the DT pinctrl
  states (high 5 ms, low 5 ms, high 15 ms) and then push the init table;
  `lcm_compare_id()` returns 1 on both panels (no ID check in stock).

Drivers live in `drivers/misc/mediatek/lcm/nt36672c_fhdp_dsi_vdo_{hx_sharp,tm_tm}_kg8/`.

## Roadmap

1. **Boot test** — flash `out/boot-kg8.img`, capture `dmesg` via adb/UART.
2. **Display** — [x] both KG8 panel drivers reconstructed from the stock
   kernel image and wired into `CONFIG_CUSTOM_KERNEL_LCM`.
3. **Touch** — Novatek NT36xxx no-flash (SPI) + Synaptics TCM. The DTBO
   (`fragment@17`) binds `novatek,NVT-ts-spi` with `novatek,swrst-n8-addr`,
   `novatek,spi-rd-fast-addr`, `novatek,mp-support-dt`; the base DTB has a
   `mediatek,touch` node and the DTBO overlays `tpd-resolution`,
   `tpd-max-touch-num` and the `state_eint_*`/`state_rst_*` pinctrl states, so
   the stock driver is the MTK-tpd integrated Novatek no-flash driver
   (`TOUCHSCREEN_MTK_NT36xxx_NOFLASH_COMMON`, symbols `nvt_*` plus
   `CTP_SPI_READ/WRITE`). This tree only has the standalone
   `drivers/input/touchscreen/NT36672C` driver (same Novatek core, but it
   wants `novatek,reset-gpio` / `novatek,irq-gpio` which the KG8 DTBO does not
   provide) and the I2C-only MTK `NT36xxx` driver. Next step is either a
   mtk_tpd glue around the Novatek no-flash core or teaching the standalone
   driver to take its reset/irq from the mtk_tpd pinctrl states.
4. **Charging** — RT9470D (adapt `rt9471.c`) and HL7138.
5. **Fingerprint** — `tran_fp` (silead / sunwave) glue + SPI.
6. **Cameras** — s5kgm1st, gc08a3, ov8856ff, gc02m1b, ov02b1b, gc6153.
7. **Transsion bits** — `TRAN_*` configs, `F2FS_TRAN_GC`, `tran_gc` mount flag
   (either port the f2fs hook or strip the flag from the ramdisk fstab).
8. **Vendor modules** — align vermagic/symbol CRCs or build in-tree equivalents.

## Other Transsion (Tecno / Infinix / itel) sources checked

There is no published kernel source for KG8 / H698, and no sibling Transsion
MT6768 Android 11 tree either:

- Infinix open-source site (`opensource.dev.infinixmobility.com`) only serves
  Android 15 kernels (MT6769 / MT6878 / MT6897); nothing from the Android 11
  MT6768 generation.
- `modking0091-netizen/android_kernel_infinix_x6812` (Infinix Hot 12, X6812)
  is itself a community port of the same Realme C25 OSS tree used as the base
  here (identical `drivers/misc/mediatek/lcm` layout, `MT6382_BDG=y`,
  `nt36672c_fhdp_dsi_vdo_60hz_wo_dsc_shenchao`) — no Transsion code.
- `Zy0x/android_kernel_infinix_mt6781_4.14` (Infinix X698) is an MT6785
  Oplus/MTK tree (Oplus touchscreen stack, `nt36672c_*_shenchao` panels) —
  useful as a Novatek driver reference only.
- KG8's own kernel config is the only Transsion artefact available, and the
  stock `vmlinux` still carries full symbols, which is why the panel drivers
  above were reconstructed from it rather than ported from a sibling.

## Bootloop #1: sspm v1 required `sspm_mem_key` (fixed)

The first CI kernel bootlooped before adb came up. Captured from the phone's
pstore (`/sys/fs/pstore/console-ramoops`, written by MTK ram_console into the
`mediatek,pstore` region) after booting stock again:

```
[SSPM] cannot find property
[SSPM] Reserved Memory Failed
sspm: probe of 10440000.sspm failed with error -1
...
Unable to handle kernel NULL pointer dereference at virtual address 00000000
PC : upower_get_tbl_ref+0x60/0xe4
Call trace: do_one_initcall -> upower_get_tbl_ref -> panic -> reboot loop
```

Root cause: this tree's old sspm v1 driver (`sspm_reservedmem.c`) bails out of
`sspm_reserve_memory_init()` with `-EINVAL` when the DT node has no
`sspm_mem_key` property, even though the value is never used and the reserved
memory itself is found through the `mediatek,reserve-memory-sspm_share`
reserved-memory node. KG8's stock DTB (newer sspm driver) dropped that
property, so the probe failed, `sspm_reserve_mblock[UPD_MEM_ID].start_virt`
stayed 0, and `subsys_initcall(upower_get_tbl_ref)` memset 0x1800 bytes at
address 0.

Fix: treat `sspm_mem_key` as optional, and make `upower_get_tbl_ref()` skip the
clear/IPI when the reserved memory virt address is 0 instead of faulting.

## Bootloop #2: sspm v1 `sspm_mem_tbl` unsigned bug (fixed)

Second CI kernel bootlooped again, but the panic moved: the earlier
`upower_get_tbl_ref` NULL deref was gone (that guard worked). The new log
shows sspm probe still failing, now for a different reason:

```
SSPM is ready to service IPI
[SSPM] sspm_mem_key not in DT, using reserved memory node
Cannot get memory index(0)
[SSPM] Reserved Memory Failed
sspm: probe of 10440000.sspm failed with error -1
...
Unable to handle kernel paging request at ffffff80088a5004
pc : sspm_mbox_send+0x98/0x1a4
Call trace: sspm_ipi_send_sync -> mt_fh_hal_default_conf ->
            mt_freqhopping_drv_init -> do_one_initcall
```

Root cause: `sspm_mem_num` is `unsigned int`, but
`of_property_count_u32_elems()` returns `-EINVAL` when the property is
missing, so `-22 / 2 = -11` became `0xFFFFFFF5`, the `<= 0` guard never
fired and the loop immediately failed with "Cannot get memory index(0)".
KG8's DTB has no `sspm_mem_tbl` at all (stock sspm v2 only uses the built-in
layout), and no `sspm_share_buffer_supported` either.

Because probe failed after `sspm_ipi_init()`, devm tore down the mbox
ioremap while `sspmmbox[]` still held the stale pointers; the later
freqhopping initcall sent an IPI and read the unmapped mbox control
register (`pte=0`) -> oops -> panic -> bootloop.

Fix: use a signed `int` for the property count and treat a missing
`sspm_mem_tbl` as "use built-in layout".

## Bootloop #3: LK videolfb tag layout + panel driver names (fixed)

Third boot got much further: sspm probes cleanly, and the screen even shows a
green line at the top edge. The kernel then stops logging at 2.46 s with no
panic (watchdog reset). The display errors explain most of it:

```
[DISP][disp_lcm_probe #1210]ERROR:FATAL ERROR: can't found lcm driver: in linux kernel driver
[DISP][disp_lcm_probe #1220]ERROR:FATAL ERROR!!!No LCM Driver defined
[M4U] error: larb=0,module=DISP_OVL0,va=0x0,size=6017 ... m4u_alloc_mva returns fail: -22
```

Two bugs, both found by comparing with the stock kernel:

1. **`struct tag_video_lfb` is 4 bytes short.**  The stock kernel reads
   `lcmname` at offset 0x18 and `fps` at 0x10; this tree's struct has no
   "lcm status" field, so it reads `lcmname` at 0x14 (the low byte of `vram`,
   which is 0x00) and `vram` at 0x10 (fps = 6000). Result: the panel name
   comes out empty ("can't found lcm driver:") and the framebuffer size is
   6000 bytes instead of 0x17e8000, which is why `m4u_alloc_mva` fails with
   `size=6017`.
   Fixed by adding the missing `u32 islcm_inited` field and taking
   `is_lcm_inited` from the tag like stock does.

2. **Panel `.name` must match LK's videolfb-lcmname.**  LK (and the stock
   kernel's LCM_DRIVER structs) use the plain names
   `nt36672c_fhdp_dsi_vdo_hx_sharp_kg8` / `..._tm_tm_kg8`; the generated
   drivers used the `..._lcm_drv` suffix, so `disp_lcm_probe` would not match
   even with a correct name from the tag. Renamed.

Also, to catch the silent hang (no panic output, log just stops after the
`_mt_cpufreq_pdrv_init` late initcall) the next build traces initcalls:

- `init/main.c`: `initcall_debug` messages are printed at KERN_INFO.
- `repack_boot.py`: `initcall_debug` is appended to the boot cmdline.
- `upower_v2`: `upower_wait_for_eem_volt_done()` was an unbounded
  `while (1)` loop; it now times out after 500 ms, logs an error and falls
  back to the default table (so a missing EEM result can no longer freeze
  a late_initcall).

Remove `initcall_debug` from `repack_boot.py` once the phone boots.

## Bootloop #4: `CSRAM_BASE` was wrong (c25 donor value), SSPM never saw the PVT table (fixed)

The sixth log (with `KG8IPI` checkpoints inside `sspm_ipi_send_sync()`) shows the
hang is the SSPM CPU_DVFS IPI not being acked:

```
KG8CPUF: probe sspm_ipi_inited=1
KG8CPUF: spm2 cmd=1                      <- IPI_DVFS_INIT, acked after 37 polls
KG8IPI: polling end ret=0 retries=1999963 ack=0
...
KG8CPUF: init set_cluster_on_off cpu=0
KG8CPUF: spm2 cmd=2                      <- IPI_SET_CLUSTER_ON_OFF
KG8IPI: mbox_send ret=0 mbox=0 slot=3
KG8IPI: polling start                    <- never acked
<reset>
```

The payload, mailbox slot, pin table and call arguments were all checked against
the stock kernel (`dvfs_to_spm2_command`, `cpuhvfs_set_cluster_on_off`,
`send_pintable[1]` are byte-identical), so the firmware was simply refusing to
answer.  Reason: the PVT table it reads was written to the wrong address.

`mtk_cpufreq_platform.h` still carried the donor (c25) value
`CSRAM_BASE 0x00110C00`, while the KG8 device tree in the boot image describes
`dvfsp@00110800` (`reg = <0x110800 0x1400>`), and stock vmlinux proves the
firmware's table address: `cpuhvfs_pvt_tbl_create()` does
`ioremap(0x110810, 0x240)` (i.e. `CSRAM_BASE + OFFS_TBL_S` with
`CSRAM_BASE = 0x110800`).  With `0x110C00` the kernel wrote the table to
`0x110C10`, the firmware read zeros at `0x110810`, and stopped acking
`IPI_SET_CLUSTER_ON_OFF` (cmd=2).

Fix: `CSRAM_BASE = 0x00110800` in the mt6768 cpufreq platform header (and the
same address in the tree's `mt6768.dts` dvfsp node for consistency; the boot
image uses the stock DTB, so the DTS change is only hygiene).  Verified in the
rebuilt object: `ioremap(0x110810, 0x240)`, same as stock.

Also confirmed along the way: the `USE_SSPM_VER_V1` hypothesis from bootloop #3
was wrong (`src/Makefile` -> `mach/mt6768/Makefile` adds `-DUSE_SSPM_VER_V1`),
and the `ipi_cpu_dvfs_rtask` thread does block in `sspm_ipi_recv_wait()`.

Note for later: `sspm_ipi_send_sync()` polls up to 2,000,000 times (~3 s) with
IRQs disabled before it gives up, which is longer than the bootloader's
watchdog, so any missing SSPM ack still shows up as a silent reset rather than
a timeout print.

## Bootloop #5: GM3 gauge ABI mismatch -> `capacity = -1` -> SystemUI crash loop (fixed with OCV fallback)

After #4 the kernel boots all the way through the boot animation, then SystemUI
restarts in a loop and the bootloader eventually parks the phone in recovery
("Cannot load Android system", repeated failed-boot counter in `misc`; the
device is fine, `Try again` / `fastboot erase misc` clears it).

The logcat of the failing boot shows the real crash:

```
FATAL EXCEPTION: main
Process: com.android.systemui, PID: 6627
java.lang.IllegalArgumentException: cannot make glyph from char (-)
    at ...BatteryViewModel$Companion.glyphRepresentation
```

and `/sys/class/power_supply/battery/capacity` reads `-1`, so SystemUI formats
the battery percentage as `-1` and the status-bar glyph parser dies on the `-`.

Why `-1`: the vendor `fuelgauged` daemon (from the KG8 Android 11 vendor
partition) refuses to talk to this tree's GM3 gauge driver, which comes from the
newer Realme C25 OSS release:

```
[fr] data len:764 custom data length = 0
fg_daemon_get_data type:0, tsize:14820 size:2048 ...
size is different 39020 14820
MTK_FG: GM3[fgauge_version_check]FG Version not match =>
    cmds:88 87 table:764 664 kcmds:16 14 get:12 10,set:1016 1016
```

i.e. kernel `FG_DAEMON_CMD_FROM_USER_NUMBER` = 88 vs daemon 87,
`sizeof(fg_cust_data)` = 764 vs 664, `FG_KERNEL_CMD_FROM_USER_NUMBER` = 16 vs
14, `FG_GET_MAX` = 12 vs 10, and the battery table blob is 39020 vs 14820 bytes.
The daemon bails, never sends `FG_DAEMON_CMD_SET_KERNEL_UISOC`, `gm.ui_soc`
stays `-1` (its init value) and `battery_main.BAT_CAPACITY` keeps its `-1`
default, so healthd reports `battery l=-1`.

Matching the old ABI properly needs the KG8-era gauge headers (not available),
so `mtk_battery.c` now has a bring-up fallback: when `gm.ui_soc < 0` and no
fixed UI SOC is set, `kg8_apply_fallback_soc()` estimates SOC from the battery
voltage (IR-compensated with the measured current, piecewise-linear OCV curve)
and writes it to `gm.ui_soc`, `gm.soc` and `battery_main.BAT_CAPACITY`.  It is
called from `battery_get_property(CAPACITY)` and `battery_update()`.

Known limitation: capacity is a voltage estimate, so the percentage moves in
coarse steps and charging termination/full detection sees that estimate until
the gauge ABI is matched.

Recovery adb is also unlocked now: `repack_boot.py` patches the ramdisk
`default.prop` (`ro.adb.secure=0`, `ro.debuggable=1`), so the recovery prompt
gives an unauthenticated root adb shell even when the keys are dead.

## Bring-up #6: dead touchscreen and volume keys (Novatek SPI + keypad matrix)

Once the kernel reached Android the touchscreen and the volume keys were dead
on the KG8.  Two separate causes, both from the DTB the stock bootloader
passes:

* **Keypad** (`7fe646651`): `kpd.c` is the OPPO/Realme variant and requires
  `keypad,volume-up` / `keypad,volume-down` GPIOs plus `VOLUME_UP-eint` /
  `VOLUME_DOWN-eint` nodes and `volume_up_as_int` pinctrl states.  The KG8 DTB
  has none of them; its volume keys are plain keypad-matrix keys
  (`mediatek,kpd-hw-init-map = [115, 114, ...]`, i.e. hw key 0 ->
  `KEY_VOLUMEUP`, 1 -> `KEY_VOLUMEDOWN`).  Probe returned `-1` and the whole
  `mtk-kpd` input device disappeared.  The OPPO EINT path is now only taken
  when the DTB actually describes it.

* **Touch**: the live DT shows the panel on SPI2:

  ```
  spi2@11012000/touch@0:
    compatible = "novatek,NVT-ts-spi"
    reg = <0>
    spi-max-frequency = <8000000>
    novatek,swrst-n8-addr = <0x3f0fe>
    novatek,spi-rd-fast-addr = <0x3f310>
    novatek,mp-support-dt
    novatek-mp-criteria-6248@0 / -625e@0
  ```

  and `mtk_tpd` printed `no touch driver is loaded!!` because every Novatek
  driver in the defconfig was disabled.  `drivers/input/touchscreen/NT36672C`
  (the in-tree Novatek SPI driver, `compatible = "novatek,NVT-ts-spi"`) is now
  wired into Kconfig/Makefile and enabled
  (`CONFIG_TOUCHSCREEN_NOVATEK_NT36672C=y`).

  KG8 DTB differences handled in the driver:
  * no `novatek,irq-gpio` property: the EINT pin is described by the
    `mediatek,touch` node's `state_eint_as_int` pinctrl state
    (`pinmux = <0x100>` -> GPIO 1).  The driver falls back to GPIO 1.
  * reset is GPIO 0 (`state_rst_output0/1`, `pinmux = <0x0>`); the driver
    pulses it through those pinctrl states and muxes EINT as an input.
  * no `gt9896s_spi_mode` pinctrl state on the SPI controller: pinctrl is now
    optional instead of fatal.
  * chip trim check is non-fatal (falls back to the NT36672A map) so the raw
    id bytes are logged even on a mismatch.
  * interrupt trigger is `IRQ_TYPE_EDGE_FALLING` (DT: `<1 2 1 0>`), default
    resolution 1080x2460 and real values are read with `nvt_get_fw_info()`.
  * the boot firmware-update worker is disabled: the driver has no KG8
    firmware image, and `request_firmware()` would hold `ts->lock` while
    waiting for the uevent timeout, freezing touch for up to a minute.

## Bring-up #7: bootloop in nvt_ts_probe (missing of_platform.h)

The touchscreen commit crashed the bootloader-to-kernel handoff: the phone
showed the OEM logo for ~3 s and reset.  Ramoops showed the panic in
`nvt_ts_probe`:

```
Unable to handle kernel paging request at virtual address 79eaea58
pc : pinctrl_dt_to_map+0x30/0x30c
lr : create_pinctrl+0x70/0x458
...
 nvt_ts_probe+0x4b0/0xf64
```

`kg8_tp_pinctrl_reset_and_eint()` calls `of_find_device_by_node()`, but
`nt36xxx.c` never included `<linux/of_platform.h>`.  With `KCFLAGS=-w` the
implicit `int of_find_device_by_node()` declaration was silent, so clang
truncated the returned `struct platform_device *` to 32 bits (`cbz w0` /
`sxtw x8, w0`) before passing `&pdev->dev` to `devm_pinctrl_get()`.  The low
32 bits of the device pointer (0x79eae810) then faulted when
`pinctrl_dt_to_map()` read `dev->of_node`.

`nt36xxx.c` now includes `<linux/of_platform.h>` and
`<linux/pinctrl/consumer.h>`; the generated code is `cbz x0` /
`add x0, x0, #0x10`.  The object file was also compiled with
`-Werror=implicit-function-declaration` to make sure no other call in the
driver relies on an implicit prototype.

## Bring-up #8: touch probe aborted with -EPROBE_DEFER (gpio base offset)

After the bootloop fix the phone booted and the keys worked, but touch was
still dead.  `dmesg` could not be used for diagnosis: a userspace `receiver`
process floods the kernel ring buffer through the VCU driver (~2 MB/s), so
every boot message is rotated out before `adb` is up.  `/proc/interrupts`
showed no touch EINT line and `spi2` had only a handful of IRQs, meaning
probe ran, talked to the chip and then failed before/at the IRQ request.

The remaining `nvt_gpio_config` error was `-517` on `gpio_request_one(1)`.
The MT6768 pinctrl registers its gpiochip with `chip->base = -1`, so gpiolib
assigns a dynamic base (`ARCH_NR_GPIOS - npins` = 326) instead of 0.  The
driver used the raw pin number from the `mediatek,touch` pinctrl state
(`pinmux = <0x100>` -> pin 1), which resolved to another gpiochip (the PMIC
one at base 0); `gpiochip_generic_request` then failed with `-EPROBE_DEFER`
and `gpio_to_irq(1)` returned an invalid IRQ, aborting the probe right after
`input_register_device()`.

Changes:
* `kg8_pinctrl_gpio_base()` looks up the `mediatek,mt6768-pinctrl` gpiochip
  with `gpiochip_find()` and offsets the KG8 EINT pin by its base.
* `/proc/kg8_touch` (0444) exposes a small in-memory log of the probe
  milestones: pinctrl state selection, raw chip-id bytes from
  `nvt_ts_check_chip_ver_trim()`, fw info, `gpio_to_irq()` and
  `request_threaded_irq()` results.  It survives the dmesg flood, so
  `adb shell "su -c 'cat /proc/kg8_touch'"` is enough to debug the next
  boot.

## Bring-up #9: touch dead because the no-flash firmware was never loaded

`/proc/kg8_touch` from the bring-up #8 image showed:

```
nvt_ts_probe start
irq_gpio=326 (pinctrl gpio base 325 + pin 1)
pinctrl state state_rst_output0 selected (ret 0)
pinctrl state state_rst_output1 selected (ret 0)
pinctrl state state_eint_as_int selected (ret 0)
chip id try 1: 0C 00 00 72 66 03
chip trim: matched
nvt_get_fw_info failed
gpio_to_irq(326) = 27
request_threaded_irq(27) ok
nvt_ts_probe done
```

SPI works (the chip id `0C .. 72 66 03` matches the NT36675 entry of the
trim table) and the IRQ request succeeds, yet `nvt_get_fw_info` fails.  That
is the signature of a chip still running its ROM bootloader: the KG8 uses
the *no-flash* Novatek NT36675 variant, so its touch firmware is not in the
chip and must be downloaded by the driver from `/vendor/firmware`.

The earlier port had deliberately disabled that download ("the chip already
runs the stock firmware") and pointed `request_firmware()` at a nonexistent
`novatek_ts_fw_kg8.bin`.  The stock kernel's `nvt_ts_probe` queues
`Boot_Update_Firmware` on a delayed workqueue; that worker calls
`nvt_choose_fw()` -> `nvt_update_firmware()`, which downloads
`novatek_ts_fw.bin` (KG8 Tianma panel, LCM name
`nt36672c_fhdp_dsi_vdo_tm_tm_kg8`) or `novatek_ts_fw_01.bin` (all other
panels) and then calls `nvt_boot_ready()` + `nvt_check_fw_reset_state()`.

Changes:
* `nt36xxx_fw_update.c`: removed the KG8 early-return hack.
* `nt36xxx.c`: re-enabled the `nvt_fwu_worker` kthread and queue
  `Boot_Update_Firmware` 10 s after probe; the worker picks the firmware
  name from `mtkfb_find_lcm_driver()` exactly like stock `nvt_choose_fw()`.
* IRQ now comes from the DT (`irq_of_parse_and_map()` on the
  `mediatek,touch` node, falling back to `gpio_to_irq()`), and is requested
  with `IRQF_TRIGGER_RISING | IRQF_ONESHOT` like stock (the previous build
  used `IRQF_TRIGGER_FALLING`).
* `/proc/kg8_touch` now also logs the raw fw-info bytes, firmware download
  progress, and an IRQ counter plus the first 30 point-data packets, and
  prints `irq_count` / GPIO level on read.

## Bring-up #9b: reboot bootloader / recovery reboot dropped the reboot reason

`adb reboot bootloader` powered the phone off instead of entering fastboot,
and `reboot bootloader` from recovery re-entered recovery.  Root cause: the
donor tree's `drivers/firmware/psci.c` sets `arm_pm_restart = psci_sys_reset`
whenever `CONFIG_MEDIATEK_WATCHDOG` is unset.  On KG8 the MTK watchdog
kicker (`CONFIG_MTK_WD_KICKER=y`, `CONFIG_MEDIATEK_WATCHDOG` unset) is used,
so PSCI overwrote `arm_pm_restart` and `machine_restart()` called
`psci_sys_reset()` directly, bypassing the MTK restart handler
(`wd_api.c: arch_reset()`) that sets the RTC fast-boot / recovery bits.
Stock has no reference to `psci_sys_reset`, i.e. it never installs it.

Fix: keep `arm_pm_restart` NULL when `CONFIG_MTK_WD_KICKER` is enabled so
`do_kernel_restart()` reaches `mtk_arch_reset_handle()` -> `arch_reset()` ->
`rtc_mark_fast()` / `rtc_mark_recovery()` -> `wdt_arch_reset()`.

Note after re-checking the binary: `psci_dt_init()` runs from `setup_arch()`
before any initcall, and `mtk_arch_reset_init()` (pure_initcall) does
`arm_pm_restart = NULL`, so PSCI's assignment was already undone at runtime.
The guard is still kept as belt-and-braces, but it is **not** what fixes the
reboot problem.

## Bring-up #10: reboot/poweroff tracer in RTC spare bits

The build before #9b made *every* shutdown mode (reboot, bootloader,
recovery, power off) leave the phone apparently dead, with no ramoops/last_kmsg
and BROM hard to reach.  Disassembly comparison against `stock_vmlinux.elf`
showed that `machine_restart`, `arch_reset`, `wdt_arch_reset` and
`mt_power_off` are instruction-identical to stock, so the stall must happen
earlier: in the reboot notifier chain, `usermodehelper_disable()`,
`device_shutdown()` or `syscore_shutdown()`.

The shutdown path records a stage/phase code in `RTC_AL_DOW[15:8]`
(`RTC_NEW_SPARE2`) and an 8-bit hash of the name of the device currently being
shut down in `RTC_AL_DOM[15:8]` (`RTC_NEW_SPARE1`).  Both bytes are reserved
on MT6358 in this config (OPLUS_BUG_STABILITY and OPLUS_CHARGER_MTK6771 are
off) and are battery backed, so they survive a reset or a battery pull.

The first version used `RTC_SPAR0[15:8]` for the stage, but every boot leaves
`0x05` in that byte (the bootloader/preloader writes it, so the kernel stage
was lost before `/proc` could be read).  The device was also recorded by index
in `device_shutdown()` order; the current version stores a name hash so the
device can still be identified if the `devices_kset` order shifts between
boots.

Stages (`include/linux/kg8_trace.h`): 0x01 reboot syscall, 0x02/0x03 restart
prepare/notifier done, 0x04 usermodehelper disabled, 0x05..0x09
device_shutdown enter/wait_probe/probing_blocked/cpufreq_suspend/done,
0x0a migrate, 0x0b/0x0c syscore enter/done, 0x0d machine_restart,
0x0f arch_reset, 0x11 wd_sw_reset, 0x13/0x14 wdt_arch_reset/before pwrap
disable, 0x15..0x1a poweroff path, 0x1d in a device shutdown callback,
0x1e callback returned, and 0x20..0x24 for the per-device phases of the
`device_shutdown()` loop: pre-lock, post-parent-lock, post-device-lock,
post-`pm_runtime_barrier()`, end-of-iteration (0x20..0x24 are recorded for
devices after the 90th shutdown-capable one, 0x20 is recorded for every
device).  0x30..0x34 are stages inside `wait_for_device_probe()`: 0x30
entered, 0x31 `deferred_probe_work` flushed, 0x32 waiting for `probe_count`
to reach 0, 0x33 `async_synchronize_full()` started, 0x34 it returned; 0x35 is
the deferred-probe work function running.  While waiting for `probe_count`,
the name and hash of the device being probed are logged and the hash is
written to `RTC_AL_DOM[15:8]`.

In addition, once the shutdown loop has passed 85 shutdown-capable devices,
every phase is printed with `pr_err("kg8_tr: [%d] %s stage=0x%02x\n")` so the
pstore console record of the failed boot (if ramoops is active) names the
last device and phase even when the RTC bytes are lost.  Read it with:

```bash
adb shell "su -c 'tail -n 120 /sys/fs/pstore/console-ramoops'" | tr -d '\000'
```

After the next boot:

```bash
adb shell "su -c 'cat /proc/kg8_reboot_trace'"
```

prints the recorded stage, device-name hash, every device whose name hash
matches, raw register values, and the shutdown-capable devices in
`device_shutdown()` order with their hashes.  Writing anything to the file
clears the record:

```bash
adb shell "su -c 'echo clear > /proc/kg8_reboot_trace'"
```

If the phone hangs in a shutdown mode, force it off, boot the same build again
and read `/proc/kg8_reboot_trace`: the stage byte says how far the kernel got
and the hash identifies the device whose processing stopped.
