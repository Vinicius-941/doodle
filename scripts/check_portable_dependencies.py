#!/usr/bin/env python3
"""Fail if portable runtime/compiler sources acquire direct Win32 dependencies."""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
PORTABLE_DIRS = ("engine", "sdk", "vm-runtime", "doo-compiler")
SOURCE_SUFFIXES = {".c", ".cc", ".cpp", ".h", ".hh", ".hpp"}

# Match Windows platform headers, including SDK families used by the simulator.
WINDOWS_INCLUDE = re.compile(
    r"^\s*#\s*include\s*[<\"]\s*(?:windows\.h|win[a-z0-9_]*\.h|"
    r"xinput\.h|xaudio2\.h|d3d[a-z0-9_]*\.h|dxgi[a-z0-9_]*\.h|"
    r"mf[a-z0-9_]*\.h|shlobj\.h|commdlg\.h|bcrypt\.h)\s*[>\"]",
    re.IGNORECASE | re.MULTILINE,
)

# Match identifiers, not prose/comments/string contents, to avoid false positives.
WINDOWS_API = re.compile(
    r"\b(?:HWND|HINSTANCE|HANDLE|DWORD|HRESULT|WINAPI|CALLBACK|WPARAM|LPARAM|"
    r"XInputGetState|XInputSetState|CreateFile[AW]|ReadFile|WriteFile|CloseHandle|"
    r"GetLastError|QueryPerformanceCounter|QueryPerformanceFrequency|"
    r"CoInitializeEx|WinHttp[A-Za-z0-9_]*|MessageBox[AW]|CreateWindowEx[AW])\b"
)

COMMENTS_AND_LITERALS = re.compile(
    r"//[^\n]*|/\*[\s\S]*?\*/|\"(?:\\.|[^\"\\])*\"|'(?:\\.|[^'\\])*'"
)


def main() -> int:
    errors = []
    for directory in PORTABLE_DIRS:
        base = ROOT / directory
        for path in sorted(base.rglob("*")):
            if not path.is_file() or path.suffix.lower() not in SOURCE_SUFFIXES:
                continue
            text = path.read_text(encoding="utf-8", errors="replace")
            relative = path.relative_to(ROOT).as_posix()
            if WINDOWS_INCLUDE.search(text):
                errors.append(f"{relative}: Windows platform header include")
            code = COMMENTS_AND_LITERALS.sub(" ", text)
            for match in WINDOWS_API.finditer(code):
                line = code.count("\n", 0, match.start()) + 1
                errors.append(f"{relative}:{line}: Windows API/type {match.group(0)}")

    if errors:
        print("Portable source boundary check failed:", file=sys.stderr)
        print("\n".join(f"  {item}" for item in errors), file=sys.stderr)
        return 1
    print("ok portable boundary: no direct Win32 headers or API identifiers")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
