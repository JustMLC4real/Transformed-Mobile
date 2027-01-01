"""Makes build_ios/.../gen/menu_words.inl, the texts of the iOS app's start screen: those of the Android app (Words.java, which
dev/check_words.py checks), and the few below that only iOS has. Stops when the start screen asks for a text that is in neither.
"""
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'scripts'))
from common import BUILD, PORT, write_text  # noqa: E402  (it tells where the rest is)

SOURCE = PORT / 'android/java/nl/sasrt/common/Words.java'
ASKING = PORT / 'ios/native'
TARGET = BUILD / 'gen/menu_words.inl'
LANGUAGES = 6
LANGUAGE_CODES = ('en', 'nl', 'fr', 'de', 'it', 'es')

# What iOS says itself when it asks whether the app may reach the player's own network.
LOCAL_NETWORK = 'Finds other players in your Wi-Fi network, and lets you race against them.'

# English, Dutch, French, German, Italian and Spanish
ONLY_IOS = (
    ('HOME SCREEN ICON', 'ICOON OP BEGINSCHERM', "ICÔNE SUR L'ÉCRAN D'ACCUEIL", 'SYMBOL AUF HOME-BILDSCHIRM', 'ICONA NELLA SCHERMATA HOME',
     'ICONO EN LA PANTALLA DE INICIO'),
    ('MAKE SHORTCUT', 'SNELKOPPELING MAKEN', 'CRÉER LE RACCOURCI', 'VERKNÜPFUNG ERSTELLEN', 'CREA COLLEGAMENTO', 'CREAR ACCESO DIRECTO'),
    ('There is no icon in your version of the game.',
     'Er zit geen icoon in jouw versie van het spel.',
     "Il n'y a pas d'icône dans ta version du jeu.",
     'In deiner Version des Spiels ist kein Symbol.',
     "Nella tua versione del gioco non c'è un'icona.",
     'No hay ningún icono en tu versión del juego.'),
    ('Puts a shortcut on your home screen, with the icon of your own version of the game',
     'Zet een snelkoppeling op je beginscherm, met het icoon van je eigen versie van het spel',
     "Met un raccourci sur ton écran d'accueil, avec l'icône de ta propre version du jeu",
     'Legt eine Verknüpfung auf deinen Home-Bildschirm, mit dem Symbol deiner eigenen Version des Spiels',
     "Mette un collegamento nella schermata Home, con l'icona della tua versione del gioco",
     'Pone un acceso directo en tu pantalla de inicio, con el icono de tu propia versión del juego'),
    ("A shortcut with the game's own icon comes on your home screen. Allow the download in Safari. Then open Settings, tap Profile Downloaded, and Install.",
     'Er komt een snelkoppeling met het echte icoon van het spel op je beginscherm. Sta de download toe in Safari. Open daarna Instellingen, tik op Profiel gedownload en op Installeer.',
     "Un raccourci avec la vraie icône du jeu apparaît sur ton écran d'accueil. Autorise le téléchargement dans Safari. Ouvre ensuite Réglages, touche Profil téléchargé, puis Installer.",
     'Eine Verknüpfung mit dem echten Symbol des Spiels kommt auf deinen Home-Bildschirm. Erlaube den Download in Safari. Öffne dann Einstellungen, tippe auf Profil geladen und auf Installieren.',
     "Un collegamento con la vera icona del gioco arriva nella schermata Home. Consenti il download in Safari. Poi apri Impostazioni, tocca Profilo scaricato e Installa.",
     'Un acceso directo con el icono auténtico del juego aparece en tu pantalla de inicio. Permite la descarga en Safari. Después abre Ajustes, toca Perfil descargado e Instalar.'),
    ('PASTE', 'PLAKKEN', 'COLLER', 'EINFÜGEN', 'INCOLLA', 'PEGAR'),
    ('Language, controls, renderer and playing together', 'Taal, besturing, tekendeel en samen spelen',
     'Langue, commandes, moteur de rendu et jeu à plusieurs', 'Sprache, Steuerung, Renderer und Zusammenspielen',
     'Lingua, comandi, renderer e gioco insieme', 'Idioma, controles, renderizador y juego en grupo'),
    ("What turns the game's drawing into work for the graphics chip. JustMTL was made for this game on Apple's chips. If something looks wrong, try JustVK.",
     'Wat het tekenwerk van het spel omzet voor de videochip. JustMTL is voor dit spel op de chips van Apple gemaakt. Ziet iets er verkeerd uit, probeer dan JustVK.',
     "Ce qui traduit les dessins du jeu pour la puce graphique. JustMTL a été fait pour ce jeu sur les puces d'Apple. Si quelque chose s'affiche mal, essaie JustVK.",
     'Was die Grafik des Spiels für den Grafikchip übersetzt. JustMTL wurde für dieses Spiel auf den Chips von Apple gemacht. Sieht etwas falsch aus, versuche JustVK.',
     'Ciò che traduce i disegni del gioco per il chip grafico. JustMTL è fatto per questo gioco sui chip di Apple. Se qualcosa si vede male, prova JustVK.',
     'Lo que traduce los dibujos del juego para el chip gráfico. JustMTL se hizo para este juego en los chips de Apple. Si algo se ve mal, prueba JustVK.'),
    (LOCAL_NETWORK, 'Vindt andere spelers in je wifi-netwerk en laat je tegen ze racen.',
     "Trouve d'autres joueurs sur ton réseau Wi-Fi et te permet de les affronter.",
     'Findet andere Spieler in deinem WLAN und lässt dich gegen sie fahren.',
     'Trova altri giocatori nella tua rete Wi-Fi e ti permette di gareggiare contro di loro.',
     'Encuentra a otros jugadores en tu red Wi-Fi y te permite correr contra ellos.'),
    ('iOS version', 'iOS-versie', 'Version iOS', 'iOS-Version', 'Versione iOS', 'Versión de iOS'),
    ("iOS can't make this controller vibrate.",
     'iOS kan deze controller niet laten trillen.',
     'iOS ne peut pas faire vibrer cette manette.',
     'iOS kann diesen Controller nicht vibrieren lassen.',
     'iOS non può far vibrare questo controller.',
     'iOS no puede hacer vibrar este mando.'),
    ('The folder of Sonic & All-Stars Racing Transformed from your PC, about 8 GB. You can also drag it onto this app in Finder or iTunes.',
     'De map van Sonic & All-Stars Racing Transformed van je pc, ongeveer 8 GB. Je kunt hem ook in Finder of iTunes op deze app slepen.',
     'Le dossier de Sonic & All-Stars Racing Transformed de ton PC, environ 8 Go. Tu peux aussi le glisser sur cette app dans le Finder ou iTunes.',
     'Der Ordner von Sonic & All-Stars Racing Transformed von deinem PC, etwa 8 GB. Du kannst ihn auch im Finder oder in iTunes auf diese App ziehen.',
     'La cartella di Sonic & All-Stars Racing Transformed del tuo PC, circa 8 GB. Puoi anche trascinarla su questa app nel Finder o in iTunes.',
     'La carpeta de Sonic & All-Stars Racing Transformed de tu PC, unos 8 GB. También puedes arrastrarla a esta app en Finder o iTunes.'),
    ('Gives you the iOS touch buttons and pause menu, but the game works without. Choose the .ipa of version 2.0.',
     'Geeft je de touchknoppen en het pauzemenu van iOS, maar het spel werkt ook zonder. Kies de .ipa van versie 2.0.',
     'Te donne les boutons tactiles et le menu pause de la version iOS, mais le jeu marche aussi sans. Choisis le .ipa de la version 2.0.',
     'Gibt dir die Touch-Tasten und das Pausenmenü der iOS-Version, aber das Spiel läuft auch ohne. Wähle die .ipa von Version 2.0.',
     'Ti dà i pulsanti touch e il menu di pausa di iOS, ma il gioco funziona anche senza. Scegli il file .ipa della versione 2.0.',
     'Te da los botones táctiles y el menú de pausa de iOS, pero el juego funciona también sin ellos. Elige el .ipa de la versión 2.0.'),
    ('iOS closed the game, most likely because the memory was full. Close other apps first, or choose a lower level.',
     'iOS heeft het spel gesloten, waarschijnlijk omdat het geheugen vol was. Sluit eerst andere apps, of kies een lagere stand.',
     "iOS a fermé le jeu, sans doute parce que la mémoire était pleine. Ferme d'abord d'autres apps, ou choisis un niveau plus bas.",
     'iOS hat das Spiel geschlossen, wahrscheinlich weil der Speicher voll war. Schließe erst andere Apps oder wähle eine niedrigere Stufe.',
     'iOS ha chiuso il gioco, probabilmente perché la memoria era piena. Chiudi prima altre app o scegli un livello più basso.',
     'iOS cerró el juego, seguramente porque la memoria estaba llena. Cierra antes otras apps o elige un nivel más bajo.'),
    ('The app closes now, as it needs a fresh start for that. Open it again to play.',
     'De app sluit nu, want hiervoor moet hij opnieuw starten. Open hem daarna weer om te spelen.',
     "L'app se ferme maintenant, car elle doit redémarrer pour cela. Rouvre-la ensuite pour jouer.",
     'Die App schließt sich jetzt, denn dafür muss sie neu starten. Öffne sie danach wieder zum Spielen.',
     "L'app ora si chiude, perché per questo deve ripartire. Riaprila per giocare.",
     'La app se cierra ahora, porque para esto debe empezar de nuevo. Ábrela otra vez para jugar.'),
    ('The device now drives by itself for about two minutes. Leave it alone for a moment. You can stop it with the button at the top right.',
     'Het apparaat rijdt nu ongeveer twee minuten zelf. Laat het even met rust. Stoppen kan met de knop rechtsboven.',
     "L'appareil conduit maintenant tout seul pendant environ deux minutes. Laisse-le tranquille un instant. Tu peux l'arrêter avec le bouton en haut à droite.",
     'Das Gerät fährt jetzt etwa zwei Minuten von selbst. Lass es kurz in Ruhe. Stoppen kannst du mit der Taste oben rechts.',
     'Il dispositivo ora guida da solo per circa due minuti. Lascialo stare un momento. Puoi fermarlo con il pulsante in alto a destra.',
     'El dispositivo conduce ahora solo durante unos dos minutos. Déjalo tranquilo un momento. Puedes pararlo con el botón de arriba a la derecha.'),
    ('Get it on the page that opens. Your files, progress and settings stay when it is put over this one.',
     'Je haalt hem op de pagina die opent. Je bestanden, voortgang en instellingen blijven staan als je hem over deze heen zet.',
     "Télécharge-la sur la page qui s'ouvre. Tes fichiers, ta progression et tes réglages restent si tu l'installes par-dessus celle-ci.",
     'Du bekommst sie auf der Seite, die sich öffnet. Deine Dateien, dein Fortschritt und deine Einstellungen bleiben, wenn du sie über diese installierst.',
     'La trovi nella pagina che si apre. I tuoi file, i progressi e le impostazioni restano se la installi sopra questa.',
     'La consigues en la página que se abre. Tus archivos, tu progreso y tus ajustes se quedan si la instalas encima de esta.'),
)

