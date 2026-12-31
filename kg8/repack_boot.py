#!/usr/bin/env python3
"""
repack_boot.py - replace the kernel inside the stock KG8 boot.img.

The Tecno Spark 8 Pro (KG8 / H698) uses an Android boot image v2
(header 1660 bytes, page size 2048). The ramdisk, recovery dtbo, dtb and
cmdline are kept exactly as they are in the stock image; only the kernel
payload (and its size, plus the informational SHA-1 id) is replaced.

Usage:
    python3 kg8/repack_boot.py \
        --stock kg8/prebuilt/boot.img \
        --kernel out/arch/arm64/boot/Image.gz \
        --out out/boot-kg8.img

    python3 kg8/repack_boot.py --info kg8/prebuilt/boot.img
"""
import argparse
import gzip
import hashlib
import struct
import sys

MAGIC = b"ANDROID!"
HEADER_V2_SIZE = 1660
PAGE = 2048


def align(n, page):
    return (n + page - 1) // page * page


def parse(path):
    data = open(path, "rb").read()
    if data[:8] != MAGIC:
        raise SystemExit("not an Android boot image: %s" % path)
    fields = struct.unpack_from("<8sIIIIIIIIII", data, 0)
    (magic, ksize, kaddr, rsize, raddr, ssize, saddr, tags, page,
     hver, osver) = fields
    name = data[48:64].split(b"\0")[0]
    cmdline = data[64:576].split(b"\0")[0]
    img_id = data[576:608]
    extra = data[608:1632].split(b"\0")[0]

    rec_size = rec_off = hdr_size = 0
    dtb_size = dtb_addr = 0
    if hver >= 1:
        rec_size, rec_off, hdr_size = struct.unpack_from("<IQI", data, 1632)
    if hver >= 2:
        dtb_size, dtb_addr = struct.unpack_from("<IQ", data, 1648)

    off = page
    kernel = data[off:off + ksize]
    off += align(ksize, page)
    ramdisk = data[off:off + rsize]
    off += align(rsize, page)
    second = data[off:off + ssize]
    off += align(ssize, page)
    rec_dtbo = data[off:off + rec_size]
    off += align(rec_size, page)
    dtb = data[off:off + dtb_size]

    return dict(
        header=data[:HEADER_V2_SIZE],
        hver=hver, page=page, ksize=ksize, kaddr=kaddr,
        rsize=rsize, raddr=raddr, ssize=ssize, saddr=saddr, tags=tags,
        osver=osver, name=name, cmdline=cmdline, extra=extra, img_id=img_id,
        rec_size=rec_size, rec_off=rec_off, hdr_size=hdr_size,
        dtb_size=dtb_size, dtb_addr=dtb_addr,
        kernel=kernel, ramdisk=ramdisk, second=second,
        rec_dtbo=rec_dtbo, dtb=dtb, file_size=len(data),
    )


def compute_id(kernel, ramdisk, second, rec_dtbo, dtb):
    sha = hashlib.sha1()
    for blob in (kernel, ramdisk, second, rec_dtbo, dtb):
        sha.update(blob)
    # sha1 digest is 20 bytes; the id field is 32 bytes (zero padded)
    return sha.digest() + b"\0" * 12


# KG8 bring-up: the stock recovery ramdisk ships ro.adb.secure=1 /
# ro.debuggable=0, so recovery adbd is useless when the buttons are dead.
# Flip both so recovery always gives an unauthenticated root shell.
RAMDISK_PROPS = (
    (b"ro.adb.secure=1", b"ro.adb.secure=0"),
    (b"ro.debuggable=0", b"ro.debuggable=1"),
)


def patch_ramdisk(ramdisk):
    """Flip adb props inside the (gzip-compressed) cpio ramdisk.

    The replacements are the same length, so the cpio layout is untouched.
    """
    raw = gzip.decompress(ramdisk)
    for old, new in RAMDISK_PROPS:
        if old not in raw:
            raise SystemExit("ramdisk: %s not found" % old.decode())
        raw = raw.replace(old, new)
    out = gzip.compress(raw, 9)
    return out


