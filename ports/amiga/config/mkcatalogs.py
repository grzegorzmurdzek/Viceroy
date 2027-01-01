#!/usr/bin/env python3
"""Writes Catalogs/<language>/ViceroyConfig.catalog (IFF CTLG). English is built in."""
import os, struct

# Same order as the MSG_ enum in ViceroyConfig.c (id = position)
EN = ["Game data", "Choose...", "Screen", "Screen mode", "Picture size", "Sound", "Music",
      "Amiga modules", "Save and play", "Save", "Cancel", "Automatic", "Selected mode",
      "From PC version", "From Amiga version", "Viceroy - settings",
      "There is no VICEROY.PAL in the game data drawer.\nChoose the unpacked COLONIZE drawer.",
      "There are no modules (e.g. Cornwall.MOD) in the Amiga music drawer.",
      "There is no MUSIC drawer with PC music in the game drawer.\nThe game will have no music.",
      "Cannot write the settings file.",
      "Map area", "As original", "Larger", "Largest",
      "Fonts", "Original", "Smooth",
      "Layout", "One window", "Amiga windows on Workbench", "Amiga windows, own screen",
      "Amiga original",
      "There is no Background.pik in the Amiga original drawer.\nThe screen will be plain.",
      # shown on MorphOS in place of the names above
      "MorphOS windows on Ambient", "MorphOS windows, own screen", "Screen backdrop",
      "There is no Background.pik in the screen backdrop drawer.\nThe screen will be plain.",
      "The selected screen mode is smaller than the picture.\nPart of the picture will not be visible."]

