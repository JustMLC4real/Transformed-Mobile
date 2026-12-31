"""Checks the start screen's texts (Words.java, credits.txt and known_problems.json): each is there in all six languages, is used, and has only
letters that the game's own fonts can draw. Needs build/menu, which test/art_test.py makes.

usage: python dev/check_words.py
"""
import json
import pathlib
import re
import sys

PORT = pathlib.Path(__file__).resolve().parent.parent
JAVA = PORT / 'android/java/nl/sasrt'
STRING = r'"((?:[^"\\]|\\.)*)"'
LANGUAGES = 6
LANGUAGE_NAMES = {'English', 'Engels', 'Anglais', 'Englisch', 'Inglese', 'Inglés'}  # rows of another table in Words.java


def rows_of(words):
    """The table's rows: the English text, which is what the code asks for, and its translations."""
    found = re.findall(r'^    \{((?:\s*' + STRING.replace('(', '(?:', 1) + r',?)+)\s*\}', words, re.M)
    rows = [re.findall(STRING, row) for row in found]
    return [row for row in rows if row[0] not in LANGUAGE_NAMES]


def drawn_letters(font):
    """See SaveLetters in host/art/start_screen.cpp."""
    lines = (PORT / 'build/menu' / f'{font}.txt').read_text(encoding='utf-8').splitlines()
    return {chr(int(line.split()[1])) for line in lines if line.startswith('g ')}


def said_texts(source):
    """What the code gives to say(): a text, or a choice between two."""
    call = r'\bsay\(\s*(?:[\w.()]+ \? )?' + STRING + r'(?:\s*:\s*' + STRING + ')?'
    return [text for found in re.finditer(call, source) for text in found.groups() if text]


def problems(words, rows):
    known = {row[0] for row in rows}
    for row in rows:
        if len(row) != LANGUAGES:
            yield f'not in {LANGUAGES} languages: {row[0]}'
        if len({text.count('%s') for text in row}) > 1:
            yield f'another number of %s in a translation: {row[0]}'

    bold, din = drawn_letters('bold'), drawn_letters('din')
    in_words = set(''.join(re.findall(STRING, words)).replace('\\n', ''))
    in_credits = set((PORT / 'android/assets/credits.txt').read_text(encoding='utf-8')) - set('>\n\t')  # (signs of its layout)
    for letter in sorted((in_words - (bold & din)) | (in_credits - din)):
        yield f'a letter that the game does not have: {letter}'

    used = set()
    for path in sorted(JAVA.rglob('*.java')):
        if path.name == 'Words.java':
            continue
        source = path.read_text(encoding='utf-8')
        used |= set(re.findall(STRING, source))
        for text in said_texts(source):
            if text not in known:
                yield f'not in the table: {text} ({path.name})'
    for text in sorted(known - used):
        yield f'not used: {text}'


def problems_of_known(known, codes):
    """What is wrong with the list of known problems, that the app reads from GitHub."""
    letters = drawn_letters('din')
    for problem in known:
        name = f'known problem {problem["issue"]}'
        if set(problem['what']) != set(codes):
            yield f'{name}: not in the languages {codes}'
        if not problem['device'] or not all(problem['device']):
            yield f'{name}: for no device'
        for letter in sorted(set(''.join(problem['what'].values())) - letters):
            yield f'{name}: a letter that the game does not have: {letter}'


def main():
    words = (JAVA / 'common/Words.java').read_text(encoding='utf-8')
    rows = rows_of(words)
    known = json.loads((PORT / 'known_problems.json').read_text(encoding='utf-8'))
    codes = re.findall(STRING, re.search(r'CODES = \{(.*?)\}', words)[1])
    found = [*problems(words, rows), *problems_of_known(known, codes)]
    print(*found, f'{len(rows)} texts and {len(known)} known problems, {len(found)} wrong', sep='\n')
    sys.exit(bool(found) or not rows)


if __name__ == '__main__':
    main()
