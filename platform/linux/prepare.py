"""Prepare local-only Linux inputs for Doodle. No root or WSL required."""
from pathlib import Path
import hashlib
import struct
import subprocess

base = "https://mirror.math.princeton.edu/pub/tinycorelinux/16.x/x86/release/"
dest = Path(__file__).resolve().parents[3] / "v03-tools/linux"
dest.mkdir(exist_ok=True, parents=True)
for name, digest in {
        "vmlinuz": "13d605b0d1cb1abc4709d4431bcf8bef00f156b1689694da1424dc0b3613d521",
        "modules.gz": "421bf3b80563daf7d05dc4f35907d9db18f252df34a93065820c985f34bfb74e"
}.items():
    target = dest / name
    if not target.is_file():
        subprocess.run(["curl", "-fsSL", base + "distribution_files/" + name,
                        "-o", str(target)], check=True)
    if hashlib.sha256(target.read_bytes()).hexdigest() != digest:
        raise ValueError("unexpected SHA-256 for " + str(target))

# The x86 boot protocol tells QEMU where it may place the external initrd.
# Preserve the original kernel and constrain its boot copy to bank 0.
kernel = bytearray((dest / "vmlinuz").read_bytes())
assert kernel[0x202:0x206] == b"HdrS"
struct.pack_into("<I", kernel, 0x22c, 0x01ffffff)
(dest / "vmlinuz-doodle").write_bytes(kernel)
for name, url in {
        "GPL-2.0.txt": "https://raw.githubusercontent.com/torvalds/linux/v6.12/LICENSES/preferred/GPL-2.0",
        "config": base + "src/kernel/config-6.12.11-tinycore"
}.items():
    if not (dest / name).is_file():
        subprocess.run(["curl", "-fsSL", url, "-o", str(dest / name)], check=True)
