"""Pack a deterministic newc initramfs with the Tiny Core i386 VirtIO modules."""
import argparse
import gzip
import hashlib
from pathlib import Path
import stat

MODULE_SHA256 = "421bf3b80563daf7d05dc4f35907d9db18f252df34a93065820c985f34bfb74e"
MODULES = {"virtio", "virtio_ring", "virtio_console", "virtio_pci",
           "virtio_pci_modern_dev", "virtio_pci_legacy_dev"}


def drivers(path):
    blob = path.read_bytes()
    if hashlib.sha256(blob).hexdigest() != MODULE_SHA256:
        raise ValueError("expected x86 Tiny Core Linux 16.x modules.gz")
    data = gzip.decompress(blob)
    pos = 0
    found = {}
    while pos < len(data):
        if data[pos:pos + 6] != b"070701":
            raise ValueError("invalid cpio header")
        size = int(data[pos + 54:pos + 62], 16)
        namesz = int(data[pos + 94:pos + 102], 16)
        pos += 110
        name = data[pos:pos + namesz - 1].decode("utf-8")
        if name == "TRAILER!!!":
            break
        pos = (pos + namesz + 3) & ~3
        stem = name.rsplit("/", 1)[-1].removesuffix(".ko.gz")
        if name.endswith(".ko.gz") and stem in MODULES:
            found[stem] = gzip.decompress(data[pos:pos + size])
        pos = (pos + size + 3) & ~3
    if set(found) != MODULES:
        raise ValueError(f"missing kernel modules {MODULES - set(found)}")
    return found


def pack(init, output, modules, root=None):
    buf = bytearray()
    names = set()

    def add(name, mode, content=b"", major=0, minor=0):
        if name in names:
            if stat.S_ISDIR(mode):
                return
            raise ValueError(f"duplicate archive member {name}")
        names.add(name)
        filename = name.encode("utf-8") + b"\0"
        values = [len(names), mode, 0, 0, 2 if stat.S_ISDIR(mode) else 1, 0,
                  len(content), 0, 0, major, minor, len(filename), 0]
        buf.extend(b"070701" + b"".join(b"%08x" % n for n in values))
        buf.extend(filename)
        buf.extend(bytes(-len(buf) % 4))
        buf.extend(content)
        buf.extend(bytes(-len(buf) % 4))

    for name in ("dev", "proc", "sys", "tmp", "run", "mnt", "modules"):
        add(name, stat.S_IFDIR | 0o755)
    for name, major, minor in (("console", 5, 1), ("mem", 1, 1), ("null", 1, 3),
                               ("zero", 1, 5), ("urandom", 1, 9), ("ttyS0", 4, 64),
                               ("ttyS1", 4, 65)):
        add("dev/" + name, stat.S_IFCHR | 0o600, major=major, minor=minor)
    for index, suffix in enumerate("abcd"):
        add("dev/sd" + suffix, stat.S_IFBLK | 0o600, major=8, minor=index * 16)
    for module, data in sorted(drivers(modules).items()):
        add(f"modules/{module}.ko", stat.S_IFREG | 0o400, data)
    if root:
        for file in sorted(root.rglob("*")):
            if file.is_symlink():
                raise ValueError(f"unexpected link {file}")
            path = file.relative_to(root).as_posix()
            if file.is_dir():
                add(path, stat.S_IFDIR | 0o755)
            else:
                add(path, stat.S_IFREG | 0o644, file.read_bytes())
    add("init", stat.S_IFREG | 0o755, init.read_bytes())
    add("TRAILER!!!", 0)
    buf.extend(bytes(-len(buf) % 512))
    output.write_bytes(gzip.compress(bytes(buf), compresslevel=6, mtime=0))
    print(f"{output}: newc {len(buf)} bytes, gzip {output.stat().st_size} bytes")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("init", type=Path, help="Linux i386 static ELF")
    cli.add_argument("output", type=Path, help="output .cpio.gz")
    cli.add_argument("--modules", type=Path, default=Path(__file__).resolve().parents[3] / "v03-tools/linux/modules.gz")
    cli.add_argument("--root", type=Path, help="optional additional filesystem tree")
    args = cli.parse_args()
    pack(args.init, args.output, args.modules, args.root)
