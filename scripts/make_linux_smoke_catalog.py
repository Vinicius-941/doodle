#!/usr/bin/env python3
"""Create a disposable local package catalog used only by Linux CI smoke."""
from pathlib import Path
import argparse
import shutil
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("output", type=Path)
parser.add_argument("compiler", type=Path)
args = parser.parse_args()
catalog = args.output.resolve()
package_id = "quadrado-demo"
source = root / "games" / "quadrado"
package = catalog / package_id
if catalog.exists():
    raise SystemExit(f"refusing to overwrite existing catalog: {catalog}")
catalog.mkdir(parents=True)
shutil.copytree(source, package)
subprocess.run([str(args.compiler.resolve()), "--build", str(package), str(package / "jogo.doobc"), str(root)], check=True)
for path in package.glob("*.doo"):
    path.unlink()
files = sorted(p for p in package.rglob("*") if p.is_file())
lines = [f"jogo\t{package_id}", "titulo\tQuadrado local de teste", "info\tPacote binário temporário para validar a loja sem rede."]
for path in files:
    lines.append(f"arquivo\t{path.relative_to(package).as_posix()}\t{path.stat().st_size}")
(catalog / "catalogo.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
