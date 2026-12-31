"""The text of licenses.txt, which goes in the app: what is in it, and by whose leave."""
from common import PORT, RE_TRANSFORMED


def text(system, libraries):
    """system: what the game was changed for; libraries: for each name the file with its license."""
    game = (f'The game: Re-Transformed (https://github.com/Tyaap/Re-Transformed), changed for {system}; and the rest of this app. '
            'The source comes with every release.')
    parts = {
        game: RE_TRANSFORMED / 'LICENSE.txt',
        'SMAA': RE_TRANSFORMED / 'recon/ExternalLibraries/smaa/LICENSE.txt',
        'jxrlib': PORT / 'host/libraries/jxr/LICENSE',
        **libraries,
    }
    texts = [f'{"=" * 20} {name}\n\n{path.read_text(encoding="utf-8", errors="replace").strip()}' for name, path in parts.items()]
    return '\n\n'.join(texts) + '\n'
