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
  `repack_boot.py` keeps ramdisk, dtb and cmdline untouched.

## Defconfig decisions (`arch/arm64/configs/kg8_defconfig`)

Derived from the stock config (IKCONFIG, 4279 options) with these changes:

| Change | Why |
|---|---|
| `CONFIG_LOCALVERSION="-g911263112f80-dirty"` | keeps vermagic identical to stock so vendor `.ko` modules have a chance to load |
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

## Bootloop #4: `ipi_cpu_dvfs_rtask` busy loop starves `cpufreq_mutex` (fixed)

With initcall tracing on, the fourth boot log ends with:

```
calling  _mt_cpufreq_pdrv_init+0x0/0x11c @ 1
[Power/cpufreq] @@~ _mt_cpufreq_pdrv_init DVFS state = 1
[Power/cpufreq] cluster_id = 0, cluster_cpuid = 0
[Power/cpufreq] cluster_id = 1, cluster_cpuid = 6
[Power/cpufreq] 5 6, 0, (1000, 750)      <- _mt_cpufreq_pdrv_probe()
[Power/cpufreq] 5 6, 0, (1000, 750)      <- _mt_cpufreq_init(), cluster 0
<no more output, no panic, watchdog reset ~10 s later>
```

`_mt_cpufreq_pdrv_init()` does `cpuhvfs_module_init()` right before
`platform_driver_register()`, and that function starts a kthread named
`ipi_cpu_dvfs_rtask` (`Ripi_cpu_dvfs_thread()` in `mtk_cpufreq_hybrid.c`).
Its loop is supposed to block in `sspm_ipi_recv_wait()` / `mtk_ipi_recv()`
or `wait_for_completion()`, but every one of those calls sits behind
`USE_SSPM_VER_V1` / `USE_SSPM_VER_V2` / `CONFIG_MTK_TINYSYS_MCUPM_SUPPORT`,
and **this tree never defines `USE_SSPM_VER_V1` anywhere** (the stock KG8
kernel does: `dvfs_to_spm2_command`, `sspm_ipi_recv_registration_ex` and
`sspm_ipi_recv_wait` are all present in `stock_vmlinux.elf`).  With none of
the three defined, the thread's loop body has no blocking call at all: it
spins at 100 % and calls `mutex_lock(&cpufreq_mutex)` /
`mutex_unlock(&cpufreq_mutex)` on every iteration.

The very next thing the late_initcall does after the second
`_mt_cpufreq_get_cpu_level()` print is `cpufreq_lock(flags)` in
`_mt_cpufreq_init()` — i.e. `mutex_lock(&cpufreq_mutex)`.  PID 1 loses the
race against the spinning thread, sleeps on the mutex, the spinner steals it
back, and the boot never advances; the watchdog resets the phone ~10 s later
(which is why the console just stops without an oops, and why the last
`dc_trim_thread` prints appear a few ms after the cpufreq ones).

Fix: do not start `ipi_cpu_dvfs_rtask` when no CPU_DVFS IPI receiver is
compiled in — the thread has nothing to receive in that configuration.
`cpuhvfs_set_cluster_on_off()` is already a no-op in the same configuration,
so behaviour is unchanged apart from the removed busy loop.

Diagnostics added for this round (temporary, remove once the port boots):

- `drivers/misc/kg8_bootdiag.c`: a delayed work dumps PID 1's stack
  (`sched_show_task`) every 1.3 s while `system_state < SYSTEM_RUNNING`, so a
  remaining silent hang shows where PID 1 is stuck instead of needing another
  guess.  It prints one line and stops once userspace is reached.
- `KG8CPUF:` checkpoints in `mtk_cpufreq_main.c` (`pdrv_init`, `probe`,
  `_mt_cpufreq_init`) and `drivers/cpufreq/cpufreq.c` (`cpufreq_online`).
