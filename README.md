# nxChatGPT — ChatGPT sur Nintendo Switch (site de chat, sans clé API)

**ChatGPT 1.0.1** est une application homebrew pour Nintendo Switch.
Elle ouvre le site de chat **ChatGPT** (`https://chatgpt.com/`) dans le **navigateur intégré de la console**
(applet Web du système, lancé avec l'API `web.h` de libnx).

**Aucune clé API n'est demandée, stockée ou embarquée.** Il faut simplement une connexion Internet
et un compte ChatGPT, comme sur le site.

![Icône de l'application](assets/icon.jpg)

## Ce qui change en 1.0.1

La version 1.0.0 était un client natif qui parlait à une API compatible OpenAI : il fallait saisir une clé API
dans l'écran Paramètres.

La version **1.0.1** fait beaucoup plus simple : elle n'utilise plus d'API. Au lancement, elle affiche un écran
d'accueil natif puis ouvre **chatgpt.com** dans le navigateur de la Switch. Le reste (conversations, compte,
historique) est géré par le site lui-même.

## Fonctionnement

1. Lance **ChatGPT** depuis le Homebrew Menu.
2. L'écran d'accueil s'affiche, puis le navigateur intégré s'ouvre sur `https://chatgpt.com/`.
3. Connecte-toi avec ton compte ChatGPT (même page de connexion que sur le site).
4. Pour revenir à l'écran d'accueil, ferme le navigateur (bouton **X** ou **B** du navigateur système).
5. Appuie sur **A** pour rouvrir ChatGPT, ou sur **B** / **+** pour quitter l'application.

## Commandes

| Bouton | Action (écran d'accueil) |
| --- | --- |
| **A** | Ouvrir ChatGPT dans le navigateur intégré |
| **B** ou **+** | Quitter l'application et revenir au Homebrew Menu |

Pendant que le site est affiché, la navigation se fait avec le navigateur de la console (boutons, tactile en
mode portable, clavier virtuel de la Switch pour la saisie).

## Installation sur la Switch

Prérequis : une Nintendo Switch avec **Atmosphère** (CFW) et le **Homebrew Menu** (`hbmenu`), une carte SD et
une connexion Wi-Fi.

1. Télécharger `ChatGPT.nro` depuis la page [Releases](../../releases) (release `1.0.1`).
2. Copier `ChatGPT.nro` dans `/switch/` sur la carte SD (chemin final : `sdmc:/switch/ChatGPT.nro`).
3. Lancer le Homebrew Menu, sélectionner **ChatGPT** (icône et nom issus du NACP), puis **A**.
4. La console doit être connectée à Internet. Si le navigateur affiche une erreur, vérifie la connexion
   et la date/heure de la console (certificats HTTPS).

L'application apparaît sous le nom **ChatGPT**, version **1.0.1**, avec l'icône `assets/icon.jpg` (256 × 256).

## Compilation

Prérequis : devkitPro avec `devkitA64`, `libnx`, et les paquets `switch-sdl2`, `switch-sdl2_ttf`,
`switch-freetype`, `switch-harfbuzz`, `switch-libpng`, `switch-bzip2`, `switch-curl`, `switch-mbedtls`,
`switch-zlib` (nécessaires à la couche de rendu et au cœur conservé du projet).
L'image Docker officielle `devkitpro/devkita64` contient tout le nécessaire.

```bash
# Avec Docker (recommandé)
docker run --rm -v "$PWD":/src -w /src devkitpro/devkita64:latest make -j"$(nproc)"
# Résultat : ChatGPT.nro et ChatGPT.nacp à la racine
```

Ou avec devkitPro installé localement (`DEVKITPRO` défini) :

```bash
make -j"$(nproc)"
```

Tests unitaires du cœur portable (sur votre PC, sans Switch) :

```bash
./tests/run_tests.sh
```

Le binaire produit est un **NRO** complet : en-tête `NRO0`, NACP (nom « ChatGPT », auteur, version 1.0.1, icône),
et une image **romfs** intégrée contenant les polices DejaVu.

## GitHub Actions et release

Workflow : [`.github/workflows/build.yml`](.github/workflows/build.yml).

- **À chaque push sur `main` / pull request / manuel** : tests unitaires du cœur (hôte), compilation dans le
  conteneur `devkitpro/devkita64`, vérification de l'en-tête `NRO0`, publication de l'artefact `ChatGPT-nro`.
- **À chaque tag de version** (par exemple `1.0.1`) : création ou mise à jour automatique de la release GitHub
  avec le titre `ChatGPT <tag>` et le fichier `ChatGPT.nro` en asset.

Créer une nouvelle release :

```bash
git tag 1.0.1
git push origin 1.0.1
```

## Comment le site est ouvert

- `platform::openWebPage(url)` (dans `source/platform.cpp`) appelle `webPageCreate()`, autorise les URL
  `http://` et `https://` avec `webConfigSetWhitelist()`, puis lance l'applet Web avec `webConfigShow()`
  (bloquant jusqu'à la fermeture du navigateur).
- La liste blanche couvre aussi les pages de connexion du site (OpenAI, fournisseurs d'identité).
- Aucun secret n'est utilisé : ni clé API, ni identifiant, ni `prod.keys`.

## Limites connues

- **Le rendu du site dépend du navigateur de la console.** Le moteur de l'applet Web de la Switch est ancien
  (WebKit figé par le firmware) et a peu de mémoire. Un site moderne et lourd comme `chatgpt.com` peut mal
  s'afficher, être lent, ou être refusé (vérification anti-robot, navigateur non pris en charge). Dans ce cas
  l'application ne peut pas contourner la limite : elle affiche simplement le site dans le navigateur système.
- **Connexion Internet obligatoire** : sans Wi-Fi actif, le navigateur affiche une erreur et l'écran d'accueil
  propose de réessayer avec **A**.
- **Pas de test sur console réelle** : aucun matériel ni émulateur Switch n'est disponible dans cet
  environnement. Le lancement de l'applet Web sous Homebrew Menu, le rendu du site et la connexion au compte
  n'ont pas pu être exécutés.
- Pas de fichier NSP fourni : le NRO se lance depuis le Homebrew Menu. Le dossier `docs/` contient le site web
  qui convertit un NRO en NSP dans le navigateur (avec ses propres clés `prod.keys`).

## Tests et état de vérification

### Vérifié pendant le développement

- Compilation complète avec devkitA64 (GCC 15.2.0), libnx, SDL2, SDL2_ttf : `ChatGPT.elf`, `ChatGPT.nacp`
  et `ChatGPT.nro` générés sans erreur.
- NRO contrôlé : magie `NRO0` à l'offset 0x10, NACP « ChatGPT » / « 1.0.1 », romfs embarquée (polices).
- Tests unitaires hôtes (`tests/run_tests.sh`) : 100 % réussis (cœur portable conservé : JSON, stockage,
  mise en page).
- Le code de l'appel à l'applet Web suit l'exemple officiel `switch-examples/applet/libapplets/web`.

### Non vérifiable sans console

- lancement du NRO depuis le Homebrew Menu et chargement de la romfs ;
- ouverture effective de l'applet Web (`webPageCreate` / `webConfigSetWhitelist` / `webConfigShow`) ;
- affichage de `chatgpt.com` dans le navigateur de la Switch et connexion au compte ChatGPT ;
- retour à l'écran d'accueil après fermeture du navigateur, puis réouverture avec **A** ;
- comportement sur les différentes versions de firmware.

## Architecture du projet

```
.
├── Makefile                     # Build devkitPro (NRO + NACP + romfs)
├── assets/icon.jpg              # Icône 256×256 (source : https://files.harcestop.com/chatgpt.jpg)
├── romfs/fonts/                 # DejaVu Sans (Regular, Bold, Oblique, Mono) + licence
├── source/
│   ├── main.cpp                 # Point d'entrée Switch, boucle principale
│   ├── app.hpp / app.cpp        # Écran d'accueil natif (logo, bouton A, état, erreurs)
│   ├── platform.hpp / .cpp      # libnx : stockage, applet Web, manettes
│   ├── render.hpp / render.cpp  # SDL2 : formes arrondies, texte, cache LRU
│   └── core/                    # Cœur portable conservé (JSON, stockage, mise en page) + tests hôtes
├── tests/                       # Tests unitaires du cœur portable
├── docs/                        # Site de conversion NRO → NSP (GitHub Pages)
├── .github/workflows/build.yml  # CI : tests, build NRO, release automatique
└── LICENSE
```

- **Aucune donnée sensible dans le dépôt** : pas de clé API, pas de `prod.keys`, pas de secret.

## Licences

- Code de nxChatGPT : licence MIT (voir [`LICENSE`](LICENSE)).
- Polices DejaVu : voir `romfs/fonts/DejaVu-LICENSE.txt`.
- Icône : fournie par le demandeur du projet (`https://files.harcestop.com/chatgpt.jpg`), redimensionnée en 256 × 256.
- SDL2, SDL2_ttf, FreeType, libcurl, mbedTLS, libnx : licences respectives de ces projets.
