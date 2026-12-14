#!/usr/bin/env python3
"""Create a disposable local package catalog used only by Linux CI smoke."""
from pathlib import Path
import argparse
import shutil

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("output", type=Path)
catalog = parser.parse_args().output.resolve()
package_id = "quadrado-demo"
source = root / "store-backend" / "loja" / "quadrado"
if not (source / "jogo.doobc").is_file():
    raise SystemExit("expected a published bytecode package at store-backend/loja/quadrado")
package = catalog / package_id
if catalog.exists():
    raise SystemExit(f"refusing to overwrite existing catalog: {catalog}")
catalog.mkdir(parents=True)
shutil.copytree(source, package)
files = sorted(p for p in package.rglob("*") if p.is_file())
lines = [f"jogo\t{package_id}", "titulo\tQuadrado local de teste", "info\tPacote binário temporário para validar a loja sem rede."]
for path in files:
    lines.append(f"arquivo\t{path.relative_to(package).as_posix()}\t{path.stat().st_size}")
(catalog / "catalogo.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
