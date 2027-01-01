# Copyright (c) 2027 Bolle - https://github.com/Bolle1987
# The container rules_xml_decodebody reads: 'BWR', the SHA-256 of the xml, then the xml LZNT1
# compressed. A hash that does not match the decompressed bytes drops the internal rules silently.

import ctypes
import hashlib
import pathlib
import sys

COMPRESSION_FORMAT_LZNT1 = 0x0002
COMPRESSION_ENGINE_MAXIMUM = 0x0100
FOURCC = b"BWR"  # db_container_fourcc in src/core/rules_xml.h

REPO_ROOT = pathlib.Path(__file__).resolve().parent.parent
SOURCE = REPO_ROOT / "bin" / "rules_internal.xml"
TARGET = REPO_ROOT / "bin" / "rules_internal.bin"


def compress_lznt1(payload: bytes) -> bytes:
    ntdll = ctypes.WinDLL("ntdll")
    fmt = ctypes.c_ushort(COMPRESSION_FORMAT_LZNT1 | COMPRESSION_ENGINE_MAXIMUM)

    workspace_size = ctypes.c_ulong(0)
    fragment_size = ctypes.c_ulong(0)

    status = ntdll.RtlGetCompressionWorkSpaceSize(
        fmt, ctypes.byref(workspace_size), ctypes.byref(fragment_size)
    )

    if status != 0:
        raise OSError(f"RtlGetCompressionWorkSpaceSize failed: 0x{status & 0xFFFFFFFF:08X}")

    workspace = ctypes.create_string_buffer(workspace_size.value)
    destination = ctypes.create_string_buffer(len(payload) * 2 + 4096)
    final_size = ctypes.c_ulong(0)

    status = ntdll.RtlCompressBuffer(
        fmt,
        ctypes.c_char_p(payload),
        ctypes.c_ulong(len(payload)),
        destination,
        ctypes.c_ulong(len(destination)),
        ctypes.c_ulong(4096),
        ctypes.byref(final_size),
        workspace,
    )

    if status != 0:
        raise OSError(f"RtlCompressBuffer failed: 0x{status & 0xFFFFFFFF:08X}")

    return destination.raw[: final_size.value]


def decompress_lznt1(payload: bytes, expected_size: int) -> bytes:
    ntdll = ctypes.WinDLL("ntdll")
    destination = ctypes.create_string_buffer(expected_size)
    final_size = ctypes.c_ulong(0)

    status = ntdll.RtlDecompressBuffer(
        ctypes.c_ushort(COMPRESSION_FORMAT_LZNT1),
        destination,
        ctypes.c_ulong(expected_size),
        ctypes.c_char_p(payload),
        ctypes.c_ulong(len(payload)),
        ctypes.byref(final_size),
    )

    if status != 0:
        raise OSError(f"RtlDecompressBuffer failed: 0x{status & 0xFFFFFFFF:08X}")

    return destination.raw[: final_size.value]


def main() -> int:
    source_bytes = SOURCE.read_bytes()
    digest = hashlib.sha256(source_bytes).digest()
    body = compress_lznt1(source_bytes)

    roundtrip = decompress_lznt1(body, len(source_bytes))

    if roundtrip != source_bytes or hashlib.sha256(roundtrip).digest() != digest:
        print("Round-trip verification failed, the resource was not written.", file=sys.stderr)
        return 1

    TARGET.write_bytes(FOURCC + digest + body)

    print(f"{SOURCE.name}: {len(source_bytes)} bytes")
    print(f"{TARGET.name}: {TARGET.stat().st_size} bytes (body {len(body)} bytes)")
    print(f"sha256: {digest.hex()}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
