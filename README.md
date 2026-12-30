# nxChatGPT — ChatGPT natif pour Nintendo Switch

**ChatGPT 1.0.0** est une application homebrew **native** (C++17, libnx, SDL2, libcurl) pour Nintendo Switch.
Elle ne charge pas de navigateur et n'affiche pas le site chatgpt.com : elle parle directement à une API
compatible OpenAI (Chat Completions) et affiche une interface de conversation moderne en 1280 × 720.

![Icône de l'application](assets/icon.jpg)

## Sommaire

- [Fonctionnalités](#fonctionnalités)
- [Commandes](#commandes)
- [Installation sur la Switch](#installation-sur-la-switch)
- [Configurer l'accès à l'IA](#configurer-laccès-à-lia)
- [Stockage local](#stockage-local)
- [Compilation](#compilation)
- [GitHub Actions et release](#github-actions-et-release)
- [À propos du fichier NSP](#à-propos-du-fichier-nsp)
- [Tests et état de vérification](#tests-et-état-de-vérification)
- [Architecture du projet](#architecture-du-projet)
- [Limites connues](#limites-connues)
- [Licences](#licences)

## Fonctionnalités

- **Interface native** en C++/SDL2 : fond sombre, bulles utilisateur / assistant distinctes, avatars, typographie lisible.
- **Écrire un message** avec le **clavier virtuel officiel de la Switch** (`swkbd` de libnx) : aucun clavier physique nécessaire.
- **Envoyer / recevoir** de vraies réponses via `POST {URL de base}/chat/completions` (API OpenAI ou compatible).
- **Indicateur de génération** : bulle « … » animée pendant l'attente ; bouton d'envoi transformé en bouton d'arrêt.
- **Historique de session et persistant** : les conversations sont enregistrées sur la carte SD et rechargées au redémarrage.
- **Nouvelle conversation** (X) et **écran Historique** (−) : liste triée par date, ouverture, suppression avec confirmation.
- **Défilement** fluide des conversations (ZL/ZR, stick gauche, croix directionnelle) avec barre de défilement.
- **Écran Paramètres** (Y) : clé API, URL de base, modèle, prompt système, taille du texte.
- **Rendu Markdown léger** des réponses : titres, listes, citations, blocs de code, `code`, **gras**, *italique*.
- **Gestion des erreurs** : clé absente ou refusée (401), modèle/URL introuvable (404), quota (429), erreurs serveur (5xx),
  erreurs réseau et TLS, réponse illisible ou vide ; bouton **Réessayer** dans la conversation.
- **HTTPS vérifié** : certificats du bundle Mozilla (CA racines) fourni dans l'application, vérification TLS active.
- **Stockage local** : configuration, préférences graphiques, historique et dernière conversation active.
- **Portable et dockée** : rendu logique 1280 × 720, mis à l'échelle par SDL.

Aucune réponse n'est simulée ou préenregistrée : tout message envoyé part réellement à l'API configurée.

## Commandes

| Bouton | Écran Conversation | Écran Paramètres | Écran Historique |
| --- | --- | --- | --- |
| **A** | Valider : ouvrir le clavier (barre de saisie), envoyer, arrêter ou réessayer | Modifier / basculer la valeur sélectionnée | Ouvrir la conversation sélectionnée |
| **B** | Arrêter la réponse en cours, fermer l'erreur, sinon ouvrir « Quitter ChatGPT ? » | Retour à la conversation | Retour à la conversation |
| **X** | Nouvelle conversation | — | Supprimer la conversation sélectionnée (confirmation) |
| **Y** | Ouvrir les paramètres | Retour | — |
| **−** (Minus) | Ouvrir l'historique des conversations | — | — |
| **+** (Plus) | Ouvrir « Quitter ChatGPT ? » | — | — |
| **Stick gauche / croix** | Haut/bas : défiler la conversation ; gauche/droite : passer de la saisie au bouton Envoyer | Haut/bas : changer de ligne ; gauche/droite : modèle précédent/suivant ou taille du texte | Haut/bas : sélectionner ; ZL/ZR : défiler |
| **ZL / ZR** | Défiler par page (haut / bas) | — | Défiler la liste |
| **Dans une boîte de dialogue** | **A** = confirmer, **B** = annuler | | |

Détail de la saisie : **A** sur la barre « Écrivez un message… » ouvre le clavier virtuel Nintendo.
Valider le clavier remplit la barre de saisie et place le focus sur le bouton d'envoi (flèche). **A** envoie alors le message.
Gauche/Droite permet de revenir à la barre de saisie pour modifier le brouillon.

## Installation sur la Switch

Prérequis : une Nintendo Switch avec **Atmosphère** (CFW) et le **Homebrew Menu** (`hbmenu`), et une carte SD.

1. Télécharger `ChatGPT.nro` depuis la page [Releases](../../releases) (release `1.0.0`).
2. Copier `ChatGPT.nro` dans `/switch/` sur la carte SD (chemin final : `sdmc:/switch/ChatGPT.nro`).
3. Lancer le Homebrew Menu, sélectionner **ChatGPT** (icône et nom issus du NACP), puis **A**.
4. Au premier lancement, appuyer sur **Y** pour saisir la clé API (voir ci-dessous).

L'application apparaît sous le nom **ChatGPT**, version **1.0.0**, avec l'icône `assets/icon.jpg` (256 × 256).

> Rappel : le Homebrew Menu charge les `.nro`. Pour apparaître dans le menu HOME, il faut un titre NSP signé
> (voir [À propos du fichier NSP](#à-propos-du-fichier-nsp)).

## Configurer l'accès à l'IA

L'application n'embarque **aucune clé API**. Toute la configuration se fait depuis l'écran **Paramètres** (bouton **Y**),
sans modifier ni recompiler le projet.

| Réglage | Valeur par défaut | Rôle |
| --- | --- | --- |
| **Clé API** | vide | Clé secrète de votre compte (saisie masquée, clavier « mot de passe »). |
| **URL de base** | `https://api.openai.com/v1` | Racine de l'API ; l'application appelle `{URL}/chat/completions`. |
| **Modèle** | `gpt-6.1-terra` | Identifiant du modèle. Modifiable au clavier ou avec ◀ ▶ parmi les préréglages. |
| **Prompt système** | `You are ChatGPT, a helpful AI assistant. Answer clearly and concisely.` | Instruction système envoyée avant l'historique (facultative). |
| **Taille du texte** | Normale (100 %) | Préférence graphique : Normale (100 %) ou Grande (115 %). |

### Avec OpenAI

1. Créer une clé API sur votre compte OpenAI Platform, puis la saisir dans **Clé API**.
2. Laisser **URL de base** = `https://api.openai.com/v1`.
3. Choisir le **Modèle**. Modèles OpenAI actuels (docs OpenAI consultées le 30 décembre 2026, tous disponibles sur
   `v1/chat/completions`) :

   | Préréglage | Description (docs OpenAI) |
   | --- | --- |
   | `gpt-6-luna` | Modèle le plus économique, tâches ciblées à fort volume |
   | `gpt-6.1-terra` | Rapide et efficace, rédaction naturelle (**défaut**) |
   | `gpt-6.2-sol` | Modèle polyvalent pour le travail quotidien |
   | `gpt-6.3-astra` | Modèle phare pour les tâches complexes |

   La liste des modèles évolue : si un modèle n'existe plus pour votre compte, l'API renvoie une erreur 400/404 avec
   le détail, et il suffit de saisir un autre identifiant dans **Modèle** (ou de parcourir
   `GET https://api.openai.com/v1/models` avec votre clé).

### Avec un fournisseur compatible OpenAI

L'écran Paramètres accepte n'importe quel service exposant `POST /chat/completions` avec un corps au format OpenAI
(par exemple un serveur local, OpenRouter, Groq, Mistral, etc.) :

- **URL de base** : l'URL racine de l'API, par exemple `https://openrouter.ai/api/v1` ou `http://192.168.1.10:8080/v1`.
- **Clé API** : la clé attendue par ce service (laisser vide si le serveur n'en demande pas).
- **Modèle** : l'identifiant exact du modèle chez ce fournisseur.

L'application envoie exactement ce corps JSON (sans `temperature` ni `max_tokens` pour rester compatible avec les
modèles de raisonnement) :

```json
{
  "model": "gpt-6.1-terra",
  "messages": [
    {"role": "system", "content": "You are ChatGPT, a helpful AI assistant. Answer clearly and concisely."},
    {"role": "user", "content": "Bonjour !"}
  ],
  "stream": false
}
```

Requêtes HTTPS : `libcurl` (paquet `switch-curl`) avec `CURLOPT_SSL_VERIFYPEER=1`, `CURLOPT_SSL_VERIFYHOST=2` et
`CURLOPT_CAINFO` pointant vers le bundle de CA racines `cacert.pem` (Mozilla), extrait de `romfs:/cacert.pem` vers
`sdmc:/switch/nxChatGPT/cacert.pem` au démarrage. Les certificats ne sont jamais désactivés.

## Stockage local

Répertoire : `sdmc:/switch/nxChatGPT/` (créé automatiquement).

| Fichier | Contenu |
| --- | --- |
| `config.json` | Clé API, URL de base, modèle, prompt système, taille du texte (`text_scale` : 100 ou 115). |
| `conversations.json` | Toutes les conversations (titre, dates, messages utilisateur/assistant) et l'identifiant de la dernière conversation active. |
| `cacert.pem` | Bundle de certificats racines, recopié depuis l'application si absent ou différent. |

- Écriture atomique : fichier temporaire `.tmp` puis renommage.
- Les fichiers restent sur la carte SD après fermeture et redémarrage de l'application.
- **Confidentialité** : la clé API est stockée **en clair** dans `config.json` sur la carte SD (aucun chiffrement matériel
  n'est utilisé). Ne partagez pas votre carte SD ni le contenu de ce dossier. La clé n'est jamais incluse dans le dépôt,
  le NRO ou les logs.
- Capacité : l'application conserve jusqu'à 100 conversations (les plus anciennes sont retirées) et recharge jusqu'à
  200 conversations ; chaque requête envoie au maximum les 60 derniers messages (et ~120 000 caractères) de la conversation.

## Compilation

Prérequis : devkitPro avec `devkitA64`, `libnx`, et les paquets `switch-sdl2`, `switch-sdl2_ttf`, `switch-freetype`,
`switch-harfbuzz`, `switch-libpng`, `switch-bzip2`, `switch-curl`, `switch-mbedtls`, `switch-zlib`.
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

Le binaire produit est un **NRO** complet : en-tête `NRO0`, NACP (nom « ChatGPT », auteur, version 1.0.0, icône),
et une image **romfs** intégrée contenant les polices DejaVu et le bundle de certificats.

## GitHub Actions et release

Workflow : [`.github/workflows/build.yml`](.github/workflows/build.yml).

- **À chaque push sur `main` / pull request / manuel** : tests unitaires du cœur (hôte), compilation dans le conteneur
  `devkitpro/devkita64`, vérification de l'en-tête `NRO0`, publication de l'artefact `ChatGPT-nro`.
- **À chaque tag de version** (par exemple `1.0.0`) : création automatique de la release GitHub avec le titre
  `ChatGPT <tag>` et le fichier `ChatGPT.nro` en asset.

Créer une nouvelle release :

```bash
git tag 1.0.0
git push origin 1.0.0
```

La release publique **1.0.0** (« ChatGPT 1.0.0 ») est publiée par ce workflow.

## À propos du fichier NSP

**Aucun fichier `ChatGPT.nsp` n'est fourni, et le NRO n'a jamais été renommé en NSP.**

Pourquoi un NSP installable ne peut pas être produit correctement ici :

1. Un NSP contient des NCAs chiffrées et signées. Construire un NSP à partir d'un homebrew (outil `hacBrewPack` ou
   équivalent) exige des clés propres à la console (`prod.keys` : `header_key`, `key_area_key_application_xx`) pour
   chiffrer les NCAs. Ces clés sont des secrets dérivés du matériel de votre console : il est illégal de les publier et
   impossible de les générer dans une CI publique.
2. Même avec ces clés, un NSP homebrew n'est pas signé par Nintendo : la console ne l'installe et ne le lance qu'avec
   un CFW (Atmosphère) muni de **sigpatches** (ou via un installateur compatible), et son apparition dans le menu HOME
   reste conditionnée à ces patches. Un NSP « correctement construit et signé » au sens Nintendo est hors de portée
   d'un homebrew non licencié.
3. Renommer `ChatGPT.nro` en `.nsp` ne produirait pas un NSP valide : ce serait un fichier inutilisable. Ce n'est pas fait.

Ce qui est livré : **`ChatGPT.nro`**, un véritable homebrew compilé, à lancer depuis le Homebrew Menu.
L'application porte le nom **ChatGPT**, la version **1.0.0** et l'icône demandée dans son NACP, ce qui est ce que le
Homebrew Menu affiche.

## Tests et état de vérification

### Vérifié pendant le développement

- Compilation complète avec devkitA64 (GCC 15.2.0), libnx, SDL2 2.28.5, SDL2_ttf 2.22.0 et libcurl 7.69.1
  (mbedTLS) : `ChatGPT.elf`, `ChatGPT.nacp` et `ChatGPT.nro` générés sans erreur.
- NRO contrôlé : magie `NRO0` à l'offset 0x10, NACP « ChatGPT » / « 1.0.0 », romfs embarquée (polices + `cacert.pem`).
- Tests unitaires hôtes (`tests/run_tests.sh`) : 100 % réussis. Ils couvrent le parseur/sérialiseur JSON (échappements,
  Unicode, surrogates, entrées invalides), l'URL et le corps de requête Chat Completions, l'analyse des réponses et
  erreurs API (200, 400, 401, 429, 5xx, transport, JSON invalide, `content_filter`, `refusal`), le stockage local
  (config, conversations, UTF-8, fichiers absents/corrompus), l'arrondi et l'encodage des titres, et la mise en page
  Markdown (paragraphes, listes, titres, citations, blocs de code, découpage des mots longs, accents).
- Le workflow GitHub Actions exécute ces mêmes tests et la compilation dans le conteneur devkitPro officiel.

### Non vérifiable sans console (à tester sur votre Switch)

Aucun émulateur ni matériel Switch n'est disponible dans l'environnement de développement. Les points suivants ont été
écrits avec les API documentées de libnx/SDL2 mais **ne peuvent pas être garantis sans lancement réel** :

- lancement du NRO depuis le Homebrew Menu et chargement de la romfs (polices, certificats) ;
- rendu graphique effectif (fenêtre SDL, texte, arrondis, mise à l'échelle portable/dockée) et fluidité ;
- retour visuel des contrôles Joy-Con / manette Pro (A/B/X/Y, stick, ZL/ZR, −, +) ;
- ouverture et saisie via le clavier virtuel (`swkbd`), y compris le mode mot de passe pour la clé API ;
- établissement réel des connexions HTTPS sur la console (Wi-Fi, heure système correcte, bundle de CA) ;
- communication réelle avec l'API et affichage des réponses (le code n'a pas pu être exécuté contre l'API sans clé) ;
- persistance effective sur la carte SD (`sdmc:/switch/nxChatGPT/`) et rechargement après redémarrage.

En cas de problème sur console, les journaux `SDL_Log` sont visibles avec `nxlink` (stdout) ou via le log Atmosphère.

## Architecture du projet

```
.
├── Makefile                     # Build devkitPro (NRO + NACP + romfs)
├── assets/icon.jpg              # Icône 256×256 (source : https://files.harcestop.com/chatgpt.jpg)
├── romfs/
│   ├── cacert.pem               # Bundle de CA racines (curl.se)
│   └── fonts/                   # DejaVu Sans (Regular, Bold, Oblique, Mono) + licence
├── source/
│   ├── main.cpp                 # Point d'entrée Switch, boucle principale
│   ├── app.hpp / app.cpp        # État de l'application, écrans, rendu de l'interface
│   ├── render.hpp / render.cpp  # SDL2 : formes arrondies anticrénelées, texte, cache LRU
│   ├── platform.hpp / .cpp      # libnx : sdmc/romfs, swkbd, manettes, réseau curl multi
│   └── core/
│       ├── json.hpp / json.cpp  # JSON minimal (parseur + sérialiseur), portable
│       └── core.hpp / core.cpp  # Modèle, stockage, API Chat Completions, Markdown, mise en page
├── tests/
│   ├── test_core.cpp            # Tests unitaires hôtes du cœur portable
│   └── run_tests.sh
├── .github/workflows/build.yml  # CI : tests, build NRO, release automatique
└── LICENSE
```

Choix techniques :

- **Réseau sans thread** : une seule requête à la fois via `curl_multi` interrogée à chaque image
  (`curl_multi_perform`). L'interface reste réactive (défilement, arrêt avec B, navigation) pendant l'attente.
- **Rendu texte** : SDL2_ttf avec cache de textures LRU borné (~24 Mo) ; mise en page Markdown recalculée uniquement
  quand la conversation, l'erreur ou la taille du texte change.
- **Coins arrondis anticrénelés** : textures de coins générées par suréchantillonnage 4×, assemblées en 9-patch.
- **Cœur portable** : `source/core` ne dépend ni de libnx ni de SDL, ce qui permet de le tester sur PC.
- **Aucune donnée sensible dans le dépôt** : pas de clé API, pas de `prod.keys`, pas de secret.

## Limites connues

- **Pas de streaming** : la réponse complète s'affiche à la fin de la génération (l'indicateur animé est visible pendant l'attente).
- **500 caractères maximum** par message (limite du clavier virtuel système, `swkbd`).
- **Emoji non pris en charge** par la police DejaVu embarquée : ils s'affichent `?`.
- **Markdown partiel** : titres, listes, citations, blocs de code, `code`, **gras**, *italique*, lignes horizontales.
  Pas de tableaux, de liens cliquables, d'images ni de HTML.
- **Une seule requête à la fois** ; changer de conversation ou démarrer une nouvelle conversation annule la génération en cours.
- **Pas de saisie tactile** : l'application se pilote aux boutons et au stick.
- Le premier appel réseau peut bloquer brièvement pendant la résolution DNS (résolveur synchrone de libcurl).
- L'écran Historique limite l'affichage aux conversations enregistrées par cette version (100 max conservées).

## Licences

- Code de nxChatGPT : licence MIT (voir [`LICENSE`](LICENSE)).
- Polices DejaVu : voir `romfs/fonts/DejaVu-LICENSE.txt`.
- Bundle de certificats : https://curl.se/ca/cacert.pem (MPL 2.0).
- Icône : fournie par le demandeur du projet (`https://files.harcestop.com/chatgpt.jpg`), redimensionnée en 256 × 256.
- SDL2, SDL2_ttf, FreeType, libcurl, mbedTLS, libnx : licences respectives de ces projets.
