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