STRING = r'"((?:[^"\\]|\\.)*)"'


def rows_of(source, name):
    """The rows of a table; a row of texts is written the same in both languages."""
    table = source[source.index(f'{name} = {{') + len(f'{name} = {{'):]
    return [row.group(1) for row in re.finditer(r'(\{(?:\s*' + STRING + r',?)+\s*\})', table[:table.index('};') + 2])]


def row_of(texts):
    assert len(texts) == LANGUAGES
    return '{' + ', '.join(f'"{text}"' for text in texts) + '}'


def texts_in_call(source, start):
    """The texts between the parentheses of a call; not those in braces, which are filled in."""
    found, depth, braces = [], 1, 0
    for part in re.finditer(STRING + r'|[(){}]', source[start:]):
        sign = part.group()
        if sign in '()':
            depth += 1 if sign == '(' else -1
        elif sign in '{}':
            braces += 1 if sign == '{' else -1
        elif not braces:
            found.append(part.group(1))
        if not depth:
            return found
    return found


def asked():
    """Every text that is written out in the code that asks for it, also when it is chosen there out of two."""
    found = set()
    for file in sorted([*ASKING.rglob('*.cpp'), *ASKING.rglob('*.mm')]):
        source = re.sub(r'"\s*\n\s*"', '', file.read_text(encoding='utf-8'))
        for call in re.finditer(r'(?<![:\w])(?:menu::|files::)?(?:Say|Fail|LanguageRow|SwitchRow)\(', source):
            found.update(texts_in_call(source, call.end()))
    return found


def main():
    source = SOURCE.read_text(encoding='utf-8')
    texts = rows_of(source, 'ALL') + [row_of(row) for row in ONLY_IOS]
    known = {re.search(STRING, row).group(1) for row in texts}
    if missing := asked() - known - {''}:
        sys.exit('not in Words.java, nor in menu_words.py:\n' + '\n'.join(sorted(missing)))
    tables = (('kNames', rows_of(source, 'NAMES')), ('kTexts', texts))
    text = ''.join(f'const char* const {name}[][kLanguages] = {{\n' + ',\n'.join(rows) + '};\n' for name, rows in tables)
    TARGET.parent.mkdir(parents=True, exist_ok=True)
    write_text(TARGET, text)


if __name__ == '__main__':
    main()
