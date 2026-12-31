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

### Fixes pending device verification (build 33)

Build 32 results on device: the 50–100 % "identical brightness" symptom is
gone (slider now changes brightness across the range), but brightness still
ramps/jumps oddly, front-camera flash is still dead, and battery percentage
is still wrong. Root causes found from the run 32 logs + stock vmlinux:

- [ ] **Brightness (12-bit pipeline)**: the MTK AAL/PQ userspace service
      already sends 12-bit `FinalBacklight` values (e.g. 3232 at ~79 %), but
      the tree clamped everything to 10 bits in several places
      (`max_brightness` was fixed in build 32, yet `disp_pwm_set_backlight_cmdq`
      still clamped to 1023, `backlight_brightness_set` clamped to 1023,
      `mt_mt65xx_led_set` scaled 12-bit → 0..255 before notifying AAL, and
      the PWM period was 1023). The AAL service's real value and the clamped
      1023 alternated in the logs, which is the visible jumping. Stock
      vmlinux confirms a pure 12-bit identity pipeline: LED set passes
      0..4095 straight to PQ/AAL, PWM max is 4095, `CON_1` period is 0xfff,
      and the duty field is written with mask `0x3fff << 16`. All of these
      are now aligned to stock, and the build 32 gamma remap was removed.
- [ ] **Battery percentage**: `fuelgauged` runs and overwrites `gm.ui_soc`
      every second even though its GM3 ABI check fails (`FG Version not
      match`, table size 39020 vs 14820), and its SOC drops far too fast
      (97 → 95 in 4 min while the MT6358 coulomb counter moved only
      ~14 mAh ≈ 0.3 % of 5000 mAh). The kernel OCV+coulomb fallback was
      skipped whenever the daemon had set `ui_soc`. Now the fallback is
      always authoritative (called after every daemon SOC/UISOC update,
      rate-limited to 2 Hz), and the FG profile `q_max` is forced to
      5000 mAh so the daemon's table is consistent too.
- [ ] **Front-camera flash**: build 32's `flashlight_id[]` table matches
      stock exactly (`type 0 → ch 1`, `type 1 → ch 0`, decouple = 1), and the
      camera HAL only issues `FLASH_IOC_GET_DUTY_NUMBER` at boot in the
      captured logs; `SET_DUTY`/`SET_ONOFF` were `pr_debug` so we cannot see
      whether the front-flash request reaches the driver. Build 33 raises
      `FLASHLIGHT_TYPE_MAX` to 3 (stock) and logs every flashlight ioctl
      (`nr`, `type_id`, `ct_id`, `arg`, lookup result, channel, enable
      state) at `pr_info`, so the next run will show exactly what the camera
      HAL sends for the front flash.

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
| 33 | `defbc5bca` | no | Built (CI run `52960593375`, artifact `kg8-kernel-33`, sha256 `a89bd16134d36a67b39f52c74f6fb9ef2a9d0b754a0d9e5095a7a9b57af3670e`): full 12-bit identity brightness pipeline (stock-aligned PWM period/mask/max 4095, no remap), kernel SOC made authoritative over `fuelgauged` + 5000 mAh FG profile, flashlight ioctl diagnostics + `FLASHLIGHT_TYPE_MAX` 3. |

## Credits / license

- Kernel: Linux 4.14.186, GPL-2.0 (see `COPYING`).
- Base tree: [realme-kernel-opensource/realme_C25_C25s_Narzo-50A-AndroidS-kernel-source](https://github.com/realme-kernel-opensource/realme_C25_C25s_Narzo-50A-AndroidS-kernel-source)
  (GPL-2.0). Reference consulted: [ramabondanp/kernel_samsung_a32_dump](https://github.com/ramabondanp/kernel_samsung_a32_dump).
- KG8 config, DTBO/vbmeta/boot layout and patches: derived from the device's own
  firmware dumps.
- Fastboot key-combo patch for the KG8 bootloader: [kg8-lk-fastboot](https://github.com/yeasin0423/kg8-lk-fastboot)
  (32-bit port of [RapliVx/Tachikoma](https://github.com/RapliVx/Tachikoma)).
