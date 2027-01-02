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
kg8/BUILD_HISTORY.md               per-build notes, logs and checkpoints
kg8/collect_logs.sh                on-device log collector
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
- [x] Camera auto-focus / portrait / manual focus (stock sensor-list order
      restored so the HAL maps the AF config to the right sensor; back-camera
      focus and portrait work, front camera quality improved)
- [x] Camera VCM click eliminated — AF rail stays powered from boot, the first
      open uses a soft init (no `PD` pulse, DAC untouched) and the lens keeps
      its position across opens and mode switches; verified on device
- [x] USB OTG host mode (balanced IDDIG IRQ, direct ADC check, RT9471 boost;
      `tran_battery/OTG_CTL` toggle wired to host mode)
- [x] Fingerprint (Silead HAL + in-kernel `tran_fp`)
- [x] Flashlight: rear LED from Quick Settings torch **and** camera flash
- [x] Audio: speaker + earpiece playback (external speaker PA / AW amp driven
      from `tran_audio,audio`), microphone, Bluetooth A2DP audio
- [x] Sensors: proximity (auto-rotate) and ambient light (auto-brightness)
- [x] Vibration, mobile data, calls and SMS
- [x] GPS
- [x] Battery percentage / cycle count
- [x] Basic charging through the MTK PMIC path (USB), battery temperature
- [x] USB charging on a PC / hub data port (SDP) — build 61 skips AICL and
      PE+/PE+20 probing for `STANDARD_HOST` / `CHARGING_HOST`, so the input
      limit is the DT's `charging_host_charger_current` (1500 mA) and the
      charger's MIVR loop regulates the port.  A/B checked against the stock
      kernel on the same PC -> hub -> cable: identical `setting` line
      (`1500 1500 type:2 ... aicl:-1`), 0 AICL sweeps, VBUS 4.428 V, steady
      ~0.6 A / ~2.5 W (the old 0.45 W <-> 1.8 W sawtooth is gone)
- [x] AC / fast charging — RT9471 driver + BC1.2 detection work (5 V DCP
      charging verified); the 33 W Flash Charge path is TECNO's PCA-RFC TA
      (PE5 + HL7138 divider). Build 60 holds PE5 direct charging in CC/CV:
      peak ~9.3 V / 2.05 A at the TA, ~4.1 A / 4.48 V into the battery
      (~18 W at 73 % SOC), tapering to ~13 W at 76 % SOC.  A/B checked
      against the stock kernel: same curve (stock 16 W at 74 %, 2250 mA cap).
- [x] Wi-Fi hotspot / tethering (tested on device)

### Deferred / open

- [ ] Wired headset detection / FM radio — not verified yet
- [ ] Transsion extras: remaining `TRAN_*` drivers, `F2FS_TRAN_GC`, `tran_gc`
- [ ] Vendor `.ko` modules: align vermagic/CRCs or build in-tree equivalents
- [ ] Recovery `adb shell` SELinux context (userspace sepolicy, not kernel)

## Build history

Per-build notes, device logs, root causes and the build checkpoint table are in
[`kg8/BUILD_HISTORY.md`](kg8/BUILD_HISTORY.md).  Driver-level bring-up notes
(display, touch, bootloops, kernel patches) are in
[`kg8/README.md`](kg8/README.md).

## Credits / license

- Kernel: Linux 4.14.186, GPL-2.0 (see `COPYING`).
- Base tree: [realme-kernel-opensource/realme_C25_C25s_Narzo-50A-AndroidS-kernel-source](https://github.com/realme-kernel-opensource/realme_C25_C25s_Narzo-50A-AndroidS-kernel-source)
  (GPL-2.0). Reference consulted: [ramabondanp/kernel_samsung_a32_dump](https://github.com/ramabondanp/kernel_samsung_a32_dump).
- KG8 config, DTBO/vbmeta/boot layout and patches: derived from the device's own
  firmware dumps.
- Fastboot key-combo patch for the KG8 bootloader: [kg8-lk-fastboot](https://github.com/yeasin0423/kg8-lk-fastboot)
  (32-bit port of [RapliVx/Tachikoma](https://github.com/RapliVx/Tachikoma)).

