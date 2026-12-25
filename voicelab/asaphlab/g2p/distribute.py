"""Syllable -> note distribution (PROJECT_BRIEF.md §2.1, §5.3).

Lyric syntax: whitespace separates note tokens; '-' continues the previous
syllable across this note (melisma, vowel spreads); '+' inside a token joins
words onto one note. Deterministic: token i binds to note i.
"""

from .english import g2p_word
from .twi import g2p_word_twi


def tokenize_lyric(lyric: str):
    return lyric.split()


def distribute(lyric: str, n_notes: int, language: str = "en", custom: dict | None = None,
               held=None):
    """`held` optionally marks notes (list of bool) that always continue the
    previous syllable, e.g. the tail of a split note; they consume no token.

    Returns a list of length n_notes. Each entry:
       {"syllable": str, "phonemes": [..], "melisma": bool}
    Extra notes beyond the tokens become melisma continuations of the last
    syllable; extra tokens raise ValueError (the UI shows this as a warning).
    """
    g2p = (lambda w: g2p_word_twi(w)) if language == "twi" else (lambda w: g2p_word(w, custom))
    tokens = tokenize_lyric(lyric)

    # Expand words into per-syllable entries; '-' inserts a melisma hold and
    # '+' joins whole words onto a single note.
    queue = []   # (syllable_text, phonemes, melisma)
    for tok in tokens:
        if tok == "-":
            queue.append(("-", None, True))
        elif "+" in tok:
            merged = [p for w in tok.split("+") for s in g2p(w) for p in s]
            queue.append((tok, merged, False))
        else:
            sylls = g2p(tok)
            if not sylls:
                queue.append((tok, [], False))
            for j, s in enumerate(sylls):
                text = tok if len(sylls) == 1 else f"{tok}[{j + 1}]"
                queue.append((text, s, False))

    held = held or [False] * n_notes
    if len(queue) > n_notes - sum(held):
        raise ValueError(f"{len(queue)} syllables for {n_notes - sum(held)} notes")
    for i, h in enumerate(held):
        if h:
            queue.insert(min(i, len(queue)), ("-", None, True))

    out, last = [], None
    for i in range(n_notes):
        if i < len(queue):
            text, phs, mel = queue[i]
            if mel:
                out.append({"syllable": "-", "phonemes": _vowel_only(last), "melisma": True})
            else:
                out.append({"syllable": text, "phonemes": phs, "melisma": False})
                last = phs
        else:
            out.append({"syllable": "-", "phonemes": _vowel_only(last), "melisma": True})
    return out


def _vowel_only(phonemes):
    """Melisma continuation carries only the sustained vowel of the previous syllable."""
    from .inventory import is_vowel
    if not phonemes:
        return []
    vowels = [p for p in phonemes if is_vowel(p)]
    return [vowels[-1]] if vowels else []
