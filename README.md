# GuidedCook – Assistant de cuisson guidée pour plaque à induction

[![CI](https://github.com/mohammed-mrabet/guided-cook/actions/workflows/ci.yml/badge.svg)](https://github.com/mohammed-mrabet/guided-cook/actions/workflows/ci.yml)
![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white)
![CMake](https://img.shields.io/badge/CMake-presets-064F8C?logo=cmake&logoColor=white)
![GoogleTest](https://img.shields.io/badge/GoogleTest-GMock-4285F4)
![Raspberry Pi](https://img.shields.io/badge/Raspberry%20Pi-aarch64-A22846?logo=raspberrypi&logoColor=white)
![Licence MIT](https://img.shields.io/badge/licence-MIT-green)

**Logiciel embarqué en C++17 pour Linux (Raspberry Pi) qui guide une cuisson pas à pas sur une plaque à induction :** des recettes décrites en JSON, un moteur d'exécution (étapes, minuteries, actions de l'utilisateur, régulation de température), une couche d'entrées / sorties avec une plaque simulée, une carte de puissance en **UART** ou sur bus **CAN**, et des règles de sûreté testées.

![Température et puissance pendant la recette de pâtes (simulation)](docs/courbe_pates.png)

## Ce que fait le logiciel

```
$ guided_cook --recipe recipes/pates.json --speed 60
▶ Porter l'eau à ébullition
  puissance 9
  07:00  97.1 °C  puissance 9
▶ Ajouter les pâtes
  ❯ Salez l'eau, ajoutez 250 g de pâtes, puis validez  [tapez ok]
ok
▶ Cuisson à frémissement
  ...
✔ « Pâtes al dente » est prête.
```

- **Recettes en JSON** ([format](docs/FORMAT_RECETTE.md)) : 4 types d'étapes. `heat_until` chauffe jusqu'à une température, `hold` garde une puissance pendant une durée, `regulate` maintient une température par hystérésis et `wait_user` attend une action. Le chargeur signale **toutes** les erreurs avec leur emplacement (`steps[1].power : valeur 12 hors de l'intervalle [0, 9]`).
- **Moteur d'exécution** : une machine à états appelée à 10 Hz gère les minuteries, la pause et la reprise, la validation par l'utilisateur et la publication d'événements.
- **Couche d'entrées / sorties** : une seule interface `IPowerStage`, avec trois implémentations interchangeables :
  - **plaque simulée** : modèle thermique, eau plafonnée à 100 °C, injection de pannes ;
  - **UART** : protocole à trames avec CRC-8, POSIX `termios` ;
  - **CAN** : SocketCAN.
- **Sûreté sur deux niveaux** : le moteur coupe la puissance en fin de recette, en pause, si la casserole est retirée, en cas de surchauffe ou si la communication est perdue. La carte simulée a son propre **chien de garde**.
- **Commandes** au clavier pendant la cuisson (`ok`, `pause`, `reprise`, `stop`), via un fil dédié et une file de messages.
- **Trace CSV** de la cuisson et outil **Python** d'analyse : durée, température et énergie de chaque étape, avec la courbe.

L'architecture, la machine à états et les protocoles sont décrits dans [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Tests

| Niveau | Outils | Contenu |
|---|---|---|
| Unitaire | GoogleTest, **GMock** | chargeur JSON (cas valides et toutes les erreurs) ; moteur avec une plaque simulée par mock (consignes, minuteries exactes au dixième de seconde, hystérésis, pause, casserole retirée, surchauffe, carte muette, renvoi de consigne) ; protocole UART (CRC de référence, resynchronisation) ; codec CAN ; modèle thermique ; bus d'événements multi-fils |
| Intégration | GoogleTest | les 3 recettes livrées exécutées en entier sur la plaque simulée, avec pannes injectées ; **chaîne UART complète** (moteur → `termios` → pseudo-terminal → émulateur de carte) ; **SocketCAN** sur l'interface virtuelle `vcan0` |
| Robustesse | sanitizers | **AddressSanitizer + UBSan** et **ThreadSanitizer** sur toute la suite |
| Qualité des tests | [test de mutation](tools/mutation_test.py) | 8 erreurs introduites volontairement (keep-alive supprimé, hystérésis faussée, temps de pause compté, abandon sans coupure, polynôme CRC, signe de la température, chien de garde, doublon d'identifiant) : **toutes détectées** |

Au total, 58 tests (59 cas avec les tests paramétrés). Avec `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror`, le code compile sans avertissement sous GCC 13 et Clang 18.

## Compiler et lancer

Prérequis : CMake 3.25+ (presets), Ninja, GCC ou Clang avec C++17. GoogleTest et nlohmann/json sont téléchargés automatiquement, ou fournis par **Conan**.

```bash
cmake --preset dev && cmake --build --preset dev && ctest --preset dev

./build/guided_cook --recipe recipes/pates.json                        # temps réel
./build/guided_cook --recipe recipes/pates.json --speed 60 --auto      # simulation accélérée
./build/guided_cook --recipe recipes/riz.json --backend uart-sim       # via UART (pseudo-terminal)
./build/guided_cook --recipe recipes/riz.json --backend uart:/dev/ttyAMA0
./build/guided_cook --recipe recipes/riz.json --backend can:can0
./build/guided_cook --check recipes/*.json

./build/guided_cook --recipe recipes/pates.json --speed 200 --auto --trace trace.csv
python3 tools/analyse_trace.py trace.csv --png courbe.png
```

**Raspberry Pi** (compilation croisée aarch64) :

```bash
sudo apt install g++-aarch64-linux-gnu qemu-user
cmake --preset rpi && cmake --build --preset rpi
ctest --preset rpi            # tests exécutés sous QEMU
scp build-rpi/guided_cook pi@raspberrypi.local:~
```

**Conan 2** : voir [conanfile.txt](conanfile.txt). Autres presets : `asan`, `tsan`, `release`.

## Intégration continue

GitHub Actions lance plusieurs jobs :
- tests avec **GCC**, **Clang**, **ASan + UBSan** et **ThreadSanitizer**, sur une interface `vcan0` créée dans le job ;
- **compilation croisée aarch64** et tests sous **QEMU** ;
- build avec les dépendances **Conan** ;
- **test de mutation** ;
- démonstration complète en UART, avec l'analyse de la trace et la courbe publiées comme artefacts.

## Limites et suite

- Pas encore exécuté sur une vraie carte de puissance : l'UART est testé sur pseudo-terminal, le CAN sur `vcan0`, la plaque par un modèle thermique simplifié.
- Pistes de suite : interface graphique sur écran tactile, plusieurs zones en parallèle, recettes avec branches (selon la quantité), service systemd sur le Raspberry Pi.

---

Projet personnel, conçu avec l'aide d'un assistant IA (Claude, Anthropic). Licence MIT.
