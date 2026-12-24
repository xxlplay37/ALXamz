<div align="center">

<img src="docs/banniere.jpg" alt="ALXamz sur Nintendo 3DS et Windows">

# ALXamz

**L'assistant vocal Alexa sur Nintendo 3DS et Windows. Non officiel, gratuit et libre.**

[![Étoiles](https://img.shields.io/github/stars/xxlplay37/ALXamz?style=for-the-badge&logo=github&label=%C3%89toiles&color=4CB4FF&labelColor=12161D)](https://github.com/xxlplay37/ALXamz/stargazers)
[![Téléchargements](https://img.shields.io/github/downloads/xxlplay37/ALXamz/total?style=for-the-badge&label=T%C3%A9l%C3%A9chargements&color=45D08A&labelColor=12161D)](https://github.com/xxlplay37/ALXamz/releases)
[![Version](https://img.shields.io/github/v/release/xxlplay37/ALXamz?style=for-the-badge&label=Version&color=8B7CFF&labelColor=12161D)](https://github.com/xxlplay37/ALXamz/releases/latest)
[![Licence](https://img.shields.io/badge/Licence-MIT-FFAE3D?style=for-the-badge&labelColor=12161D)](LICENSE)

![Nintendo 3DS](https://img.shields.io/badge/Nintendo%203DS-.cia%20%2F%20.3dsx-D12228?style=flat-square&labelColor=12161D)
![Windows](https://img.shields.io/badge/Windows-10%20%2F%2011-0078D4?style=flat-square&labelColor=12161D)
![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?style=flat-square&logo=cplusplus&labelColor=12161D)
![Langues](https://img.shields.io/badge/Langues-FR%20%7C%20EN%20%7C%20ES%20%7C%20DE%20%7C%20IT-4CB4FF?style=flat-square&labelColor=12161D)

[**Télécharger**](https://github.com/xxlplay37/ALXamz/releases/latest) · [Installation](#installation) · [Fonctions](#fonctions) · [Vie privée](#vie-privée) · [Sources](#sources-et-remerciements)

</div>

> [!NOTE]
> Projet amateur, sans lien avec Amazon ni Nintendo. Alexa est une marque d'Amazon. L'application utilise une API non documentée : Amazon peut la modifier ou la bloquer à tout moment.

**In English:** unofficial, standalone Alexa client for the Nintendo 3DS (custom firmware) and Windows. The interface is available in English, French, Spanish, German and Italian. Alexa answers in French for now.

## Captures

### Nintendo 3DS

<img src="docs/3ds.jpg" alt="Six écrans de la version 3DS : conversation, météo, musique, maison connectée, recettes, comptes">

### Windows

| Conversation et maison connectée | Météo |
|:---:|:---:|
| <img src="docs/pc-maison.jpg" alt="Accueil et maison connectée"> | <img src="docs/pc-meteo.jpg" alt="Page Météo"> |

| Alexa répond : onde lumineuse | Thème clair |
|:---:|:---:|
| <img src="docs/pc-voix.jpg" alt="Onde lumineuse pendant la réponse"> | <img src="docs/pc-clair.jpg" alt="Thème clair, avec les minuteurs"> |

### Télécommande sur téléphone

<img src="docs/mobile.jpg" alt="Télécommande : conversation, maison connectée, minuteurs et notes" width="720">

*Captures faites avec un compte de démonstration. Les écrans 3DS sont dessinés sur PC : le rendu peut différer légèrement sur la console.*

## Fonctions

| | Nintendo 3DS | Windows |
|---|:---:|:---:|
| Questions au micro ou au clavier, réponse à voix haute et par écrit | ✅ | ✅ |
| Mot magique « Alexa », reconnu sur l'appareil | ✅ | ✅ |
| Skills et jeux (Akinator, quiz...) avec réponses en un clic | ✅ | ✅ |
| Maison connectée : lampes, couleurs, prises, thermostats, scènes | ✅ | ✅ |
| Minuteurs, alarmes, rappels, chronomètre | ✅ | ✅ |
| Musique : radios, MP3 et AAC, pochettes, paroles synchronisées | ✅ | ✅ |
| Recettes pas à pas, avec minuteur et lecture à voix haute | ✅ | ✅ |
| Fiches illustrées et météo sur plusieurs jours | ✅ | ✅ |
| Listes, notes, routines, calendrier, actualités, sons d'ambiance | ✅ | ✅ |
| Jusqu'à 6 comptes, avec photo et pastille Prime | ✅ | ✅ |
| Thème clair ou sombre, 5 couleurs | ✅ | ✅ |
| Personnalisation : effet verre réglable, fonds, animation de la voix | ✅ | ✅ |
| Interface en 5 langues | ✅ | ✅ |
| Volume de la musique séparé, choix de la sonnerie, voix d'Alexa désactivable | ✅ | ✅ |
| Relief 3D, son surround, grands caractères | ✅ | |
| Enceintes 5.1 (avec test), 5.1 virtuel au casque, plein écran | | ✅ |
| Page Météo complète : courbe sur 24 h, semaine | | ✅ |
| Recherche parmi des milliers de radios | | ✅ |
| **Ctrl + Alt + Espace** pour parler depuis n'importe quel programme | | ✅ |
| Télécommande depuis un téléphone du même Wi-Fi | | ✅ |
| Marche en arrière-plan, notifications, lancement avec Windows | | ✅ |

## Installation

### Nintendo 3DS

Il faut une 3DS avec un custom firmware (Luma3DS) et un compte Amazon. Une New 3DS est recommandée.

1. Télécharge `ALXamz.cia` dans les [Releases](https://github.com/xxlplay37/ALXamz/releases/latest) et installe-le avec FBI (ou lance `ALXamz.3dsx` avec le Homebrew Launcher).
2. Dans l'application, appuie sur **SELECT** et scanne le QR code avec un téléphone du même Wi-Fi.
3. Connecte-toi sur le site d'Amazon. Une page vide ou « introuvable » s'affiche ensuite, c'est normal : copie son adresse et colle-la dans la page de la 3DS.

Le son demande le fichier `sdmc:/3ds/dspfirm.cdc`, créé en lançant une fois l'application DSP1.

### Windows

Télécharge `ALXamz-PC.zip`, décompresse-le et lance `ALXamz.exe` (Windows 10 ou 11, 64 bits). Le programme n'est pas signé : Windows affiche un avertissement au premier lancement.

- **Avec une 3DS :** appuie sur **SELECT** sur la console, choisis **Importer les comptes de ma 3DS** sur le PC et tape le code affiché. Le PC reçoit comptes, réglages, radios, notes et recettes favorites, puis marche seul.
- **Sans 3DS :** choisis **Ajouter** et suis la page qui s'ouvre dans le navigateur.

L'échange se fait sur le réseau local, chiffré avec le code, et seulement de la 3DS vers le PC. Évite d'utiliser le même compte sur les deux en même temps : Amazon les voit comme un seul appareil.

### Télécommande (Android, iPhone)

Elle pilote la version Windows : parler ou écrire à Alexa, musique et volume, maison, minuteurs, notes. Elle ne marche pas sans le PC.

1. Sur le PC : **Réglages**, active **Télécommande**. Si le téléphone ne trouve pas le PC, clique sur **Débloquer le pare-feu**.
2. Scanne le QR code avec un téléphone du même Wi-Fi et ouvre la page. Sans QR code : ouvre l'application, elle cherche le PC, puis tape le code affiché.
3. **Android :** touche **Installer** (accepte les sources inconnues), puis reviens sur la page et touche **Ouvrir**. L'application ajoute la dictée du téléphone et les touches de volume. **iPhone :** bouton Partager, puis **Sur l'écran d'accueil**.

Le QR code donne le contrôle d'ALXamz : ne le partage pas. **Nouvelle clé** déconnecte tous les téléphones.

## Commandes

<details>
<summary><b>Nintendo 3DS</b></summary>

| Bouton | Action |
|---|---|
| L ou R | Parler (appui court : arrêt au silence ; maintenu : arrêt quand on relâche) |
| A | Écrire |
| B | Arrêter la sonnerie, la voix ou la musique, fermer une fiche, revenir en arrière |
| X | Lecture / pause |
| Stick gauche / droite | Reculer ou avancer de 10 s dans le morceau |
| Y | Se reconnecter |
| Croix | Changer d'onglet, faire défiler |
| SELECT | Relier un compte, synchroniser un PC |
| START | Quitter |

</details>

<details>
<summary><b>Windows</b></summary>

| Touche | Action |
|---|---|
| Écrire, puis Entrée | Envoyer à Alexa |
| Espace maintenu (champ vide) | Parler |
| Ctrl + Alt + Espace | Parler depuis n'importe quel programme |
| F11 | Plein écran |
| Échap | Arrêter, fermer, revenir |
| Ctrl + P | Lecture / pause |
| Ctrl + flèches | Reculer ou avancer de 10 s |
| F5 / F2 | Se reconnecter / compte et clé vocale |
| Clic droit sur un raccourci | Le modifier |
| Clic droit sur un message | Le copier |

</details>

<details>
<summary><b>Calendrier, fichiers modifiables et langue</b></summary>

**Calendrier.** Dans Google Agenda, sur ordinateur : **Paramètres**, choisis ton agenda, puis copie **Adresse secrète au format iCal**. Colle ce lien à l'étape 4 de la page de connexion. Les liens iCal des autres agendas marchent aussi. L'agenda est en lecture seule.

**Fichiers.** Les données sont dans `sdmc:/3ds/alexa3ds/` sur 3DS et `%APPDATA%\ALXamz` sur PC. `radios.txt` contient une ligne `Nom|adresse` par radio, `raccourcis.txt` une commande par ligne. Sur 3DS, les morceaux vont dans `sdmc:/music` et les photos de l'écran de repos dans `sdmc:/photos`. Sur PC, ce sont les dossiers Musique et Images.

**Langue.** **Réglages**, **Langue**. « Auto » suit la langue de la console ou de Windows. Alexa répond toujours en français, et les phrases à lui dire restent donc en français.

</details>

## Vie privée

> [!WARNING]
> Ne partage jamais le dossier `comptes` : il contient, **en clair**, l'accès à tes comptes Amazon. Pour couper cet accès, retire l'appareil « Nintendo 3DS » de ton compte Amazon.

- Le mot de passe est saisi sur le site d'Amazon. L'application ne le voit jamais.
- Le mot magique est reconnu sur l'appareil. Le son part chez Amazon seulement après « Alexa » ou un appui sur le micro.
- La télécommande est coupée par défaut. Les échanges restent sur le réseau local, chiffrés avec la clé du QR code. Avec l'application Android, la dictée passe par le service vocal du téléphone (souvent Google).
- `log.txt` est conçu pour ne contenir ni jeton ni clé. Relis-le quand même avant de le publier.

<details>
<summary><b>Ce qui est envoyé, et à qui</b></summary>

- **Clé vocale (facultative)** : avec une clé (Groq par défaut), tes phrases sont aussi envoyées à ce service. Elle sert aux minuteurs vocaux et aux fiches, parce qu'Amazon ne renvoie pas toujours le texte d'une question. Elle est nécessaire pour parler à un Echo.
- **Agenda** : le lien iCal est enregistré en clair dans le fichier du compte et n'est envoyé qu'au site de l'agenda. Il donne accès à l'agenda.
- **Fiches** : le sujet de la question est cherché sur Wikipédia, la ville sur Open-Meteo, le plat sur Wikilivres.
- **Musique** : les titres sont cherchés chez Radio France et Deezer pour la pochette, et chez LRCLIB si les paroles sont affichées. Sur PC, le nom d'une radio cherchée est envoyé à radio-browser.info, et son logo vient du site de la radio.
- Le réglage « Images et infos (Internet) » coupe les fiches et la recherche des pochettes. Tes photos restent sur l'appareil.

</details>

## Limites connues

- Les services de musique protégés (Amazon Music, Spotify...) risquent de ne pas marcher.
- Certaines skills demandent de connecter un compte sur le site d'Amazon.
- Les minuteurs ne sonnent que si l'application est ouverte, ou en arrière-plan sur PC.
- La pastille Prime est lue sans adresse officielle : elle peut afficher « Prime ? ».
- Les éléments supprimés d'une liste ne peuvent pas être récupérés.
- Le modèle du mot magique a été entraîné avec des voix anglaises.

## Compiler

Sous Linux x86_64 ou WSL, avec `bash`, `curl`, `perl`, `tar` et `patch` :

```bash
./build.sh          # out/ALXamz.cia et out/ALXamz.3dsx
./build_mobile.sh   # out/ALXamz-Telecommande.apk, à lancer avant build_pc.sh
./build_pc.sh       # out/ALXamz-PC.zip pour Windows
./tests/run.sh      # tests avec un faux serveur, sans compte Amazon
```

Le premier lancement télécharge les outils (environ 500 Mo) dans `~/.cache/alxamz`, sans rien installer sur le système.

| Dossier | Contenu |
|---|---|
| `source/` | Moteur commun et interface 3DS |
| `pc/` | Interface et fenêtre de la version Windows |
| `mobile/` | Application Android de la télécommande |
| `romfs/` | Certificats, radios et capacités déclarées à Alexa |
| `tests/` | Tests automatiques et faux serveur Amazon |
| `tools/` | Installation des outils de compilation |

## Sources et remerciements

| Projet | Rôle |
|---|---|
| [alexa-cookie](https://github.com/Apollon77/alexa-cookie) et [alexa-remote](https://github.com/Apollon77/alexa-remote) (Apollon77) | Connexion au compte et protocole de l'application Alexa |
| [AVS Device SDK](https://github.com/alexa/avs-device-sdk) (Amazon) | Référence du protocole vocal |
| [micro-wake-word](https://github.com/kahrendt/microWakeWord) (Kevin Ahrendt) et [ESPHome](https://github.com/esphome/micro-wake-word-models) | Mot magique « Alexa » |
| [devkitPro](https://devkitpro.org), [libctru](https://github.com/devkitPro/libctru), [citro2d](https://github.com/devkitPro/citro2d) | Développement 3DS |
| [SDL](https://www.libsdl.org), [zig](https://ziglang.org) | Version Windows |
| [curl](https://curl.se), [nghttp2](https://nghttp2.org), [Mbed TLS](https://github.com/Mbed-TLS/mbedtls), [jansson](https://github.com/akheron/jansson) | Réseau et données |
| [minimp3](https://github.com/lieff/minimp3), [fdk-aac](https://github.com/mstorsjo/fdk-aac), [stb](https://github.com/nothings/stb), [QR Code generator](https://www.nayuki.io/page/qr-code-generator-library) | Son, images, QR codes |
| [Nunito](https://github.com/googlefonts/nunito), [Material Icons](https://github.com/google/material-design-icons) | Police et icônes |
| [Wikipédia](https://fr.wikipedia.org), [Wikilivres](https://fr.wikibooks.org), [Open-Meteo](https://open-meteo.com), [LRCLIB](https://lrclib.net), [radio-browser](https://www.radio-browser.info), [franceinfo](https://www.franceinfo.fr), [Radio France](https://www.radiofrance.fr), [Deezer](https://www.deezer.com) | Fiches, recettes, météo, paroles, radios, actualités, pochettes |

Le détail des licences est dans [CREDITS.md](CREDITS.md) et le dossier [`licenses/`](licenses).

## Étoiles

Si le projet te plaît, une étoile aide d'autres joueurs à le trouver.

<a href="https://star-history.com/#xxlplay37/ALXamz&Date"><img src="https://api.star-history.com/svg?repos=xxlplay37/ALXamz&type=Date" alt="Historique des étoiles" width="600"></a>

---

<div align="center">

Code sous [licence MIT](LICENSE), par [xxlplay37](https://github.com/xxlplay37).

</div>
