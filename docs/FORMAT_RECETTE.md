# Format des recettes (JSON)

```json
{
  "id": "pates-al-dente", "name": "Pâtes al dente", "version": 1, "zone": 0,
  "steps": [
    { "id": "ebullition", "label": "Porter l'eau à ébullition", "type": "heat_until",
      "power": 9, "target_temp_c": 99, "timeout_s": 1200 }
  ]
}
```

| Champ | Obligatoire | Contrainte |
|---|---|---|
| `id`, `name` | oui | texte non vide |
| `version` | non | entier 1 à 1000 (1 par défaut) |
| `zone` | non | entier 0 à 3 (0 par défaut) |
| `steps` | oui | liste non vide ; `id` unique dans la recette |

| Type d'étape | Comportement | Champs obligatoires |
|---|---|---|
| `heat_until` | chauffe à `power` jusqu'à `target_temp_c` ; abandon si `timeout_s` est dépassé | `power` > 0, `target_temp_c`, `timeout_s` |
| `hold` | garde `power` pendant `duration_s` | `power`, `duration_s` |
| `regulate` | maintient `target_temp_c` ± `hysteresis_c` (2 par défaut) pendant `duration_s`, `power` au plus | `power` > 0, `target_temp_c`, `duration_s` |
| `wait_user` | affiche `prompt`, garde `power`, attend la validation ; abandon après `timeout_s` (10 min par défaut) | `power`, `prompt` |

Limites : `power` 0 à 9, températures 20 à 250 °C, durées 1 s à 6 h.
Le chargeur signale **toutes** les erreurs d'un fichier avec leur emplacement :

```
$ guided_cook --check mauvaise.json
ERREUR  mauvaise.json : recette invalide (3 erreurs)
  - steps[0].power : valeur 12 hors de l'intervalle [0, 9]
  - steps[1].id : identifiant « a » en double
  - steps[1].type : type inconnu « fry »
```
