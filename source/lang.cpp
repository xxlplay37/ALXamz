#include "lang.h"
#include <atomic>
#include <cstring>

namespace lang {
static std::atomic<int> s_lang(0);
void set(int l) { s_lang = l >= 0 && l < COUNT ? l : 0; }
int current() { return s_lang; }

// Un « % » remplace une partie variable, traduite elle aussi si elle est connue.
static const char* const T[][COUNT] = {
    // Onglets et pages
    {"Accueil", "Home", "Inicio", "Start", "Home"},
    {"Musique", "Music", "Música", "Musik", "Musica"},
    {"Maison", "House", "Casa", "Zuhause", "Casa"},
    {"Minuteurs", "Timers", "Timers", "Timer", "Timer"},
    {"Plus", "More", "Más", "Mehr", "Altro"},
    {"Recettes", "Recipes", "Recetas", "Rezepte", "Ricette"},
    {"Listes", "Lists", "Listas", "Listen", "Liste"},
    {"Actualités", "News", "Noticias", "Nachrichten", "Notizie"},
    {"Calendrier", "Calendar", "Calendario", "Kalender", "Calendario"},
    {"Notes", "Notes", "Notas", "Notizen", "Note"},
    {"Ambiance", "Ambience", "Ambiente", "Ambiente", "Atmosfera"},
    {"Découvrir", "Discover", "Descubrir", "Entdecken", "Scopri"},
    {"Routines", "Routines", "Rutinas", "Routinen", "Routine"},
    {"Appareils", "Devices", "Dispositivos", "Geräte", "Dispositivi"},
    {"Réglages", "Settings", "Ajustes", "Optionen", "Opzioni"},
    // Accueil
    {"Écrire", "Type", "Escribir", "Schreiben", "Scrivi"},
    {"Mot magique", "Wake word", "Activación", "Aktivwort", "Attivazione"},
    {"Désactivé", "Off", "Desactivado", "Aus", "Disattivo"},
    {"Je t'écoute...", "Listening...", "Te escucho...", "Ich höre zu...", "Ti ascolto..."},
    {"Appuie pour arrêter", "Tap to stop", "Toca para parar", "Zum Stoppen tippen", "Tocca per fermare"},
    {"Appuie sur le micro pour parler", "Tap the mic to speak", "Toca el micro para hablar", "Zum Sprechen Mikro antippen", "Tocca il microfono per parlare"},
    {"Relie ton compte Amazon dans Réglages", "Link your Amazon account in Settings", "Vincula tu cuenta de Amazon en Ajustes", "Verknüpfe dein Amazon-Konto in Optionen", "Collega il tuo account Amazon in Opzioni"},
    {"Compte non relié", "Account not linked", "Cuenta sin vincular", "Konto nicht verknüpft", "Account non collegato"},
    {"(message vocal)", "(voice message)", "(mensaje de voz)", "(Sprachnachricht)", "(messaggio vocale)"},
    {"(réponse vocale)", "(voice reply)", "(respuesta de voz)", "(Sprachantwort)", "(risposta vocale)"},
    {"B : fermer", "B: close", "B: cerrar", "B: schließen", "B: chiudi"},
    {"Prêt", "Ready", "Listo", "Bereit", "Pronto"},
    {"Cette 3DS", "This 3DS", "Esta 3DS", "Dieser 3DS", "Questo 3DS"},
    // Musique
    {"Lecture", "Playing", "En curso", "Wiedergabe", "In corso"},
    {"Radios", "Radios", "Radios", "Radios", "Radio"},
    {"Radio", "Radio", "Radio", "Radio", "Radio"},
    {"Carte SD", "SD card", "Tarjeta SD", "SD-Karte", "Scheda SD"},
    {"Rien en lecture", "Nothing playing", "Nada en reproducción", "Keine Wiedergabe", "Nessuna riproduzione"},
    {"Choisis une radio, ou dis « Alexa, mets de la musique »", "Pick a radio station", "Elige una radio", "Wähle einen Radiosender", "Scegli una radio"},
    {"Chargement...", "Loading...", "Cargando...", "Lädt...", "Caricamento..."},
    {"En pause", "Paused", "En pausa", "Pausiert", "In pausa"},
    {"En direct", "Live", "En directo", "Live", "In diretta"},
    {"Paroles", "Lyrics", "Letra", "Liedtext", "Testo"},
    {"Recherche des paroles...", "Looking for lyrics...", "Buscando la letra...", "Liedtext wird gesucht...", "Ricerca del testo..."},
    {"Pas de paroles pour ce morceau.", "No lyrics for this song.", "No hay letra para esta canción.", "Kein Liedtext für diesen Song.", "Nessun testo per questo brano."},
    {"Mets tes MP3 dans le dossier", "Put your MP3 files in the", "Pon tus MP3 en la carpeta", "Lege deine MP3 in den Ordner", "Metti i tuoi MP3 nella cartella"},
    {"« music » de la carte SD.", "\"music\" folder of the SD card.", "«music» de la tarjeta SD.", "„music“ der SD-Karte.", "«music» della scheda SD."},
    {"Aucune radio", "No radio", "Ninguna radio", "Kein Radio", "Nessuna radio"},
    {"Lecture impossible : %.", "Cannot play: %.", "No se puede reproducir: %.", "Wiedergabe nicht möglich: %.", "Riproduzione impossibile: %."},
    {"aucun son reçu", "no sound received", "no se recibió sonido", "kein Ton empfangen", "nessun suono ricevuto"},
    {"fichier introuvable", "file not found", "archivo no encontrado", "Datei nicht gefunden", "file non trovato"},
    {"format audio non pris en charge", "unsupported audio format", "formato de audio no compatible", "Audioformat nicht unterstützt", "formato audio non supportato"},
    {"format non pris en charge (fMP4)", "unsupported format (fMP4)", "formato no compatible (fMP4)", "Format nicht unterstützt (fMP4)", "formato non supportato (fMP4)"},
    {"il manque le fichier dspfirm.cdc (lance DSP1 une fois)", "dspfirm.cdc is missing (run DSP1 once)", "falta dspfirm.cdc (ejecuta DSP1 una vez)", "dspfirm.cdc fehlt (DSP1 einmal starten)", "manca dspfirm.cdc (avvia DSP1 una volta)"},
    {"impossible de se déplacer dans ce morceau", "cannot seek in this track", "no se puede avanzar en esta pista", "Springen hier nicht möglich", "impossibile spostarsi in questo brano"},
    {"le flux s'est arrêté", "the stream stopped", "la emisión se detuvo", "der Stream wurde beendet", "lo streaming si è interrotto"},
    {"le serveur répond HTTP %", "the server replied HTTP %", "el servidor responde HTTP %", "Server antwortet mit HTTP %", "il server risponde HTTP %"},
    {"liste de lecture illisible", "unreadable playlist", "lista ilegible", "Playlist nicht lesbar", "playlist illeggibile"},
    {"liste de lecture inaccessible", "playlist unavailable", "lista inaccesible", "Playlist nicht erreichbar", "playlist non accessibile"},
    {"liste de lecture vide", "empty playlist", "lista vacía", "leere Playlist", "playlist vuota"},
    {"musique protégée (chiffrée)", "protected (encrypted) music", "música protegida (cifrada)", "geschützte Musik (verschlüsselt)", "musica protetta (cifrata)"},
    // Minuteurs
    {"Minuteur", "Timer", "Timer", "Timer", "Timer"},
    {"Alarme", "Alarm", "Alarma", "Wecker", "Sveglia"},
    {"Rappel", "Reminder", "Aviso", "Erinnerung", "Promemoria"},
    {"Chrono", "Stopwatch", "Crono", "Stoppuhr", "Crono"},
    {"Lancer", "Start", "Iniciar", "Start", "Avvia"},
    {"Zéro", "Reset", "Cero", "Null", "Azzera"},
    {"Mettre l'alarme", "Set alarm", "Poner alarma", "Wecker stellen", "Imposta"},
    {"Rappel...", "Reminder...", "Aviso...", "Erinnerung...", "Promemoria..."},
    {"Ou dis « Alexa, minuteur 10 minutes »", "Or ask Alexa (in French)", "O pídeselo a Alexa (en francés)", "Oder sag es Alexa (auf Französisch)", "O chiedi ad Alexa (in francese)"},
    {"De quoi veux-tu que je te rappelle ?", "What should I remind you about?", "¿Qué quieres que te recuerde?", "Woran soll ich dich erinnern?", "Cosa devo ricordarti?"},
    {"Rappel : %", "Reminder: %", "Aviso: %", "Erinnerung: %", "Promemoria: %"},
    // Réglages
    {"Appareil", "Device", "Dispositivo", "Gerät", "Dispositivo"},
    {"Aucun", "None", "Ninguno", "Keins", "Nessuno"},
    {"Langue", "Language", "Idioma", "Sprache", "Lingua"},
    {"Mot magique « Alexa »", "\"Alexa\" wake word", "Palabra «Alexa»", "Aktivwort „Alexa“", "Parola «Alexa»"},
    {"Sensibilité du mot magique", "Wake word sensitivity", "Sensibilidad", "Empfindlichkeit", "Sensibilità"},
    {"Faible", "Low", "Baja", "Niedrig", "Bassa"},
    {"Normale", "Normal", "Normal", "Normal", "Normale"},
    {"Forte", "High", "Alta", "Hoch", "Alta"},
    {"Continuer la conversation", "Keep listening after a question", "Seguir la conversación", "Gespräch fortsetzen", "Continua la conversazione"},
    {"Volume", "Volume", "Volumen", "Lautstärke", "Volume"},
    {"Images et infos (Internet)", "Pictures and info (Internet)", "Imágenes e info (Internet)", "Bilder und Infos (Internet)", "Immagini e info (Internet)"},
    {"Petits sons", "Sound effects", "Sonidos", "Töne", "Suoni"},
    {"Thème clair", "Light theme", "Tema claro", "Helles Design", "Tema chiaro"},
    {"Cadre photo au repos", "Photo frame when idle", "Marco de fotos en reposo", "Bilderrahmen im Ruhezustand", "Cornice foto a riposo"},
    {"Couleur", "Color", "Color", "Farbe", "Colore"},
    {"Éteindre l'écran au repos", "Turn screen off when idle", "Apagar pantalla en reposo", "Bildschirm im Ruhezustand aus", "Spegni schermo a riposo"},
    {"Changer de compte", "Switch account", "Cambiar de cuenta", "Konto wechseln", "Cambia account"},
    {"Photo du compte", "Account picture", "Foto de la cuenta", "Kontobild", "Foto dell'account"},
    {"Changer", "Change", "Cambiar", "Ändern", "Cambia"},
    {"Choix du compte au départ", "Ask for account at startup", "Elegir cuenta al inicio", "Kontowahl beim Start", "Scelta account all'avvio"},
    {"Jamais", "Never", "Nunca", "Nie", "Mai"},
    {"Si plusieurs", "If several", "Si hay varias", "Bei mehreren", "Se più di uno"},
    {"Toujours", "Always", "Siempre", "Immer", "Sempre"},
    {"Gérer mon abonnement Prime", "Manage my Prime membership", "Gestionar mi Prime", "Prime-Abo verwalten", "Gestisci il mio Prime"},
    {"QR code", "QR code", "Código QR", "QR-Code", "Codice QR"},
    {"Diagnostic", "Diagnostics", "Diagnóstico", "Diagnose", "Diagnostica"},
    {"Voir", "View", "Ver", "Zeigen", "Vedi"},
    {"Relier mon compte Amazon", "Link my Amazon account", "Vincular mi cuenta Amazon", "Amazon-Konto verknüpfen", "Collega account Amazon"},
    {"Compte, clé vocale, PC", "Account, voice key, PC", "Cuenta, clave de voz, PC", "Konto, Sprachschlüssel, PC", "Account, chiave vocale, PC"},
    {"Déconnecter ce compte", "Disconnect this account", "Desconectar esta cuenta", "Dieses Konto trennen", "Scollega questo account"},
    {"Appuie encore pour confirmer", "Tap again to confirm", "Toca otra vez para confirmar", "Zum Bestätigen erneut tippen", "Tocca ancora per confermare"},
    {"ALXamz, non officiel - %", "ALXamz, unofficial - %", "ALXamz, no oficial - %", "ALXamz, inoffiziell - %", "ALXamz, non ufficiale - %"},
    // Comptes
    {"Qui utilise Alexa ?", "Who is using Alexa?", "¿Quién usa Alexa?", "Wer nutzt Alexa?", "Chi usa Alexa?"},
    {"Croix pour choisir, A pour valider", "D-pad to choose, A to confirm", "Cruceta para elegir, A para aceptar", "Steuerkreuz: wählen, A: bestätigen", "Croce per scegliere, A per confermare"},
    {"Ajoute ton premier compte", "Add your first account", "Añade tu primera cuenta", "Füge dein erstes Konto hinzu", "Aggiungi il tuo primo account"},
    {"Comptes", "Accounts", "Cuentas", "Konten", "Account"},
    {"Ajouter un compte", "Add an account", "Añadir una cuenta", "Konto hinzufügen", "Aggiungi un account"},
    {"Compte %", "Account %", "Cuenta %", "Konto %", "Account %"},
    {"Prime actif", "Prime active", "Prime activo", "Prime aktiv", "Prime attivo"},
    {"Sans Prime", "No Prime", "Sin Prime", "Kein Prime", "Senza Prime"},
    {"Prime ?", "Prime ?", "¿Prime?", "Prime ?", "Prime ?"},
    {"Photo % sur %", "Picture % of %", "Foto % de %", "Bild % von %", "Foto % di %"},
    {"Touche encore « Photo du compte » pour voir la suivante. La photo affichée est enregistrée.", "Tap \"Account picture\" again to see the next one. The picture shown is saved.", "Toca otra vez «Foto de la cuenta» para ver la siguiente. La foto mostrada queda guardada.", "Tippe erneut auf „Kontobild“ für das nächste Bild. Das gezeigte Bild ist gespeichert.", "Tocca ancora «Foto dell'account» per vedere la successiva. La foto mostrata è salvata."},
    {"Aucune photo. Prends-en une avec la console ou mets-la dans le dossier « photos ».", "No picture. Take one with the console or put one in the \"photos\" folder.", "No hay fotos. Haz una con la consola o ponla en la carpeta «photos».", "Kein Bild. Nimm eins mit der Konsole auf oder lege es in den Ordner „photos“.", "Nessuna foto. Scattane una con la console o mettila nella cartella «photos»."},
    {"Compte retiré de cette console.", "Account removed from this console.", "Cuenta eliminada de esta consola.", "Konto von dieser Konsole entfernt.", "Account rimosso da questa console."},
    {"Six comptes au maximum. Déconnecte-en un d'abord.", "Six accounts at most. Disconnect one first.", "Seis cuentas como máximo. Desconecta una antes.", "Höchstens sechs Konten. Trenne zuerst eins.", "Massimo sei account. Prima scollegane uno."},
    // QR code et liaison
    {"Scanne-moi !", "Scan me!", "¡Escanéame!", "Scann mich!", "Scansionami!"},
    {"avec l'appareil photo", "with the camera", "con la cámara", "mit der Kamera", "con la fotocamera"},
    {"de ton téléphone,", "of your phone,", "de tu teléfono,", "deines Handys,", "del tuo telefono,"},
    {"de ton téléphone.", "of your phone.", "de tu teléfono.", "deines Handys.", "del tuo telefono."},
    {"sur le même Wi-Fi.", "on the same Wi-Fi.", "en el mismo Wi-Fi.", "im selben WLAN.", "sullo stesso Wi-Fi."},
    {"Ou tape :", "Or type:", "O escribe:", "Oder tippe:", "Oppure scrivi:"},
    {"Code pour le PC :", "Code for the PC:", "Código para el PC:", "Code für den PC:", "Codice per il PC:"},
    {"Relier ton compte", "Link your account", "Vincular tu cuenta", "Konto verknüpfen", "Collega il tuo account"},
    {"Scanne le QR code du haut.", "Scan the QR code above.", "Escanea el código QR de arriba.", "Scanne den QR-Code oben.", "Scansiona il codice QR in alto."},
    {"Connecte-toi sur le site d'Amazon.", "Sign in on the Amazon website.", "Inicia sesión en la web de Amazon.", "Melde dich bei Amazon an.", "Accedi al sito di Amazon."},
    {"Colle l'adresse de la page d'arrivée.", "Paste the final page address.", "Pega la dirección de la página final.", "Füge die Adresse der Zielseite ein.", "Incolla l'indirizzo della pagina finale."},
    {"Fermer", "Close", "Cerrar", "Schließen", "Chiudi"},
    {"Scanne le QR code du haut et connecte-toi avec ce compte Amazon pour voir ou gérer ton abonnement Prime.", "Scan the QR code above and sign in with this Amazon account to view or manage your Prime membership.", "Escanea el código QR de arriba e inicia sesión con esta cuenta de Amazon para ver o gestionar tu suscripción Prime.", "Scanne den QR-Code oben und melde dich mit diesem Amazon-Konto an, um dein Prime-Abo zu sehen oder zu verwalten.", "Scansiona il codice QR in alto e accedi con questo account Amazon per vedere o gestire il tuo abbonamento Prime."},
    {"Scanne le QR code du haut pour ouvrir la recherche sur ton téléphone.", "Scan the QR code above to open the search on your phone.", "Escanea el código QR de arriba para abrir la búsqueda en tu teléfono.", "Scanne den QR-Code oben, um die Suche auf deinem Handy zu öffnen.", "Scansiona il codice QR in alto per aprire la ricerca sul telefono."},
    {"Scanne le QR code du haut et connecte-toi avec le même compte Amazon. Touche « Activer », puis suis les étapes si la skill demande un compte. Ferme ensuite cette page : la liste se mettra à jour.", "Scan the QR code above and sign in with the same Amazon account. Tap \"Enable\", then follow the steps if the skill needs an account. Then close this page: the list will update.", "Escanea el código QR de arriba e inicia sesión con la misma cuenta de Amazon. Toca «Activar» y sigue los pasos si la skill pide una cuenta. Luego cierra esta página: la lista se actualizará.", "Scanne den QR-Code oben und melde dich mit demselben Amazon-Konto an. Tippe auf „Aktivieren“ und folge den Schritten, falls der Skill ein Konto braucht. Schließe dann diese Seite: Die Liste wird aktualisiert.", "Scansiona il codice QR in alto e accedi con lo stesso account Amazon. Tocca «Attiva», poi segui i passaggi se la skill richiede un account. Infine chiudi questa pagina: l'elenco si aggiornerà."},
    {"Bienvenue ! Relie ton compte Amazon dans Réglages.", "Welcome! Link your Amazon account in Settings.", "¡Bienvenido! Vincula tu cuenta de Amazon en Ajustes.", "Willkommen! Verknüpfe dein Amazon-Konto in Optionen.", "Benvenuto! Collega il tuo account Amazon in Opzioni."},
    {"Relie d'abord ton compte dans Réglages.", "First link your account in Settings.", "Primero vincula tu cuenta en Ajustes.", "Verknüpfe zuerst dein Konto in Optionen.", "Prima collega il tuo account in Opzioni."},
    {"Relie d'abord ton compte.", "Link your account first.", "Primero vincula tu cuenta.", "Verknüpfe zuerst dein Konto.", "Prima collega il tuo account."},
    {"Compte relié. Dis « Alexa » !", "Account linked. Say \"Alexa\"!", "Cuenta vinculada. ¡Di «Alexa»!", "Konto verknüpft. Sag „Alexa“!", "Account collegato. Di' «Alexa»!"},
    {"PC synchronisé. Il peut maintenant marcher sans la 3DS.", "PC synced. It can now work without the 3DS.", "PC sincronizado. Ya puede funcionar sin la 3DS.", "PC synchronisiert. Er funktioniert jetzt ohne den 3DS.", "PC sincronizzato. Ora può funzionare senza il 3DS."},
    // États et messages
    {"Démarrage...", "Starting...", "Iniciando...", "Startet...", "Avvio..."},
    {"Connexion à Alexa...", "Connecting to Alexa...", "Conectando con Alexa...", "Verbinde mit Alexa...", "Connessione ad Alexa..."},
    {"En attente du téléphone...", "Waiting for the phone...", "Esperando al teléfono...", "Warte auf das Handy...", "In attesa del telefono..."},
    {"Hors ligne", "Offline", "Sin conexión", "Offline", "Offline"},
    {"Alexa réfléchit...", "Alexa is thinking...", "Alexa está pensando...", "Alexa denkt nach...", "Alexa sta pensando..."},
    {"J'attends la réponse...", "Waiting for the answer...", "Esperando la respuesta...", "Warte auf die Antwort...", "Attendo la risposta..."},
    {"Reconnaissance vocale...", "Recognizing speech...", "Reconociendo la voz...", "Spracherkennung...", "Riconoscimento vocale..."},
    {"Envoi à %...", "Sending to %...", "Enviando a %...", "Sende an %...", "Invio a %..."},
    {"Envoyé à %.", "Sent to %.", "Enviado a %.", "An % gesendet.", "Inviato a %."},
    {"Pas de Wi-Fi. Active-le, puis relance l'application.", "No Wi-Fi. Turn it on, then restart the app.", "Sin Wi-Fi. Actívalo y reinicia la aplicación.", "Kein WLAN. Schalte es ein und starte die App neu.", "Nessun Wi-Fi. Attivalo e riavvia l'app."},
    {"Impossible de démarrer le réseau. Vérifie le Wi-Fi, puis relance l'application.", "Cannot start the network. Check the Wi-Fi, then restart the app.", "No se puede iniciar la red. Comprueba el Wi-Fi y reinicia la aplicación.", "Netzwerk kann nicht starten. Prüfe das WLAN und starte die App neu.", "Impossibile avviare la rete. Controlla il Wi-Fi e riavvia l'app."},
    {"Pas de réponse directe (%).", "No direct answer (%).", "Sin respuesta directa (%).", "Keine direkte Antwort (%).", "Nessuna risposta diretta (%)."},
    {"Alexa n'a rien répondu", "Alexa did not answer", "Alexa no respondió", "Alexa hat nicht geantwortet", "Alexa non ha risposto"},
    {"pas de connexion", "no connection", "sin conexión", "keine Verbindung", "nessuna connessione"},
    {"C'est noté.", "Got it.", "Anotado.", "Notiert.", "Fatto."},
    {"C'est fait.", "Done.", "Hecho.", "Erledigt.", "Fatto."},
    {"Réponse reçue, mais le son ne marche pas.", "Answer received, but sound is not working.", "Respuesta recibida, pero el sonido no funciona.", "Antwort erhalten, aber der Ton geht nicht.", "Risposta ricevuta, ma l'audio non funziona."},
    {"Micro indisponible.", "Microphone unavailable.", "Micrófono no disponible.", "Mikrofon nicht verfügbar.", "Microfono non disponibile."},
    {"Astuce : Amazon ne me dit pas ce que tu demandes à la voix. Pour les minuteurs vocaux et les images, ajoute une clé vocale gratuite (Réglages, Compte) ou écris ta demande.", "Tip: Amazon does not tell me what you ask by voice. For voice timers and pictures, add a free voice key (Settings, Account) or type your request.", "Consejo: Amazon no me dice lo que pides por voz. Para los timers por voz y las imágenes, añade una clave de voz gratuita (Ajustes, Cuenta) o escribe tu petición.", "Tipp: Amazon verrät mir nicht, was du sagst. Für Timer per Stimme und Bilder füge einen kostenlosen Sprachschlüssel hinzu (Optionen, Konto) oder schreibe deine Frage.", "Suggerimento: Amazon non mi dice cosa chiedi a voce. Per i timer vocali e le immagini aggiungi una chiave vocale gratuita (Opzioni, Account) o scrivi la richiesta."},
    {"Pour parler à cet appareil, il faut une clé vocale (Réglages, Compte). Avec le premier appareil de la liste, pas besoin.", "To speak to this device you need a voice key (Settings, Account). Not needed with the first device in the list.", "Para hablar a este dispositivo hace falta una clave de voz (Ajustes, Cuenta). Con el primero de la lista no es necesario.", "Für dieses Gerät brauchst du einen Sprachschlüssel (Optionen, Konto). Beim ersten Gerät der Liste nicht.", "Per parlare a questo dispositivo serve una chiave vocale (Opzioni, Account). Con il primo dell'elenco non serve."},
    {"Appareil introuvable. Touche « Actualiser » dans Appareils.", "Device not found. Tap \"Refresh\" in Devices.", "Dispositivo no encontrado. Toca «Actualizar» en Dispositivos.", "Gerät nicht gefunden. Tippe in Geräte auf „Aktualisieren“.", "Dispositivo non trovato. Tocca «Aggiorna» in Dispositivi."},
    {"Alexa n'a pas pu lire l'étape.", "Alexa could not read the step.", "Alexa no pudo leer el paso.", "Alexa konnte den Schritt nicht vorlesen.", "Alexa non ha potuto leggere il passaggio."},
    {"Amazon a refusé la demande.", "Amazon refused the request.", "Amazon rechazó la petición.", "Amazon hat die Anfrage abgelehnt.", "Amazon ha rifiutato la richiesta."},
    {"Amazon n'a pas donné la liste des appareils.", "Amazon did not give the device list.", "Amazon no dio la lista de dispositivos.", "Amazon hat keine Geräteliste geliefert.", "Amazon non ha fornito l'elenco dei dispositivi."},
    {"Amazon n'a pas donné la liste des skills.", "Amazon did not give the skill list.", "Amazon no dio la lista de skills.", "Amazon hat keine Skill-Liste geliefert.", "Amazon non ha fornito l'elenco delle skill."},
    {"Amazon ne reconnaît plus cette 3DS. Relie ton compte (SELECT).", "Amazon no longer recognizes this 3DS. Link your account (SELECT).", "Amazon ya no reconoce esta 3DS. Vincula tu cuenta (SELECT).", "Amazon erkennt diesen 3DS nicht mehr. Verknüpfe dein Konto (SELECT).", "Amazon non riconosce più questo 3DS. Collega il tuo account (SELECT)."},
    {"Cette adresse ne contient pas le code d'Amazon. Copie l'adresse complète de la page d'arrivée (elle contient « maplanding »).", "This address does not contain the Amazon code. Copy the full address of the final page (it contains \"maplanding\").", "Esta dirección no contiene el código de Amazon. Copia la dirección completa de la página final (contiene «maplanding»).", "Diese Adresse enthält den Amazon-Code nicht. Kopiere die vollständige Adresse der Zielseite (sie enthält „maplanding“).", "Questo indirizzo non contiene il codice di Amazon. Copia l'indirizzo completo della pagina finale (contiene «maplanding»)."},
    {"Connexion expirée. Recommence à l'étape 1.", "Sign-in expired. Start again at step 1.", "Sesión caducada. Vuelve al paso 1.", "Anmeldung abgelaufen. Beginne wieder bei Schritt 1.", "Accesso scaduto. Ricomincia dal passaggio 1."},
    {"Clé de reconnaissance vocale refusée.", "Voice key refused.", "Clave de voz rechazada.", "Sprachschlüssel abgelehnt.", "Chiave vocale rifiutata."},
    {"Générateur aléatoire indisponible.", "Random generator unavailable.", "Generador aleatorio no disponible.", "Zufallsgenerator nicht verfügbar.", "Generatore casuale non disponibile."},
    {"Je n'ai rien entendu.", "I heard nothing.", "No he oído nada.", "Ich habe nichts gehört.", "Non ho sentito nulla."},
    {"Liste des appareils illisible.", "Unreadable device list.", "Lista de dispositivos ilegible.", "Geräteliste nicht lesbar.", "Elenco dispositivi illeggibile."},
    {"Listes illisibles.", "Unreadable lists.", "Listas ilegibles.", "Listen nicht lesbar.", "Liste illeggibili."},
    {"Texte invalide.", "Invalid text.", "Texto no válido.", "Ungültiger Text.", "Testo non valido."},
    {"Réseau indisponible.", "Network unavailable.", "Red no disponible.", "Netzwerk nicht verfügbar.", "Rete non disponibile."},
    {"Impossible d'ouvrir la page de connexion.", "Cannot open the sign-in page.", "No se puede abrir la página de conexión.", "Anmeldeseite kann nicht geöffnet werden.", "Impossibile aprire la pagina di accesso."},
    {"Connexion à Amazon : %", "Connecting to Amazon: %", "Conexión con Amazon: %", "Verbindung zu Amazon: %", "Connessione ad Amazon: %"},
    {"Connexion à Alexa : %", "Connecting to Alexa: %", "Conexión con Alexa: %", "Verbindung zu Alexa: %", "Connessione ad Alexa: %"},
    // Appareils
    {"Actualiser", "Refresh", "Actualizar", "Aktualisieren", "Aggiorna"},
    {"En ligne", "Online", "En línea", "Online", "Online"},
    {"En ligne, sans garantie de réponse", "Online, may not answer", "En línea, puede no responder", "Online, antwortet evtl. nicht", "Online, potrebbe non rispondere"},
    {"Répond ici, avec la voix d'Alexa", "Answers here, with Alexa's voice", "Responde aquí, con la voz de Alexa", "Antwortet hier mit Alexas Stimme", "Risponde qui, con la voce di Alexa"},
    // Maison
    {"Détecter", "Detect", "Detectar", "Suchen", "Rileva"},
    {"Allumé", "On", "Encendido", "An", "Acceso"},
    {"Éteint", "Off", "Apagado", "Aus", "Spento"},
    {"Lecture seule", "Read only", "Solo lectura", "Nur lesen", "Sola lettura"},
    {"% · couleurs", "% · colors", "% · colores", "% · Farben", "% · colori"},
    {"% · réglé sur %", "% · set to %", "% · fijado en %", "% · eingestellt auf %", "% · impostato su %"},
    {"réglé sur %", "set to %", "fijado en %", "eingestellt auf %", "impostato su %"},
    {"Actuellement : %", "Currently: %", "Ahora: %", "Aktuell: %", "Attualmente: %"},
    {"Scène : toucher pour lancer", "Scene: tap to run", "Escena: toca para activar", "Szene: zum Starten tippen", "Scena: tocca per avviare"},
    {"Scène « % » lancée.", "Scene \"%\" started.", "Escena «%» activada.", "Szene „%“ gestartet.", "Scena «%» avviata."},
    {"Aucun appareil connecté. Ajoute la skill de ta marque (Plus, Skills), puis touche Détecter.", "No smart device. Add your brand's skill (More, Skills), then tap Detect.", "Ningún dispositivo conectado. Añade la skill de tu marca (Más, Skills) y toca Detectar.", "Kein Smart-Home-Gerät. Füge den Skill deiner Marke hinzu (Mehr, Skills) und tippe auf Suchen.", "Nessun dispositivo connesso. Aggiungi la skill della tua marca (Altro, Skills), poi tocca Rileva."},
    {"Recherche d'appareils lancée. Reviens sur Maison dans une minute.", "Searching for devices. Come back to House in a minute.", "Buscando dispositivos. Vuelve a Casa en un minuto.", "Gerätesuche läuft. Schau in einer Minute wieder bei Zuhause vorbei.", "Ricerca dispositivi avviata. Torna su Casa tra un minuto."},
    // Listes et notes
    {"% éléments", "% items", "% elementos", "% Einträge", "% elementi"},
    {"% élément", "% item", "% elemento", "% Eintrag", "% elemento"},
    {"Ajouter", "Add", "Añadir", "Neu", "Aggiungi"},
    {"Aucune liste.", "No list.", "Ninguna lista.", "Keine Liste.", "Nessuna lista."},
    {"Liste vide. Touche Ajouter.", "Empty list. Tap Add.", "Lista vacía. Toca Añadir.", "Leere Liste. Tippe auf Neu.", "Lista vuota. Tocca Aggiungi."},
    {"Supprimer les éléments cochés (%)", "Delete checked items (%)", "Eliminar los marcados (%)", "Abgehakte löschen (%)", "Elimina i selezionati (%)"},
    {"Que veux-tu ajouter ?", "What do you want to add?", "¿Qué quieres añadir?", "Was möchtest du hinzufügen?", "Cosa vuoi aggiungere?"},
    {"Aucune note. Les deux premières s'affichent sur l'écran de repos.", "No notes. The first two show on the idle screen.", "Sin notas. Las dos primeras se ven en la pantalla de reposo.", "Keine Notizen. Die ersten zwei erscheinen auf dem Ruhebildschirm.", "Nessuna nota. Le prime due appaiono nella schermata di riposo."},
    {"Écris ta note", "Write your note", "Escribe tu nota", "Schreibe deine Notiz", "Scrivi la tua nota"},
    {"Modifier la note", "Edit the note", "Editar la nota", "Notiz bearbeiten", "Modifica la nota"},
    // Clavier
    {"Annuler", "Cancel", "Cancelar", "Abbrechen", "Annulla"},
    {"Valider", "OK", "Aceptar", "OK", "OK"},
    {"Envoyer", "Send", "Enviar", "Senden", "Invia"},
    {"Enregistrer", "Save", "Guardar", "Speichern", "Salva"},
    {"Chercher", "Search", "Buscar", "Suchen", "Cerca"},
    {"Que veux-tu dire à Alexa ?", "What do you want to say to Alexa? (in French)", "¿Qué quieres decirle a Alexa? (en francés)", "Was möchtest du Alexa sagen? (auf Französisch)", "Cosa vuoi dire ad Alexa? (in francese)"},
    {"Ta réponse", "Your answer", "Tu respuesta", "Deine Antwort", "La tua risposta"},
    {"Nouvelle commande pour ce raccourci", "New command for this shortcut (in French)", "Nuevo comando para este atajo (en francés)", "Neuer Befehl für diese Taste (auf Französisch)", "Nuovo comando per questa scorciatoia (in francese)"},
    // Routines et skills
    {"Toucher pour lancer", "Tap to run", "Toca para iniciar", "Zum Starten tippen", "Tocca per avviare"},
    {"Aucune routine. Crée-les dans l'application Alexa du téléphone : elles apparaîtront ici.", "No routines. Create them in the Alexa app on your phone: they will show up here.", "Ninguna rutina. Créalas en la app Alexa del teléfono: aparecerán aquí.", "Keine Routinen. Erstelle sie in der Alexa-App auf dem Handy: Sie erscheinen dann hier.", "Nessuna routine. Creale nell'app Alexa del telefono: appariranno qui."},
    {"Routine « % » lancée.", "Routine \"%\" started.", "Rutina «%» iniciada.", "Routine „%“ gestartet.", "Routine «%» avviata."},
    {"Activée", "Enabled", "Activada", "Aktiviert", "Attiva"},
    {"Suggestion", "Suggestion", "Sugerencia", "Vorschlag", "Suggerimento"},
    {"Ouvrir la skill", "Open the skill", "Abrir la skill", "Skill öffnen", "Apri la skill"},
    {"Activer", "Enable", "Activar", "Aktivieren", "Attiva"},
    {"Connecter un compte", "Connect an account", "Conectar una cuenta", "Konto verbinden", "Collega un account"},
    {"Voir sur Amazon", "View on Amazon", "Ver en Amazon", "Bei Amazon ansehen", "Vedi su Amazon"},
    {"QR code vers la page de la skill", "QR code to the skill page", "Código QR de la skill", "QR-Code zur Skill-Seite", "Codice QR della skill"},
    {"Désactiver", "Disable", "Desactivar", "Deaktivieren", "Disattiva"},
    {"Se fait aussi sur la page de la skill", "Also done on the skill page", "También en la página de la skill", "Geht auch auf der Skill-Seite", "Anche dalla pagina della skill"},
    {"Nom de la skill à chercher", "Name of the skill", "Nombre de la skill", "Name des Skills", "Nome della skill"},
    // Recettes
    {"Plus de recettes sur Marmiton", "More recipes on Marmiton", "Más recetas en Marmiton", "Mehr Rezepte auf Marmiton", "Altre ricette su Marmiton"},
    {"QR code pour ton téléphone", "QR code for your phone", "Código QR para tu teléfono", "QR-Code für dein Handy", "Codice QR per il telefono"},
    {"Favorite", "Favorite", "Favorita", "Favorit", "Preferita"},
    {"Idée", "Idea", "Idea", "Idee", "Idea"},
    {"Quel plat veux-tu cuisiner ?", "What do you want to cook? (in French)", "¿Qué quieres cocinar? (en francés)", "Was möchtest du kochen? (auf Französisch)", "Cosa vuoi cucinare? (in francese)"},
    {"Ingrédients", "Ingredients", "Ingredientes", "Zutaten", "Ingredienti"},
    {"Étape % sur %", "Step % of %", "Paso % de %", "Schritt % von %", "Passo % di %"},
    {"% étapes", "% steps", "% pasos", "% Schritte", "% passaggi"},
    {"Minuteur de %", "Timer: %", "Timer: %", "Timer: %", "Timer: %"},
    {"Ajouter à ma liste de courses", "Add to shopping list", "Añadir a la compra", "Auf die Einkaufsliste", "Aggiungi alla spesa"},
    {"Avant", "Back", "Atrás", "Zurück", "Indietro"},
    {"Lire", "Read", "Leer", "Vorlesen", "Leggi"},
    {"Suite", "Next", "Seguir", "Weiter", "Avanti"},
    {"Terminé", "Done", "Listo", "Fertig", "Fine"},
    {"Ajout des ingrédients...", "Adding the ingredients...", "Añadiendo los ingredientes...", "Zutaten werden hinzugefügt...", "Aggiunta degli ingredienti..."},
    {"% ingrédients ajoutés à ta liste de courses.", "% ingredients added to your shopping list.", "% ingredientes añadidos a la compra.", "% Zutaten auf der Einkaufsliste.", "% ingredienti aggiunti alla spesa."},
    {"Ajout impossible. %", "Could not add. %", "No se pudo añadir. %", "Hinzufügen nicht möglich. %", "Impossibile aggiungere. %"},
    {"Aucune recette trouvée pour « % ».", "No recipe found for \"%\".", "Ninguna receta para «%».", "Kein Rezept für „%“ gefunden.", "Nessuna ricetta per «%»."},
    {"Cette page n'est pas une recette complète.", "This page is not a complete recipe.", "Esta página no es una receta completa.", "Diese Seite ist kein vollständiges Rezept.", "Questa pagina non è una ricetta completa."},
    {"Recettes inaccessibles. Vérifie le Wi-Fi.", "Recipes unavailable. Check the Wi-Fi.", "Recetas no disponibles. Comprueba el Wi-Fi.", "Rezepte nicht erreichbar. Prüfe das WLAN.", "Ricette non disponibili. Controlla il Wi-Fi."},
    {"Wikilivres est très demandé. Réessaie dans une minute.", "Wikibooks is busy. Try again in a minute.", "Wikilibros está saturado. Inténtalo en un minuto.", "Wikibooks ist ausgelastet. Versuche es in einer Minute.", "Wikibooks è molto richiesto. Riprova tra un minuto."},
    {"Wikilivres, CC BY-SA", "Wikibooks (French), CC BY-SA", "Wikilibros (francés), CC BY-SA", "Wikibooks (Französisch), CC BY-SA", "Wikibooks (francese), CC BY-SA"},
    // Actualités et calendrier
    {"Rubrique", "Section", "Sección", "Rubrik", "Sezione"},
    {"À la une", "Top stories", "Portada", "Topthemen", "In primo piano"},
    {"France", "France", "Francia", "Frankreich", "Francia"},
    {"Monde", "World", "Mundo", "Welt", "Mondo"},
    {"Sports", "Sports", "Deportes", "Sport", "Sport"},
    {"Culture", "Culture", "Cultura", "Kultur", "Cultura"},
    {"Sciences", "Science", "Ciencia", "Wissenschaft", "Scienze"},
    {"Aucune actualité.", "No news.", "Sin noticias.", "Keine Nachrichten.", "Nessuna notizia."},
    {"Actualités inaccessibles.", "News unavailable.", "Noticias no disponibles.", "Nachrichten nicht erreichbar.", "Notizie non disponibili."},
    {"Configurer", "Set up", "Configurar", "Einrichten", "Configura"},
    {"Touche Configurer, puis colle le lien iCal de ton agenda à l'étape 4 de la page.", "Tap Set up, then paste your calendar's iCal link at step 4 of the page.", "Toca Configurar y pega el enlace iCal de tu agenda en el paso 4 de la página.", "Tippe auf Einrichten und füge den iCal-Link deines Kalenders in Schritt 4 der Seite ein.", "Tocca Configura, poi incolla il link iCal della tua agenda al passaggio 4 della pagina."},
    {"Rien de prévu dans les 30 prochains jours.", "Nothing planned in the next 30 days.", "Nada previsto en los próximos 30 días.", "Nichts geplant in den nächsten 30 Tagen.", "Niente in programma nei prossimi 30 giorni."},
    {"Calendrier inaccessible. Vérifie le lien iCal.", "Calendar unavailable. Check the iCal link.", "Calendario no disponible. Comprueba el enlace iCal.", "Kalender nicht erreichbar. Prüfe den iCal-Link.", "Calendario non disponibile. Controlla il link iCal."},
    // Ambiance et idées
    {"Arrêter", "Stop", "Parar", "Stopp", "Ferma"},
    {"Arrêt automatique", "Sleep timer", "Apagado automático", "Einschlaftimer", "Spegnimento automatico"},
    {"Dans % min", "In % min", "En % min", "In % Min.", "Tra % min"},
    {"Son d'ambiance", "Ambient sound", "Sonido ambiente", "Hintergrundklang", "Suono ambientale"},
    {"Pluie", "Rain", "Lluvia", "Regen", "Pioggia"},
    {"Vagues", "Waves", "Olas", "Wellen", "Onde"},
    {"Vent", "Wind", "Viento", "Wind", "Vento"},
    {"Feu de cheminée", "Fireplace", "Chimenea", "Kaminfeuer", "Camino"},
    {"Bruit blanc", "White noise", "Ruido blanco", "Weißes Rauschen", "Rumore bianco"},
    {"Bruit brun", "Brown noise", "Ruido marrón", "Braunes Rauschen", "Rumore marrone"},
    {"Les infos du jour", "Today's news", "Noticias del día", "Nachrichten des Tages", "Notizie del giorno"},
    {"La météo de demain", "Tomorrow's weather", "El tiempo de mañana", "Wetter von morgen", "Meteo di domani"},
    {"Une blague", "A joke", "Un chiste", "Ein Witz", "Una barzelletta"},
    {"Une recette", "A recipe", "Una receta", "Ein Rezept", "Una ricetta"},
    {"Une histoire", "A story", "Un cuento", "Eine Geschichte", "Una storia"},
    {"Le fait du jour", "Fact of the day", "Dato del día", "Fakt des Tages", "Fatto del giorno"},
    {"Ce jour dans l'histoire", "This day in history", "Un día como hoy", "Heute in der Geschichte", "Accadde oggi"},
    {"Mon agenda", "My calendar", "Mi agenda", "Mein Kalender", "La mia agenda"},
    {"Mes commandes Amazon", "My Amazon orders", "Mis pedidos de Amazon", "Meine Amazon-Bestellungen", "I miei ordini Amazon"},
    {"Mes notifications", "My notifications", "Mis notificaciones", "Meine Benachrichtigungen", "Le mie notifiche"},
    {"Pile ou face", "Heads or tails", "Cara o cruz", "Kopf oder Zahl", "Testa o croce"},
    {"Lancer un dé", "Roll a die", "Tirar un dado", "Würfeln", "Lancia un dado"},
    {"Un quiz", "A quiz", "Un quiz", "Ein Quiz", "Un quiz"},
    {"Chante une chanson", "Sing a song", "Canta una canción", "Sing ein Lied", "Canta una canzone"},
    {"Bruit de pluie", "Rain sounds", "Sonido de lluvia", "Regengeräusche", "Rumore di pioggia"},
    {"Un compliment", "A compliment", "Un cumplido", "Ein Kompliment", "Un complimento"},
    {"Que sais-tu faire ?", "What can you do?", "¿Qué sabes hacer?", "Was kannst du?", "Cosa sai fare?"},
    // Météo
    {"Météo", "Weather", "El tiempo", "Wetter", "Meteo"},
    {"Max %   Min %", "High %   Low %", "Máx %   Mín %", "Max %   Min %", "Max %   Min %"},
    {"Précise la ville pour voir la fiche météo.", "Name the city to see the weather card.", "Di la ciudad para ver la ficha del tiempo.", "Nenne die Stadt, um die Wetterkarte zu sehen.", "Indica la città per vedere la scheda meteo."},
    {"Ciel dégagé", "Clear sky", "Cielo despejado", "Klarer Himmel", "Cielo sereno"},
    {"Quelques nuages", "Some clouds", "Algunas nubes", "Leicht bewölkt", "Poco nuvoloso"},
    {"Couvert", "Overcast", "Cubierto", "Bedeckt", "Coperto"},
    {"Brouillard", "Fog", "Niebla", "Nebel", "Nebbia"},
    {"Bruine", "Drizzle", "Llovizna", "Nieselregen", "Pioviggine"},
    {"Neige", "Snow", "Nieve", "Schnee", "Neve"},
    {"Averses", "Showers", "Chubascos", "Schauer", "Rovesci"},
    {"Averses de neige", "Snow showers", "Chubascos de nieve", "Schneeschauer", "Rovesci di neve"},
    {"Orage", "Thunderstorm", "Tormenta", "Gewitter", "Temporale"},
    {"Dim", "Sun", "Dom", "So", "Dom"},
    {"Lun", "Mon", "Lun", "Mo", "Lun"},
    {"Mar", "Tue", "Mar", "Di", "Mar"},
    {"Mer", "Wed", "Mié", "Mi", "Mer"},
    {"Jeu", "Thu", "Jue", "Do", "Gio"},
    {"Ven", "Fri", "Vie", "Fr", "Ven"},
    {"Sam", "Sat", "Sáb", "Sa", "Sab"},
    {"Aujourd'hui", "Today", "Hoy", "Heute", "Oggi"},
    {"Demain", "Tomorrow", "Mañana", "Morgen", "Domani"},
    // Diagnostic
    {"Dernière demande à Alexa", "Last request to Alexa", "Última petición a Alexa", "Letzte Anfrage an Alexa", "Ultima richiesta ad Alexa"},
    {"Aucune demande pour l'instant.", "No request yet.", "Ninguna petición todavía.", "Noch keine Anfrage.", "Ancora nessuna richiesta."},
    {"Demande", "Request", "Petición", "Anfrage", "Richiesta"},
    {"à la voix", "by voice", "por voz", "per Sprache", "a voce"},
    {"au clavier", "typed", "escrita", "getippt", "scritta"},
    {"Phrase connue", "Sentence known", "Frase conocida", "Satz bekannt", "Frase nota"},
    {"Réponse écrite", "Written answer", "Respuesta escrita", "Antworttext", "Risposta scritta"},
    {"Minuteur compris", "Timer understood", "Timer entendido", "Timer erkannt", "Timer capito"},
    {"Voix reçue", "Voice received", "Voz recibida", "Stimme empfangen", "Voce ricevuta"},
    {"Minuteur envoyé par Alexa", "Timer sent by Alexa", "Timer enviado por Alexa", "Timer von Alexa gesendet", "Timer inviato da Alexa"},
    {"Minuteurs en cours (Alexa)", "Running timers (Alexa)", "Timers activos (Alexa)", "Laufende Timer (Alexa)", "Timer attivi (Alexa)"},
    {"Fiche", "Card", "Ficha", "Karte", "Scheda"},
    {"Images", "Pictures", "Imágenes", "Bilder", "Immagini"},
    {"Alexa attend une suite", "Alexa expects a reply", "Alexa espera respuesta", "Alexa erwartet eine Antwort", "Alexa attende una risposta"},
    {"Clé vocale", "Voice key", "Clave de voz", "Sprachschlüssel", "Chiave vocale"},
    {"clé vocale", "voice key", "clave de voz", "Sprachschlüssel", "chiave vocale"},
    {"historique Amazon", "Amazon history", "historial de Amazon", "Amazon-Verlauf", "cronologia Amazon"},
    {"clavier", "keyboard", "teclado", "Tastatur", "tastiera"},
    {"oui", "yes", "sí", "ja", "sì"},
    {"non", "no", "no", "nein", "no"},
    // Page web de liaison, sur le téléphone
    {"1. Se connecter à Amazon", "1. Sign in to Amazon", "1. Iniciar sesión en Amazon", "1. Bei Amazon anmelden", "1. Accedi ad Amazon"},
    {"Un compte est déjà relié. Tu peux en relier un autre.", "An account is already linked. You can link another one.", "Ya hay una cuenta vinculada. Puedes vincular otra.", "Ein Konto ist schon verknüpft. Du kannst ein anderes verknüpfen.", "Un account è già collegato. Puoi collegarne un altro."},
    {"La connexion se fait sur le site d'Amazon. La 3DS ne voit pas ton mot de passe.", "You sign in on the Amazon website. The 3DS never sees your password.", "Inicias sesión en la web de Amazon. La 3DS no ve tu contraseña.", "Du meldest dich auf der Amazon-Website an. Der 3DS sieht dein Passwort nicht.", "L'accesso avviene sul sito di Amazon. Il 3DS non vede la tua password."},
    {"Ouvrir Amazon", "Open Amazon", "Abrir Amazon", "Amazon öffnen", "Apri Amazon"},
    {"Si l'appli Amazon s'ouvre à la place, appuie longtemps sur le bouton et choisis « nouvel onglet ».", "If the Amazon app opens instead, press and hold the button and choose \"new tab\".", "Si se abre la app de Amazon, mantén pulsado el botón y elige «nueva pestaña».", "Falls sich die Amazon-App öffnet, halte die Taste gedrückt und wähle „neuer Tab“.", "Se si apre l'app Amazon, tieni premuto il pulsante e scegli «nuova scheda»."},
    {"2. Coller l'adresse d'arrivée", "2. Paste the final address", "2. Pegar la dirección final", "2. Zieladresse einfügen", "2. Incolla l'indirizzo finale"},
    {"Après la connexion, une page blanche ou « introuvable » s'affiche : c'est normal. Copie toute son adresse (elle contient <b>maplanding</b>), puis colle-la ici.", "After signing in, a blank or \"not found\" page appears: this is normal. Copy its full address (it contains <b>maplanding</b>), then paste it here.", "Tras iniciar sesión aparece una página en blanco o «no encontrada»: es normal. Copia toda su dirección (contiene <b>maplanding</b>) y pégala aquí.", "Nach der Anmeldung erscheint eine leere oder „nicht gefundene“ Seite: Das ist normal. Kopiere ihre ganze Adresse (sie enthält <b>maplanding</b>) und füge sie hier ein.", "Dopo l'accesso appare una pagina bianca o «non trovata»: è normale. Copia tutto l'indirizzo (contiene <b>maplanding</b>) e incollalo qui."},
    {"Relier la 3DS", "Link the 3DS", "Vincular la 3DS", "3DS verknüpfen", "Collega il 3DS"},
    {"3. Voix (facultatif)", "3. Voice (optional)", "3. Voz (opcional)", "3. Sprache (optional)", "3. Voce (facoltativo)"},
    {"Pour parler dans le micro, il faut une clé d'un service de reconnaissance vocale compatible OpenAI. Par défaut : Groq (console.groq.com). Tes enregistrements y sont envoyés. Sans clé, tu peux écrire tes commandes.", "To get voice timers and pictures, add a key from an OpenAI-compatible speech recognition service. Default: Groq (console.groq.com). Your recordings are sent there. Without a key, you can type your commands.", "Para los timers por voz y las imágenes, añade una clave de un servicio de reconocimiento de voz compatible con OpenAI. Por defecto: Groq (console.groq.com). Tus grabaciones se envían allí. Sin clave, puedes escribir tus comandos.", "Für Timer per Stimme und Bilder brauchst du einen Schlüssel eines OpenAI-kompatiblen Spracherkennungsdienstes. Standard: Groq (console.groq.com). Deine Aufnahmen werden dorthin gesendet. Ohne Schlüssel kannst du schreiben.", "Per i timer vocali e le immagini serve una chiave di un servizio di riconoscimento vocale compatibile con OpenAI. Predefinito: Groq (console.groq.com). Le registrazioni vengono inviate lì. Senza chiave puoi scrivere i comandi."},
    {"Clé API", "API key", "Clave API", "API-Schlüssel", "Chiave API"},
    {"Clé déjà enregistrée", "Key already saved", "Clave ya guardada", "Schlüssel schon gespeichert", "Chiave già salvata"},
    {"Enregistrer la clé", "Save the key", "Guardar la clave", "Schlüssel speichern", "Salva la chiave"},
    {"4. Calendrier (facultatif)", "4. Calendar (optional)", "4. Calendario (opcional)", "4. Kalender (optional)", "4. Calendario (facoltativo)"},
    {"Colle le lien iCal de ton agenda. Google Agenda : Paramètres, ton agenda, « Adresse secrète au format iCal ». Ce lien donne accès à ton agenda : il reste sur ta carte SD.", "Paste your calendar's iCal link. Google Calendar: Settings, your calendar, \"Secret address in iCal format\". This link gives access to your calendar: it stays on your SD card.", "Pega el enlace iCal de tu agenda. Google Calendar: Configuración, tu calendario, «Dirección secreta en formato iCal». Este enlace da acceso a tu agenda: se queda en tu tarjeta SD.", "Füge den iCal-Link deines Kalenders ein. Google Kalender: Einstellungen, dein Kalender, „Privatadresse im iCal-Format“. Dieser Link gibt Zugriff auf deinen Kalender: Er bleibt auf deiner SD-Karte.", "Incolla il link iCal della tua agenda. Google Calendar: Impostazioni, il tuo calendario, «Indirizzo segreto in formato iCal». Questo link dà accesso alla tua agenda: resta sulla scheda SD."},
    {"Lien déjà enregistré", "Link already saved", "Enlace ya guardado", "Link schon gespeichert", "Link già salvato"},
    {"Enregistrer le lien", "Save the link", "Guardar el enlace", "Link speichern", "Salva il link"},
    {"Un problème ?", "A problem?", "¿Algún problema?", "Ein Problem?", "Un problema?"},
    {"Voir le journal", "View the log", "Ver el registro", "Protokoll ansehen", "Vedi il registro"},
    {"Il ne contient ni jeton ni clé. Copie-le pour demander de l'aide.", "It contains no token or key. Copy it to ask for help.", "No contiene ni tokens ni claves. Cópialo para pedir ayuda.", "Es enthält weder Token noch Schlüssel. Kopiere es, um Hilfe zu bekommen.", "Non contiene token né chiavi. Copialo per chiedere aiuto."},
    {"C'est fait ! Tu peux fermer cette page et reprendre la 3DS.", "Done! You can close this page and go back to the 3DS.", "¡Listo! Puedes cerrar esta página y volver a la 3DS.", "Fertig! Du kannst diese Seite schließen und zum 3DS zurückkehren.", "Fatto! Puoi chiudere questa pagina e tornare al 3DS."},
    {"Clé non enregistrée.", "Key not saved.", "Clave no guardada.", "Schlüssel nicht gespeichert.", "Chiave non salvata."},
    {"Clé enregistrée. Le micro est prêt.", "Key saved. The microphone is ready.", "Clave guardada. El micrófono está listo.", "Schlüssel gespeichert. Das Mikrofon ist bereit.", "Chiave salvata. Il microfono è pronto."},
    {"Lien non enregistré : il doit commencer par https:// ou webcal://", "Link not saved: it must start with https:// or webcal://", "Enlace no guardado: debe empezar por https:// o webcal://", "Link nicht gespeichert: Er muss mit https:// oder webcal:// beginnen", "Link non salvato: deve iniziare con https:// o webcal://"},
    {"Calendrier enregistré.", "Calendar saved.", "Calendario guardado.", "Kalender gespeichert.", "Calendario salvato."},
    {"Retour", "Back", "Volver", "Zurück", "Indietro"},
};

// Compare s au modèle ; les morceaux pris par « % » vont dans part. Deux « % » au plus.
static bool match(const char* m, const std::string& s, std::string part[2])
{
    const char* a = strchr(m, '%');
    if (!a) return s == m;
    const size_t pre = a - m;
    if (s.compare(0, pre, m, pre) != 0 || s.size() < pre) return false;
    const char* b = strchr(a + 1, '%');
    size_t from = pre;
    if (b) {
        const std::string mid(a + 1, b);
        const size_t at = s.find(mid, from);
        if (at == std::string::npos || at == from) return false;
        part[0] = s.substr(from, at - from);
        from = at + mid.size();
    }
    const char* end = (b ? b : a) + 1;
    const size_t n = strlen(end);
    if (s.size() < from + n + 1 || s.compare(s.size() - n, n, end) != 0) return false;
    part[b ? 1 : 0] = s.substr(from, s.size() - n - from);
    return true;
}

static std::string find(const std::string& s, int l, int depth)
{
    for (auto& t : T)
        if (s == t[0]) return t[l];
    if (depth > 2) return s;
    for (auto& t : T) {
        std::string part[2];
        if (!strchr(t[0], '%') || !match(t[0], s, part)) continue;
        std::string o;
        int k = 0;
        for (const char* p = t[l]; *p; p++)
            if (*p == '%') o += find(part[k++], l, depth + 1);
            else o += *p;
        return o;
    }
    return s;
}
std::string tr(const std::string& s)
{
    const int l = s_lang;
    return l && !s.empty() ? find(s, l, 0) : s;
}

std::string lines(const std::string& s)
{
    if (!s_lang) return s;
    std::string o;
    for (size_t p = 0; p <= s.size();) {
        const size_t e = std::min(s.find('\n', p), s.size());
        const std::string x = s.substr(p, e - p);
        const size_t c = x.find(" : ");
        o += (p ? "\n" : "") + (c == std::string::npos ? tr(x) : tr(x.substr(0, c)) + ": " + tr(x.substr(c + 3)));
        p = e + 1;
    }
    return o;
}

std::string date(int w, int d, int m)
{
    static const char* const D[COUNT][7] = {{"dimanche", "lundi", "mardi", "mercredi", "jeudi", "vendredi", "samedi"}, {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"}, {"domingo", "lunes", "martes", "miércoles", "jueves", "viernes", "sábado"},
        {"Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag"}, {"domenica", "lunedì", "martedì", "mercoledì", "giovedì", "venerdì", "sabato"}};
    static const char* const M[COUNT][12] = {{"janvier", "février", "mars", "avril", "mai", "juin", "juillet", "août", "septembre", "octobre", "novembre", "décembre"}, {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"},
        {"enero", "febrero", "marzo", "abril", "mayo", "junio", "julio", "agosto", "septiembre", "octubre", "noviembre", "diciembre"}, {"Januar", "Februar", "März", "April", "Mai", "Juni", "Juli", "August", "September", "Oktober", "November", "Dezember"},
        {"gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno", "luglio", "agosto", "settembre", "ottobre", "novembre", "dicembre"}};
    const int l = s_lang;
    const std::string n = std::to_string(d), day = D[l][w % 7], mon = M[l][m % 12];
    if (l == EN) return day + ", " + mon + " " + n;
    if (l == ES) return day + ", " + n + " de " + mon;
    if (l == DE) return day + ", " + n + ". " + mon;
    return day + " " + n + (l == FR && d == 1 ? "er " : " ") + mon;
}
std::string shortDate(int w, int d, int m)
{
    static const char* const D[COUNT][7] = {{"dim.", "lun.", "mar.", "mer.", "jeu.", "ven.", "sam."}, {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"}, {"dom.", "lun.", "mar.", "mié.", "jue.", "vie.", "sáb."}, {"So.", "Mo.", "Di.", "Mi.", "Do.", "Fr.", "Sa."}, {"dom.", "lun.", "mar.", "mer.", "gio.", "ven.", "sab."}};
    static const char* const M[COUNT][12] = {{"janv.", "févr.", "mars", "avr.", "mai", "juin", "juil.", "août", "sept.", "oct.", "nov.", "déc."}, {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"}, {"ene.", "feb.", "mar.", "abr.", "may.", "jun.", "jul.", "ago.", "sept.", "oct.", "nov.", "dic."},
        {"Jan.", "Feb.", "März", "Apr.", "Mai", "Juni", "Juli", "Aug.", "Sept.", "Okt.", "Nov.", "Dez."}, {"gen.", "feb.", "mar.", "apr.", "mag.", "giu.", "lug.", "ago.", "set.", "ott.", "nov.", "dic."}};
    const int l = s_lang;
    const std::string n = std::to_string(d);
    return std::string(D[l][w % 7]) + " " + (l == EN ? std::string(M[l][m % 12]) + " " + n : n + (l == DE ? ". " : " ") + M[l][m % 12]);
}
} // namespace lang
