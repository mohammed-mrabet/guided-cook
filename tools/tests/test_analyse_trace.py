import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import analyse_trace as at  # noqa: E402

TRACE = """t_s,etape,etat,puissance,temperature_c
0.1,chauffe,en cours,9,20.0
0.2,chauffe,en cours,9,21.0
0.3,garde,en cours,0,22.0
0.4,garde,en cours,0,21.5
0.5,,terminée,0,21.0
"""


def test_decoupe_par_etape(tmp_path):
    f = tmp_path / "t.csv"
    f.write_text(TRACE, encoding="utf-8")
    _, etapes = at.lire(f)
    assert [e.nom for e in etapes] == ["chauffe", "garde"]
    assert etapes[0].temperatures == [20.0, 21.0]
    assert max(etapes[1].temperatures) == 22.0


def test_energie(tmp_path):
    f = tmp_path / "t.csv"
    f.write_text(TRACE, encoding="utf-8")
    _, etapes = at.lire(f)
    # 2 pas de 0,1 s à 2 300 W
    assert etapes[0].energie_wh(2300, 0.1) == pytest.approx(2 * 0.1 * 2300 / 3600)
    assert etapes[1].energie_wh(2300, 0.1) == 0


def test_trace_vide(tmp_path):
    f = tmp_path / "t.csv"
    f.write_text("t_s,etape,etat,puissance,temperature_c\n", encoding="utf-8")
    with pytest.raises(ValueError):
        at.lire(f)
