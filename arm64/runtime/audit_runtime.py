"""Compare PE imports with shim records in the linked Android ARM64 ELF."""

import argparse
from collections import Counter
import json
from pathlib import Path
import struct


def read_shims(binary):
    image = binary.read_bytes()
    if image[:6] != b"\x7fELF\x02\x01" or struct.unpack_from("<H", image, 18)[0] != 183:
        raise ValueError("Expected little-endian ELF64 for AArch64")
    offset = struct.unpack_from("<Q", image, 40)[0]
    stride, count, string_index = struct.unpack_from("<HHH", image, 58)
    if stride != 64 or not 0 < string_index < count or offset + stride * count > len(image):
        raise ValueError("Invalid ELF section table")

    sections = [struct.unpack_from("<IIQQQQIIQQ", image, offset + stride * index)
                for index in range(count)]
    strings = sections[string_index][4]

    def cstring(position, limit):
        end = image.find(b"\0", position, limit)
        if end < 0:
            raise ValueError("Unterminated ELF string")
        return image[position:end].decode("utf-8")

    string_limit = strings + sections[string_index][5]
    table = next((section for section in sections
                  if cstring(strings + section[0], string_limit) == "void_shims"), None)
    if table is None:
        raise ValueError("The ELF does not contain a void_shims table")
    _, _, _, address, start, size, *_ = table
    if size % 32 or start + size > len(image):
        raise ValueError("Invalid Win32 shim table")

    relative = {}
    for section in sections:
        if section[1] != 4:  # SHT_RELA
            continue
        begin, length, entry_size = section[4], section[5], section[9]
        if entry_size != 24 or length % entry_size or begin + length > len(image):
            raise ValueError("Invalid ELF RELA section")
        for at in range(begin, begin + length, entry_size):
            target, kind, addend = struct.unpack_from("<QQq", image, at)
            if address <= target < address + size and kind == 1027:  # R_AARCH64_RELATIVE
                relative[target] = addend

    def read_name(field, pointer):
        va = relative.get(address + field, pointer)
        if va == 0:
            return None
        for _, kind, flags, base, raw, length, *_ in sections:
            if kind != 8 and flags & 2 and base <= va < base + length:  # allocated file data
                return cstring(raw + va - base, raw + length)
        raise ValueError(f"Unmapped name pointer at {va:#x}")

    result = Counter()
    for field in range(0, size, 32):
        dll_ptr, name_ptr, ordinal = struct.unpack_from("<QQI", image, start + field)
        dll = read_name(field, dll_ptr)
        name = read_name(field + 8, name_ptr)
        if not dll or (name is None and not ordinal):
            raise ValueError("Missing import name or ordinal in the ELF table")
        if name is not None:
            result[dll.lower(), name] += 1
        if ordinal:
            result[dll.lower(), f"ordinal_{ordinal}"] += 1
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("lift_report", type=Path)
    parser.add_argument("runtime", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--known-stub", action="append", default=[], metavar="DLL!NAME",
                        help="Registered export known to report failure in this host")
    args = parser.parse_args()
    lift = json.loads(args.lift_report.read_text(encoding="utf-8"))
    shims = read_shims(args.runtime)
    registered, missing, duplicates = [], [], []
    for dll, names in lift["imports_by_dll"].items():
        for name in names:
            count = shims[dll.lower(), name]
            label = f"{dll}!{name}"
            (registered if count else missing).append(label)
            if count > 1:
                duplicates.append(label)
    result = {
        "binary": lift["binary"],
        "runtime": args.runtime.name,
        "registered_count": len(registered),
        "missing_count": len(missing),
        "registered": registered,
        "missing": missing,
        "known_stubs": [label for label in registered if label in args.known_stub],
        "duplicate_registrations": duplicates,
    }
    rendered = json.dumps(result, indent=2) + "\n"
    if args.output:
        args.output.write_text(rendered, encoding="utf-8")
    print(rendered, end="")


if __name__ == "__main__":
    main()
