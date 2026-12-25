"""Pitch helpers: note-name <-> MIDI, pitch classes."""

NOTE_TO_PC = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
PC_TO_NAME_SHARP = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
PC_TO_NAME_FLAT = ["C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"]


def parse_pc(name: str) -> int:
    """'Bb' -> 10, 'F#' -> 6. Raises ValueError on garbage."""
    name = name.strip()
    if not name or name[0].upper() not in NOTE_TO_PC:
        raise ValueError(f"bad note name: {name!r}")
    pc = NOTE_TO_PC[name[0].upper()]
    for ch in name[1:]:
        if ch in ("#", "♯"):
            pc += 1
        elif ch in ("b", "♭"):
            pc -= 1
        else:
            raise ValueError(f"bad accidental in note name: {name!r}")
    return pc % 12


def parse_note(name: str) -> int:
    """'A4' -> 69, 'Bb3' -> 58. Octave uses scientific pitch notation (C4=60)."""
    i = len(name)
    while i > 0 and (name[i - 1].isdigit() or name[i - 1] == "-"):
        i -= 1
    pc_part, oct_part = name[:i], name[i:]
    if not oct_part:
        raise ValueError(f"missing octave: {name!r}")
    return parse_pc(pc_part) + (int(oct_part) + 1) * 12


def midi_to_name(midi: int, flats: bool = True) -> str:
    table = PC_TO_NAME_FLAT if flats else PC_TO_NAME_SHARP
    return f"{table[midi % 12]}{midi // 12 - 1}"
