#!/usr/bin/env python3
"""Writes fallout4/interface/magelightfocus.swf: an empty ActionScript 3 movie for the engine menu UI mode opens.

Fallout 4's menus are ActionScript 3; ../interface/magelightfocus.swf, Skyrim's, is a version 6 movie. The stage
rectangle, frame rate and frame count are that file's.
"""
import struct
from pathlib import Path

HERE = Path(__file__).resolve().parent
skyrim = (HERE.parent.parent / "interface" / "magelightfocus.swf").read_bytes()
assert skyrim[:3] == b"FWS" and len(skyrim) == 25, "the Skyrim movie is not the 25-byte file this was written against"
stage_rate_frames = skyrim[8:21]   # RECT, frame rate, frame count

file_attributes = struct.pack("<HI", (69 << 6) | 4, 0x08)   # ActionScript3
show_frame = struct.pack("<H", 1 << 6)
end = struct.pack("<H", 0)
body = stage_rate_frames + file_attributes + show_frame + end
out = HERE.parent / "interface" / "magelightfocus.swf"
out.write_bytes(b"FWS" + bytes([10]) + struct.pack("<I", 8 + len(body)) + body)
print(f"{out}: {8 + len(body)} bytes")
