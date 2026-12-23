# ALXamz

Client Alexa **non officiel** et autonome pour Nintendo 3DS : aucun PC n'est nécessaire une fois l'application installée.

![Aperçu de l'interface](docs/apercu.png)

*Aperçu généré sur PC : le rendu peut différer légèrement sur la console.*

> Projet amateur, sans lien avec Amazon ni Nintendo. Alexa est une marque d'Amazon. L'application utilise une API non documentée : Amazon peut la modifier ou la bloquer à tout moment.

## Fonctions

- Questions au micro ou au clavier, réponse d'Alexa par la voix et par écrit
- Mot magique « Alexa », reconnu sur la console tant que l'application est ouverte
- Envoi de commandes à un Echo ou à une Fire TV du compte
- Minuteurs, alarmes, rappels et chronomètre
- Radios Internet, fichiers MP3/AAC de la carte SD, et musique proposée par Alexa quand son format est lisible
- Fiches illustrées et météo, quand Amazon les envoie
- Thème clair ou sombre, couleurs, raccourcis modifiables

## Installation

Il faut une 3DS avec un custom firmware (Luma3DS) et un compte Amazon. Une New 3DS est recommandée.

1. Télécharge `alexa3ds.cia` dans les *Releases* et installe-le avec FBI (ou lance `alexa3ds.3dsx` avec le Homebrew Launcher).
2. Dans l'application, appuie sur **SELECT** et scanne le QR code avec un téléphone du même Wi-Fi.
3. Connecte-toi sur le site d'Amazon. Une page vide ou « introuvable » s'affiche ensuite : copie son adresse et colle-la dans la page de la 3DS.

La musique demande le fichier `sdmc:/3ds/dspfirm.cdc`, créé en lançant une fois l'application DSP1.

## Commandes

| Bouton | Action |
|---|---|
| L ou R | Parler (appui court : arrêt au silence ; maintenu : arrêt quand on relâche) |
| A | Écrire |
| B | Arrêter la sonnerie, la voix ou la musique, fermer une fiche |
| X | Lecture / pause |
| Y | Se reconnecter |
| Croix | Changer d'onglet, faire défiler |
| SELECT | Relier un compte |
| START | Quitter |

## Compte et vie privée

- Le mot de passe Amazon n'est jamais saisi sur la 3DS ni reçu par elle.
- Le jeton du compte est enregistré **en clair** dans `sdmc:/3ds/alexa3ds/config.json`. **Ne partage jamais ce fichier.** Pour couper l'accès, retire l'appareil « Nintendo 3DS » de ton compte Amazon.
- Le mot magique est reconnu sur la console. Le son est envoyé à Amazon après « Alexa » ou un appui sur le micro.
- Parler à un Echo depuis la 3DS demande une clé d'un service de reconnaissance vocale (Groq par défaut), qui reçoit alors l'enregistrement. « Cette 3DS » n'en a pas besoin.
- `log.txt` est conçu pour ne contenir ni jeton ni clé. Relis-le quand même avant de le publier.

## Fichiers modifiables

Dans `sdmc:/3ds/alexa3ds/` : `radios.txt` (une ligne `Nom|adresse` par radio) et `raccourcis.txt` (une commande par ligne). Les morceaux vont dans `sdmc:/music`.

## Compiler

Sous Linux x86_64 ou WSL, avec `bash`, `curl`, `perl`, `tar` et `patch` :

```bash
./build.sh          # crée out/alexa3ds.cia et out/alexa3ds.3dsx
./tests/run.sh      # teste le réseau avec un faux serveur, sans compte Amazon
```

Le premier lancement télécharge les outils (environ 500 Mo) dans `~/.cache/alxamz`, sans rien installer sur le système.

## Limites connues

- Les services de musique protégés (Amazon Music, Spotify...) risquent de ne pas marcher.
- Les minuteurs ne sonnent que si l'application est ouverte.
- Le modèle du mot magique a été entraîné avec des voix anglaises.

## Crédits

Voir [CREDITS.md](CREDITS.md) et le dossier `licenses/`.
