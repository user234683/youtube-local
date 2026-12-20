import importlib


def test_nome_playlist_valido():
    lp = importlib.import_module('youtube.local_playlist')
    assert lp._nome_playlist_valido('Minha playlist')
    assert lp._nome_playlist_valido('videos-2026')
    assert not lp._nome_playlist_valido('')
    assert not lp._nome_playlist_valido('..')
    assert not lp._nome_playlist_valido('.')
    assert not lp._nome_playlist_valido('../x')
    assert not lp._nome_playlist_valido('a/b')
    assert not lp._nome_playlist_valido('a\\b')
