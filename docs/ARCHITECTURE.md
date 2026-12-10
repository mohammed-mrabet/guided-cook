# Architecture

```mermaid
flowchart LR
    subgraph Application
        CLI[guided_cook<br/>boucle de contrôle 10 Hz]
        IN[fil clavier] -- MessageQueue --> CLI
    end
    subgraph Domaine
        CFG[RecipeLoader<br/>JSON → Recipe] --> ENG
        ENG[RecipeEngine<br/>machine à états]
        BUS[EventBus]
        ENG -- événements --> BUS
        BUS --> CLI
    end
    subgraph "Couche d'entrées / sorties (IPowerStage)"
        SIM[SimulatedPowerStage<br/>modèle thermique]
        UART[UartPowerStage<br/>trames + CRC-8]
        CAN[CanPowerStage<br/>SocketCAN]
    end
    CLI --> ENG
    ENG --> SIM
    ENG --> UART
    ENG --> CAN
    UART -- termios --> PTY[(pseudo-terminal<br/>ou /dev/ttyAMA0)] --> EMU[UartBoardEmulator] --> SIM
    CAN -- vcan0 / can0 --> BOARD[(carte de puissance)]
```

## Couches

| Couche | Rôle | Fichiers |
|---|---|---|
| Configuration | lire et valider les recettes JSON, avec toutes les erreurs localisées | `config/` |
| Domaine | exécuter la recette : étapes, minuteries, interactions, règles de sûreté | `core/recipe_engine` |
| Services | événements (publication / abonnement) et file de commandes entre fils | `core/event_bus`, `core/message_queue` |
| Entrées / sorties | une seule interface `IPowerStage`, trois implémentations interchangeables | `hal/` |
| Application | boucle de contrôle, choix du matériel, affichage, trace CSV | `app/main.cpp` |

Le moteur ne connaît ni le JSON, ni l'UART, ni le CAN, ni l'heure système : il reçoit une recette,
une `IPowerStage` et une `IClock`. C'est ce qui le rend testable avec des mocks GMock et une horloge manuelle.

## Machine à états du moteur

```mermaid
stateDiagram-v2
    [*] --> EnCours: start
    EnCours --> AttenteUtilisateur: étape wait_user
    AttenteUtilisateur --> EnCours: confirm
    EnCours --> Pause: pause / casserole retirée
    AttenteUtilisateur --> Pause: pause / casserole retirée
    Pause --> EnCours: reprise / casserole reposée
    EnCours --> Terminee: dernière étape finie
    EnCours --> Abandonnee: surchauffe, carte muette, délai dépassé
    Pause --> Abandonnee: casserole absente > 60 s
    AttenteUtilisateur --> Abandonnee: pas de réponse
```

## Sûreté (deux niveaux)

| Situation | Moteur (contrôleur) | Carte de puissance |
|---|---|---|
| Fin, abandon, pause | puissance remise à 0 | — |
| Casserole retirée | pause, reprise automatique, abandon après 60 s | l'induction ne chauffe pas sans récipient |
| Surchauffe | abandon immédiat | signale le défaut |
| Communication perdue | abandon après 2 s | **chien de garde** : coupe la zone sans consigne depuis 2 s |
| Commandes | consigne renvoyée chaque seconde | — |

Chaque ligne est couverte par un test unitaire (mock) et, pour les pannes, par un test d'intégration
sur la plaque simulée.

## Protocoles

**UART** (`hal/protocol.hpp`) : `0xA5 | commande | longueur | données | CRC-8 (poly 0x07)`.
Requête / réponse avec délai de 100 ms et une nouvelle tentative. Le décodeur lit le flux octet par octet
et se resynchronise après une trame corrompue.

| Commande | Données | Réponse |
|---|---|---|
| `0x01` SET_POWER | zone, niveau | `0x81` ACK zone, niveau |
| `0x02` GET_STATUS | zone | `0x82` STATUS zone, température (int16, 1/10 °C, big-endian), drapeaux |

**CAN** (`hal/can.hpp`) : `0x200 + zone` consigne (1 octet) ; `0x280 + zone` état diffusé par la carte
toutes les 100 ms (température int16 + drapeaux). Un état plus vieux que 500 ms est considéré perdu.