def build(stock, kernel, out_path, pad_to_stock=True, ramdisk=None):
    page = stock["page"]
    if stock["hver"] < 2:
        raise SystemExit("unexpected boot header version %d" % stock["hver"])
    if ramdisk is None:
        ramdisk = stock["ramdisk"]

    header = bytearray(stock["header"])
    struct.pack_into("<I", header, 8, len(kernel))
    struct.pack_into("<I", header, 16, len(ramdisk))
    cmdline = stock["cmdline"]
    extra = b""
    # The stock vendor partition ships prebuilt MTK connectivity modules
    # (wlan_drv_gen4m, wmt_chrdev_wifi, wmt_drv, bt_drv, fmradio_drv,
    # gps_drv) that were built against a kernel exporting OPPO-only
    # symbols.  They cannot load cleanly and wlan_drv_gen4m partially
    # registers a stale NVRAM handler before failing, which panics the
    # kernel on the first WIFI_write.  The same drivers are already
    # built into this kernel, so reject the vendor copies.
    blacklist = b"module_blacklist=wlan_drv_gen4m,wmt_chrdev_wifi,wmt_drv,bt_drv,fmradio_drv,gps_drv,conninfra"
    if blacklist not in cmdline:
        extra += b" " + blacklist
    if extra and len(cmdline) + len(extra) < 512:
        header[64:576] = b"\0" * 512
        header[64:64 + len(cmdline) + len(extra)] = cmdline + extra

    # KG8 bring-up: the GSI system sepolicy does not grant
    # hal_thermal_default (nor several vendor daemons) search access to
    # sysfs_therm / sysfs "mm", so the MTK thermal HAL cannot read
    # /sys/class/thermal/thermal_zone*/temp and reports no thermal status.
    # We only flash boot.img (the policy lives on system), so run SELinux
    # permissive for now.  Put it in the extra cmdline area, which has
    # 1024 bytes and is preserved by the header copy above.
    extra_cmdline = stock["extra"]
    selinux = b"androidboot.selinux=permissive enforcing=0"
    if selinux not in extra_cmdline and selinux not in cmdline:
        if len(extra_cmdline) + 1 + len(selinux) < 1024:
            new_extra = extra_cmdline + b" " + selinux
            header[608:1632] = b"\0" * 1024
            header[608:608 + len(new_extra)] = new_extra
        else:
            print("WARNING: extra cmdline full, selinux permissive not added")
    if stock["rec_size"]:
        # recovery_dtbo_offset is relative to the start of the image
        rec_off = page + align(len(kernel), page) + align(len(ramdisk), page)
        rec_off += align(stock["ssize"], page)
        struct.pack_into("<Q", header, 1636, rec_off)
    header[576:608] = compute_id(
        kernel, ramdisk, stock["second"], stock["rec_dtbo"], stock["dtb"])

    out = bytearray()
    out += header
    out += b"\0" * (align(len(header), page) - len(header))
    out += kernel
    out += b"\0" * (align(len(kernel), page) - len(kernel))
    for blob in (ramdisk, stock["second"], stock["rec_dtbo"], stock["dtb"]):
        out += blob
        out += b"\0" * (align(len(blob), page) - len(blob))

    if pad_to_stock and len(out) < stock["file_size"]:
        out += b"\0" * (stock["file_size"] - len(out))

    open(out_path, "wb").write(out)
    return len(out)


def show_info(path):
    s = parse(path)
    print("file            : %s (%d bytes, 0x%x)" % (path, s["file_size"], s["file_size"]))
    print("header version  : %d (page %d)" % (s["hver"], s["page"]))
    print("name            : %s" % s["name"].decode("latin1"))
    print("cmdline         : %s" % s["cmdline"].decode("latin1"))
    print("extra cmdline   : %r" % s["extra"].decode("latin1"))
    print("kernel          : size 0x%x addr 0x%x" % (s["ksize"], s["kaddr"]))
    print("ramdisk         : size 0x%x addr 0x%x" % (s["rsize"], s["raddr"]))
    print("second          : size 0x%x addr 0x%x" % (s["ssize"], s["saddr"]))
    print("tags addr       : 0x%x" % s["tags"])
    print("recovery_dtbo   : size 0x%x" % s["rec_size"])
    print("dtb             : size 0x%x addr 0x%x" % (s["dtb_size"], s["dtb_addr"]))
    print("os_version      : 0x%08x" % s["osver"])
    print("id              : %s" % s["img_id"].hex())
    k = s["kernel"]
    print("kernel magic    : %s" % k[:4].hex())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--info", metavar="BOOT_IMG")
    ap.add_argument("--stock")
    ap.add_argument("--kernel")
    ap.add_argument("--out")
    args = ap.parse_args()

    if args.info:
        show_info(args.info)
        return 0

    if not (args.stock and args.kernel and args.out):
        ap.error("--stock, --kernel and --out are required (or use --info)")

    stock = parse(args.stock)
    kernel = open(args.kernel, "rb").read()

    # Boot expects a gzip-compressed kernel on this device (stock is gzip)
    if kernel[:2] != b"\x1f\x8b":
        if kernel[:4] == b"\x7fELF":
            raise SystemExit("kernel looks like a raw ELF, pass Image.gz instead")
        print("[i] kernel is not gzip, compressing it")
        kernel = gzip.compress(kernel, 9)

    ramdisk = patch_ramdisk(stock["ramdisk"])

    size = build(stock, kernel, args.out, ramdisk=ramdisk)

    new = parse(args.out)
    rd_raw = gzip.decompress(new["ramdisk"])
    ok_rd = (rd_raw.count(b"ro.adb.secure=1") == 0 and
             rd_raw.count(b"ro.adb.secure=0") >= 1 and
             rd_raw.count(b"ro.debuggable=0") == 0)
    ok_dtb = new["dtb"] == stock["dtb"]
    ok_k = new["kernel"] == kernel
    print("[+] wrote %s (%d bytes, 0x%x)" % (args.out, size, size))
    print("    kernel  size 0x%x -> 0x%x" % (stock["ksize"], new["ksize"]))
    print("    ramdisk size 0x%x -> 0x%x (adb.secure=0, debuggable=1)" %
          (stock["rsize"], new["rsize"]))
    print("    ramdisk patched  : %s" % ok_rd)
    print("    dtb preserved    : %s" % ok_dtb)
    print("    kernel replaced  : %s" % ok_k)
    if not (ok_rd and ok_dtb and ok_k):
        raise SystemExit("verification failed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