TRANSLATIONS = {
 "polski": ("iso-8859-2", ["Dane gry", "Wybierz...", "Ekran", "Tryb ekranu", "Rozmiar obrazu", "Dźwięk", "Muzyka",
      "Moduły Amigi", "Zapisz i graj", "Zapisz", "Anuluj", "Automatycznie", "Wybrany tryb",
      "Z wersji PC", "Z wersji amigowej", "Viceroy - ustawienia",
      "W katalogu z danymi gry nie ma pliku VICEROY.PAL.\nWskaż rozpakowany katalog COLONIZE.",
      "W katalogu z muzyką amigową nie ma modułów (np. Cornwall.MOD).",
      "Brak szuflady MUSIC z muzyką PC w katalogu gry.\nGra będzie bez muzyki.",
      "Nie mogę zapisać pliku ustawień.",
      "Obszar mapy", "Jak w oryginale", "Większy", "Największy",
      "Czcionki", "Oryginalne", "Wygładzone",
      "Widok", "Jedno okno", "Amigowe okna na Workbenchu", "Amigowe okna, własny ekran",
      "Amigowy oryginał",
      "W szufladzie amigowego oryginału nie ma pliku Background.pik.\nEkran będzie bez tła.",
      "Okna MorphOS na Ambiencie", "Okna MorphOS, własny ekran", "Tło ekranu", "W szufladzie tła ekranu nie ma pliku Background.pik.\nEkran będzie bez tła.",
      "Wybrany tryb ekranu jest mniejszy niż obraz.\nCzęść obrazu nie będzie widoczna."]),
 "deutsch": ("iso-8859-1", ["Spieldaten", "Wählen...", "Bildschirm", "Bildschirmmodus", "Bildgröße", "Ton", "Musik",
      "Amiga-Module", "Speichern und spielen", "Speichern", "Abbrechen", "Automatisch", "Gewählter Modus",
      "Aus der PC-Version", "Aus der Amiga-Version", "Viceroy - Einstellungen",
      "Im Ordner der Spieldaten fehlt VICEROY.PAL.\nBitte den entpackten Ordner COLONIZE wählen.",
      "Im Ordner der Amiga-Musik sind keine Module (z. B. Cornwall.MOD).",
      "Im Spielordner fehlt die Schublade MUSIC mit der PC-Musik.\nDas Spiel bleibt ohne Musik.",
      "Die Einstellungen können nicht gespeichert werden.",
      "Kartenausschnitt", "Wie im Original", "Größer", "Am größten",
      "Schrift", "Original", "Geglättet",
      "Ansicht", "Ein Fenster", "Amiga-Fenster auf der Workbench", "Amiga-Fenster, eigener Schirm",
      "Amiga-Original",
      "Im Ordner des Amiga-Originals fehlt Background.pik.\nDer Schirm bleibt ohne Hintergrund.",
      "MorphOS-Fenster auf Ambient", "MorphOS-Fenster, eigener Schirm", "Hintergrundbild", "Im Ordner des Hintergrundbilds fehlt Background.pik.\nDer Schirm bleibt ohne Hintergrund.",
      "Der gewählte Bildschirmmodus ist kleiner als das Bild.\nEin Teil des Bildes wird nicht sichtbar sein."]),
 "français": ("iso-8859-1", ["Données du jeu", "Choisir...", "Écran", "Mode d'écran", "Taille d'image", "Son", "Musique",
      "Modules Amiga", "Enregistrer et jouer", "Enregistrer", "Annuler", "Automatique", "Mode choisi",
      "Version PC", "Version Amiga", "Viceroy - réglages",
      "VICEROY.PAL est absent du tiroir des données.\nChoisissez le tiroir COLONIZE décompressé.",
      "Aucun module (par ex. Cornwall.MOD) dans le tiroir de la musique Amiga.",
      "Le tiroir MUSIC (musique PC) est absent du jeu.\nLe jeu sera sans musique.",
      "Impossible d'enregistrer les réglages.",
      "Zone de carte", "Comme l'original", "Plus grande", "Maximale",
      "Polices", "D'origine", "Lissées",
      "Affichage", "Une fenêtre", "Fenêtres Amiga sur le Workbench", "Fenêtres Amiga, écran propre",
      "Original Amiga",
      "Background.pik est absent du tiroir de l'original Amiga.\nL'écran sera sans fond.",
      "Fenêtres MorphOS sur Ambient", "Fenêtres MorphOS, écran propre", "Fond d'écran", "Background.pik est absent du tiroir du fond d'écran.\nL'écran sera sans fond.",
      "Le mode d'écran choisi est plus petit que l'image.\nUne partie de l'image ne sera pas visible."]),
 "italiano": ("iso-8859-1", ["Dati del gioco", "Scegli...", "Schermo", "Modo schermo", "Dimensione", "Audio", "Musica",
      "Moduli Amiga", "Salva e gioca", "Salva", "Annulla", "Automatico", "Modo scelto",
      "Dalla versione PC", "Dalla versione Amiga", "Viceroy - impostazioni",
      "Nel cassetto dei dati manca VICEROY.PAL.\nScegli il cassetto COLONIZE scompattato.",
      "Nel cassetto della musica Amiga non ci sono moduli (es. Cornwall.MOD).",
      "Manca il cassetto MUSIC con la musica PC.\nIl gioco sarà senza musica.",
      "Impossibile salvare le impostazioni.",
      "Area mappa", "Come l'originale", "Più grande", "Massima",
      "Caratteri", "Originali", "Smussati",
      "Vista", "Una finestra", "Finestre Amiga sul Workbench", "Finestre Amiga, schermo proprio",
      "Originale Amiga",
      "Nel cassetto dell'originale Amiga manca Background.pik.\nLo schermo sarà senza sfondo.",
      "Finestre MorphOS su Ambient", "Finestre MorphOS, schermo proprio", "Sfondo schermo", "Nel cassetto dello sfondo manca Background.pik.\nLo schermo sarà senza sfondo.",
      "Il modo schermo scelto è più piccolo dell'immagine.\nUna parte dell'immagine non sarà visibile."]),
 "español": ("iso-8859-1", ["Datos del juego", "Elegir...", "Pantalla", "Modo de pantalla", "Tamaño", "Sonido", "Música",
      "Módulos Amiga", "Guardar y jugar", "Guardar", "Cancelar", "Automática", "Modo elegido",
      "De la versión PC", "De la versión Amiga", "Viceroy - ajustes",
      "Falta VICEROY.PAL en el cajón de datos.\nElige el cajón COLONIZE descomprimido.",
      "No hay módulos (p. ej. Cornwall.MOD) en el cajón de música Amiga.",
      "Falta el cajón MUSIC con la música de PC.\nEl juego no tendrá música.",
      "No se pueden guardar los ajustes.",
      "Área del mapa", "Como el original", "Más grande", "Máxima",
      "Letra", "Original", "Suavizada",
      "Vista", "Una ventana", "Ventanas Amiga en el Workbench", "Ventanas Amiga, pantalla propia",
      "Original de Amiga",
      "Falta Background.pik en el cajón del original de Amiga.\nLa pantalla no tendrá fondo.",
      "Ventanas MorphOS en Ambient", "Ventanas MorphOS, pantalla propia", "Fondo de pantalla", "Falta Background.pik en el cajón del fondo.\nLa pantalla no tendrá fondo.",
      "El modo de pantalla elegido es menor que la imagen.\nParte de la imagen no será visible."]),
}

def chunk(tag, data):
    return tag + struct.pack(">I", len(data)) + data + b"\0" * (len(data) & 1)

here = os.path.dirname(os.path.abspath(__file__))
for language, (charset, texts) in TRANSLATIONS.items():
    assert len(texts) == len(EN), language
    strs = b""
    for i, text in enumerate(texts):
        raw = text.encode(charset) + b"\0"
        strs += struct.pack(">II", i, len(raw)) + raw + b"\0" * (-len(raw) % 4)
    body = b"CTLG" + chunk(b"FVER", b"$VER: ViceroyConfig.catalog 1.0 (23.12.2026)\0") \
         + chunk(b"LANG", language.encode("iso-8859-1") + b"\0") \
         + chunk(b"CSET", b"\0" * 32) + chunk(b"STRS", strs)
    # AmigaDOS drawer names are Latin-1, the host file system stores them as Unicode
    out = os.path.join(here, "Catalogs", language)
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "ViceroyConfig.catalog"), "wb") as f:
        f.write(b"FORM" + struct.pack(">I", len(body)) + body)
    print(language, len(body))
