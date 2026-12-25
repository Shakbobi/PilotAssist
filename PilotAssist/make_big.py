"""Packs the feature's art into PilotAssist.big, loaded with the game's -mod switch."""
import os, struct
HERE = os.path.dirname(os.path.abspath(__file__))
files = [
    ("Art\\Textures\\SNSplitStrike.tga", os.path.join(HERE, "SNSplitStrike.tga")),
    ("Data\\INI\\MappedImages\\HandCreated\\SplitStrikeImages.ini", os.path.join(HERE, "SplitStrikeImages.ini")),
]
datas = [open(p, "rb").read() for _, p in files]
header = 16 + sum(8 + len(n) + 1 for n, _ in files)
off = header
entries = b""
for (n, _), d in zip(files, datas):
    entries += struct.pack(">II", off, len(d)) + n.encode("latin1") + b"\0"
    off += len(d)
out = b"BIGF" + struct.pack("<I", off) + struct.pack(">II", len(files), header) + entries + b"".join(datas)
open(os.path.join(HERE, "PilotAssist.big"), "wb").write(out)
print("PilotAssist.big", len(out), "bytes")
