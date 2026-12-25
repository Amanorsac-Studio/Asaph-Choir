"""Key/scale system (PROJECT_BRIEF.md §2.1, §5.4)."""

from .pitch import parse_pc

MODES = {
    "major": (0, 2, 4, 5, 7, 9, 11),
    "minor": (0, 2, 3, 5, 7, 8, 10),
    "dorian": (0, 2, 3, 5, 7, 9, 10),
    "mixolydian": (0, 2, 4, 5, 7, 9, 10),
}


class Key:
    def __init__(self, tonic: str, mode: str = "major"):
        mode = mode.lower()
        if mode not in MODES:
            raise ValueError(f"unsupported mode: {mode!r} (have {sorted(MODES)})")
        self.tonic_pc = parse_pc(tonic)
        self.mode = mode
        self.scale_pcs = frozenset((self.tonic_pc + d) % 12 for d in MODES[mode])

    def contains(self, midi: int) -> bool:
        return midi % 12 in self.scale_pcs

    def snap(self, midi: int) -> int:
        """Nearest scale note; ties resolve downward (deterministic)."""
        if self.contains(midi):
            return midi
        for d in range(1, 7):
            if self.contains(midi - d):
                return midi - d
            if self.contains(midi + d):
                return midi + d
        raise AssertionError("unreachable: every scale has a note within a tritone")

    def degree_of(self, midi: int):
        """0-based scale degree of a pitch, or None if non-diatonic."""
        rel = (midi - self.tonic_pc) % 12
        degs = MODES[self.mode]
        return degs.index(rel) if rel in degs else None
