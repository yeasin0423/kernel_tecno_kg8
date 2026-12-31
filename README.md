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
- [x] Fingerprint (Silead HAL + in-kernel `tran_fp`), responsive after build 31
- [x] Flashlight: rear LED from Quick Settings torch **and** camera flash
- [x] Basic charging through the MTK PMIC path (USB), battery temperature

### Fixes pending device verification (build 35)

Build 34 results on device: **front-camera flash is fixed** (slide control
works; dmesg shows `ocp81375 slide ch=0 pct=100 -> level=19` and
`ocp81375_operate ch=0 enable=1`, no ioctl failures, no crashes). Battery
percentage was still wrong.

- [ ] **Battery percentage**: run 34 logs show the fallback SOC rising
      76 -> 77 -> 79 -> 83 in 2 minutes while the battery was only getting
      ~0.1-0.3 A net on a 500 mA USB port. Root cause: `battery_get_bat_avg_current()`
      returns **0.1 mA** units (`POWER_SUPPLY_CURRENT_AVG = value * 100` uA), but
      build 34 treated it as mA. The IR drop was therefore 10x too large
      (191 mV instead of 19 mV at 0.24 A), anchoring SOC at 76 % and clamping
      OCV to 100 % under discharge. Fitting the run 34 samples
      (`+115 mA @ 4325 mV`, `-573 mA @ 4221 mV`, `-464 mA @ 4235 mV`,
      `+302 mA @ 4351 mV`) gives ESR = **150 mOhm** and rested OCV = **4306 mV**
      (89 % on the stock KG8 `battery0_profile_t0` table). Build 35 uses the
      instantaneous current (already in mA) for the 150 mOhm IR drop, filters
      the resulting OCV (EWMA 1/8), divides the average current by 10 for the
      re-anchor gate, adds a 1 % deadband, and logs
      `kg8_soc: vbat=... cur=... avg=... ocv=... filt=... filt_soc=... car=... raw=... ui=...`
      every 30 s.

Build 34 verified: front flash + slide brightness, rear torch/camera flash,
fingerprint, Wi-Fi, cameras, brightness all fine.

### Known gaps / next steps

- [ ] Battery gauge ABI: match the KG8-era GM3 gauge ABI so `fuelgauged`
      drives SOC instead of the kernel fallback (currently OCV + coulomb
      counter).
- [ ] Charger ICs: RT9470D + HL7138 (currently MT6358/PMIC charging only)
- [ ] Transsion extras: `TRAN_*` drivers, `F2FS_TRAN_GC`, `tran_gc`
- [ ] Audio, sensors, GPS/FM: unverified / not ported yet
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

## Credits / license

- Kernel: Linux 4.14.186, GPL-2.0 (see `COPYING`).
- Base tree: [realme-kernel-opensource/realme_C25_C25s_Narzo-50A-AndroidS-kernel-source](https://github.com/realme-kernel-opensource/realme_C25_C25s_Narzo-50A-AndroidS-kernel-source)
  (GPL-2.0). Reference consulted: [ramabondanp/kernel_samsung_a32_dump](https://github.com/ramabondanp/kernel_samsung_a32_dump).
- KG8 config, DTBO/vbmeta/boot layout and patches: derived from the device's own
  firmware dumps.
- Fastboot key-combo patch for the KG8 bootloader: [kg8-lk-fastboot](https://github.com/yeasin0423/kg8-lk-fastboot)
  (32-bit port of [RapliVx/Tachikoma](https://github.com/RapliVx/Tachikoma)).
