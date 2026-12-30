# Convertisseur NRO → NSP (site statique)

Ce dossier contient le site publié par GitHub Pages : <https://clmentcch.github.io/nxChatGPT/>.

## Fonctionnement

1. L'utilisateur choisit son fichier `prod.keys` (bouton 1).
2. Il choisit son homebrew `.nro` (bouton 2).
3. Il appuie sur « Convertir » (bouton 3).
4. Un bouton « Télécharger le NSP » apparaît.

Tout est fait **dans le navigateur** :

- aucune donnée n'est envoyée sur un serveur ;
- aucune clé API n'est utilisée ;
- l'interface est pensée pour le tactile (gros boutons, une colonne, `touch-action: manipulation`).

## Ce que contient le NSP produit

Le NSP est un PFS0 avec trois NCA (Programme, Control, Meta), comme ceux produits par
hacBrewPack, sans ticket/certificat :

- **NCA Programme** :
  - ExeFS : `main` = chargeur NSO (dérivé de nx-hbloader) et `main.npdm` (title ID et plage de title ID mis à jour) ;
  - RomFS : `app.nro` = le NRO choisi. Le chargeur monte ce RomFS, copie le NRO en mémoire et l'exécute.
- **NCA Control** : RomFS avec `control.nacp` (nom = nom du fichier NRO, éditeur « Homebrew », version 1.0.0) et une icône 256×256.
- **NCA Meta** : CNMT qui référence les deux NCA précédentes.

Détails :

- Title ID : `05` + 5 premiers octets (en hexadécimal) du SHA-256 du NRO + `0000` (plage `0500000000000000`–`05FFFFFFFFFF0000`).
- Clés utilisées depuis `prod.keys` : `header_key` et `key_area_key_application_00` (keygeneration 1).
- Chiffrement : AES-XTS pour l'en-tête NCA, AES-CTR pour les sections, AES-ECB pour la zone de clés, SHA-256 pour les hachages IVFC/PFS0/CNMT ; signature RSA-PSS de l'en-tête de la NCA Programme (clé de test publique de hacBrewPack).
- **Le NSP n'est pas signé par Nintendo.** Il s'installe sur une console avec CFW (Atmosphère) et sigpatches, via Tinfoil, Awoo Installer, Goldleaf, etc.
- Le chargeur intégré est précompilé (`assets/hbl.nso`, `assets/hbl.npdm`, `assets/icon.jpg`).

## Limites connues

- Le NSP créé n'est pas testé sur console dans cet environnement (pas de matériel) : la structure produite suit celle de hacBrewPack et du chargeur nx-hbloader, mais l'installation et le lancement restent à vérifier sur une Switch.
- Pas de section logo (écran noir au lancement à la place du logo Nintendo), comme `--nologo` de hacBrewPack.
- Les homebrews qui ont besoin d'un accès spécifique dans leur NPDM utilisent les permissions larges du chargeur (accès services `*`, accès fichiers complets).
- Le NRO doit être un NRO standard (en-tête `NRO0` à l'offset 0x10).
- Taille limitée par la mémoire du navigateur du téléphone (les NRO de plusieurs centaines de Mo peuvent échouer).

## Structure du dossier

```
docs/
├── index.html          interface (3 étapes + bouton de téléchargement)
├── style.css           thème sombre, tactile, responsive
├── app.js              logique de l'interface (fichiers, états, téléchargement)
├── converter.js        moteur NRO → NSP (PFS0, RomFS, IVFC, NCA, CNMT, NACP, chiffrement)
├── assets/
│   ├── hbl.nso         chargeur NSO (issu de nx-hbloader, modifié pour charger romfs:/app.nro)
│   ├── hbl.npdm        NPDM du chargeur (title ID et modulus ACID mis à jour par converter.js)
│   └── icon.jpg        icône 256×256 (nx-hbloader)
├── .nojekyll
└── README.md
```

## Crédits et licences

- Logique de format NSP/NCA/RomFS/IVFC inspirée de **hacBrewPack** de The-4n (GPL-2.0) : `converter.js` est distribué sous GPL-2.0.
- Chargeur : **nx-hbloader** de switchbrew (licence ISC, voir `assets/LICENSE-hbl.txt`), recompilé avec devkitPro/libnx et modifié pour utiliser `romfs:/app.nro` par défaut.
- Clé RSA de signature : clé de test auto-générée fournie par hacBrewPack (elle ne signe rien pour Nintendo ; elle sert uniquement à la vérification ACID du NSP).
- Icône : icône du Homebrew Menu de nx-hbloader.
