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
| `CONFIG_CUSTOM_KERNEL_LCM="nt36672c_fhdp_dsi_vdo_60hz_shenchao"` | placeholder: closest in-tree nt36672c 60Hz vdo 1080x2400 panel; KG8's own panel drivers do not exist in this tree yet |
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

## Roadmap

1. **Boot test** — flash `out/boot-kg8.img`, capture `dmesg` via adb/UART.
2. **Display** — port `nt36672c_fhdp_dsi_vdo_hx_sharp_kg8` and
   `..._tm_tm_kg8` (1080x2460) from the C25 `nt36672c_fhdp_dsi_vdo_60hz_shenchao`
   template; adapt timings (vfp/vbp to reach 2460) and init sequence.
3. **Touch** — Novatek NT36xxx no-flash (SPI) + Synaptics TCM.
4. **Charging** — RT9470D (adapt `rt9471.c`) and HL7138.
5. **Fingerprint** — `tran_fp` (silead / sunwave) glue + SPI.
6. **Cameras** — s5kgm1st, gc08a3, ov8856ff, gc02m1b, ov02b1b, gc6153.
7. **Transsion bits** — `TRAN_*` configs, `F2FS_TRAN_GC`, `tran_gc` mount flag
   (either port the f2fs hook or strip the flag from the ramdisk fstab).
8. **Vendor modules** — align vermagic/symbol CRCs or build in-tree equivalents.
