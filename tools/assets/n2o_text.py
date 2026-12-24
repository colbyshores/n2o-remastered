"""The game's words (LANG\\ELANG.TXT) as the pack entry text/english (FORMATS.md, section 6)."""
import struct

import n2o_tubes

FILE = ("LANG", "ELANG.TXT")
NEEDED = (101, 122, 321, 601, 701, 1001)        # one line of every group the menus use
HEADER, LINE = struct.Struct("<I"), struct.Struct("<II")
SPACES = b" \t\r\n"


def read_disc(disc):
    """The file from a raw disc image; n2o_tubes reads only the top folder."""
    with open(n2o_tubes.data_track(disc), "rb") as image:
        def extent(record):
            first, size = struct.unpack_from("<I", record, 2)[0], struct.unpack_from("<I", record, 10)[0]
            out = b""
            for sector in range(first, first + (size + n2o_tubes.USER_LEN - 1) // n2o_tubes.USER_LEN):
                image.seek(sector * n2o_tubes.SECTOR + n2o_tubes.USER_OFS)
                out += image.read(n2o_tubes.USER_LEN)
            return out[:size]
        image.seek(16 * n2o_tubes.SECTOR + n2o_tubes.USER_OFS + 156)
        record = image.read(34)                 # of the top folder
        for name in FILE:
            record = find(extent(record), name)
        return extent(record)


def find(folder, name):
    """The directory record of `name`; a file's name ends in ;1."""
    at = 0
    while at < len(folder):
        if not folder[at]:                      # records never span sectors
            at = (at // n2o_tubes.USER_LEN + 1) * n2o_tubes.USER_LEN
            continue
        if folder[at + 33:at + 33 + folder[at + 32]].split(b";")[0] == name.encode():
            return folder[at:at + folder[at]]
        at += folder[at]
    raise ValueError(f"no {name} on the disc")


def parse(data):
    """{number: bytes}, read as the game's loader does (func_8006F644): `ENG00101 "words"`, comments after `;`,
    the end at a `-` or a NUL. Strings may hold line breaks; tabs count as spaces and only one space in a row is kept."""
    lines, at = {}, 0
    while at < len(data) and data[at:at + 1] not in (b"-", b"\0"):
        c = data[at:at + 1]
        if c in SPACES and c:
            at += 1
            continue
        if c == b";":
            at = data.find(b"\n", at)
            if at < 0:
                break
            continue
        first = data.find(b'"', at)
        last = data.find(b'"', first + 1)
        digits = data[at + 3:first].strip(SPACES)
        if first < 0 or last < 0 or not digits.isdigit():
            raise ValueError(f"not a line of text at byte {at}: {data[at:at + 20]!r}")
        words = data[first + 1:last].replace(b"\t", b" ").replace(b"\r", b"")
        while b"  " in words:
            words = words.replace(b"  ", b" ")
        lines[int(digits)] = words
        at = last + 1
    return lines


def build(data):
    """u32 count; count x (u32 number, u32 offset from the start of the entry), by number; the strings, each ended by a
    NUL. One byte a letter (Latin-1)."""
    lines = parse(data)
    for number in NEEDED:
        if number not in lines:
            raise ValueError(f"ELANG.TXT has no line {number}")
    at, table, words = HEADER.size + LINE.size * len(lines), b"", b""
    for number in sorted(lines):
        table += LINE.pack(number, at + len(words))
        words += lines[number] + b"\0"
    return HEADER.pack(len(lines)) + table + words


def check(blob):
    """Raises ValueError unless n2o_text can read it."""
    count = HEADER.unpack_from(blob)[0]
    lines = [LINE.unpack_from(blob, HEADER.size + i * LINE.size) for i in range(count)]
    numbers = [n for n, _ in lines]
    if numbers != sorted(set(numbers)) or not set(NEEDED) <= set(numbers) or blob[-1:] != b"\0":
        raise ValueError("bad table of lines")
    if any(not HEADER.size + count * LINE.size <= at < len(blob) for _, at in lines):
        raise ValueError("a line lies outside the entry")


def entries(disc):
    return {"text/english": build(read_disc(disc))}
