import pytest

from asaphlab.g2p.inventory import INVENTORY, validate, is_vowel
from asaphlab.g2p.english import g2p_word
from asaphlab.g2p.twi import g2p_word_twi
from asaphlab.g2p.distribute import distribute


def test_inventory_sane():
    assert "KY" in INVENTORY and "TW" in INVENTORY, "Twi consonants are first-class"
    assert is_vowel("AA") and not is_vowel("KY")
    assert validate(["AA", "KY", "ZZZ"]) == ["ZZZ"]


def test_lexicon_words_are_in_inventory():
    for word in ("amazing", "hallelujah", "hosanna", "onyame"):
        for syll in g2p_word(word):
            assert validate(syll) == [], f"{word}: {syll}"
            assert sum(1 for p in syll if is_vowel(p)) >= 1


def test_g2p_known_word():
    assert g2p_word("grace") == [["G", "R", "EY", "S"]]
    assert len(g2p_word("amazing")) == 3


def test_g2p_fallback_unknown_word():
    sylls = g2p_word("shackalacka")
    assert sylls, "fallback must produce something"
    for s in sylls:
        assert validate(s) == []


def test_twi_rules():
    assert g2p_word_twi("twi") == [["TW", "IX"]]
    assert g2p_word_twi("dwom") == [["DW", "OO", "M"]]
    sylls = g2p_word_twi("kyerɛ")
    flat = [p for s in sylls for p in s]
    assert flat[0] == "KY" and "EH" in flat
    for s in sylls:
        assert validate(s) == []


def test_distribute_basic():
    out = distribute("amazing grace", 4)
    assert len(out) == 4
    assert out[0]["syllable"].startswith("amazing")
    assert out[3]["syllable"] == "grace"
    assert not any(o["melisma"] for o in out)


def test_distribute_melisma_dash():
    out = distribute("grace - -", 3)
    assert out[0]["phonemes"] == ["G", "R", "EY", "S"]
    assert out[1]["melisma"] and out[1]["phonemes"] == ["EY"], "melisma spreads the vowel"
    assert out[2]["melisma"]


def test_distribute_pads_tail_with_melisma():
    out = distribute("me", 3)
    assert out[1]["melisma"] and out[2]["melisma"]


def test_distribute_plus_joins():
    out = distribute("the+lord", 1)
    assert len(out) == 1
    phs = out[0]["phonemes"]
    assert "DH" in phs and "L" in phs


def test_distribute_too_many_syllables_raises():
    with pytest.raises(ValueError):
        distribute("hallelujah", 2)
