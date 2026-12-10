"""Analyse d'une trace de cuisson produite par `guided_cook --trace trace.csv`.

Affiche, pour chaque étape : durée, températures min / max, puissance moyenne et
énergie estimée. Avec --png, trace la courbe température / puissance (matplotlib).

Usage : python3 tools/analyse_trace.py trace.csv [--png courbe.png] [--puissance-max-w 2300]
"""
from __future__ import annotations

import argparse
import csv
from dataclasses import dataclass, field
from pathlib import Path


@dataclass
class Etape:
    nom: str
    debut: float
    fin: float = 0.0
    temperatures: list[float] = field(default_factory=list)
    puissances: list[int] = field(default_factory=list)

    @property
    def duree(self) -> float:
        return self.fin - self.debut

    def energie_wh(self, puissance_max_w: float, pas_s: float) -> float:
        return sum(p / 9 * puissance_max_w * pas_s for p in self.puissances) / 3600


def lire(chemin: Path) -> tuple[list[dict], list[Etape]]:
    with chemin.open(encoding="utf-8") as f:
        lignes = list(csv.DictReader(f))
    if not lignes:
        raise ValueError("trace vide")
    etapes: list[Etape] = []
    for l in lignes:
        t, nom = float(l["t_s"]), l["etape"]
        if not nom:
            continue
        if not etapes or etapes[-1].nom != nom:
            etapes.append(Etape(nom, t))
        e = etapes[-1]
        e.fin = t
        e.temperatures.append(float(l["temperature_c"]))
        e.puissances.append(int(l["puissance"]))
    return lignes, etapes


def resume(etapes: list[Etape], puissance_max_w: float = 2300.0, pas_s: float = 0.1) -> str:
    lignes = [f"{'étape':<14}{'durée':>9}{'T min':>8}{'T max':>8}{'P moy':>7}{'énergie':>10}"]
    total = 0.0
    for e in etapes:
        wh = e.energie_wh(puissance_max_w, pas_s)
        total += wh
        lignes.append(f"{e.nom:<14}{e.duree / 60:>7.1f} m{min(e.temperatures):>7.1f}°{max(e.temperatures):>7.1f}°"
                      f"{sum(e.puissances) / len(e.puissances):>7.1f}{wh:>8.0f} Wh")
    lignes.append(f"{'total':<14}{(etapes[-1].fin - etapes[0].debut) / 60:>7.1f} m{'':>23}{total:>8.0f} Wh")
    return "\n".join(lignes)


def tracer(lignes: list[dict], sortie: Path) -> None:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    t = [float(l["t_s"]) / 60 for l in lignes]
    fig, ax1 = plt.subplots(figsize=(9, 4))
    ax1.plot(t, [float(l["temperature_c"]) for l in lignes], color="#c0392b", linewidth=1.5)
    ax1.set_xlabel("temps (min)")
    ax1.set_ylabel("température (°C)")
    ax2 = ax1.twinx()
    ax2.step(t, [int(l["puissance"]) for l in lignes], color="#2c3e50", linewidth=0.8, where="post")
    ax2.set_ylabel("niveau de puissance")
    ax2.set_ylim(0, 10)
    ax1.set_title("Température et puissance commandée")
    fig.tight_layout()
    fig.savefig(sortie, dpi=120)


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("trace", type=Path)
    p.add_argument("--png", type=Path)
    p.add_argument("--puissance-max-w", type=float, default=2300.0)
    a = p.parse_args(argv)
    lignes, etapes = lire(a.trace)
    print(resume(etapes, a.puissance_max_w))
    if a.png:
        tracer(lignes, a.png)
        print(f"courbe : {a.png}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
