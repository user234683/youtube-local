import importlib.util


def _load_i18n():
    spec = importlib.util.spec_from_file_location('i18n', 'youtube/i18n.py')
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def test_t_returns_english_and_portuguese():
    i18n = _load_i18n()
    assert i18n.t('home', 'en') == 'Home'
    assert i18n.t('home', 'pt') == 'Início'


def test_t_fallbacks_to_key():
    i18n = _load_i18n()
    assert i18n.t('missing_key', 'pt') == 'missing_key'


def test_settings_label_and_option_label():
    i18n = _load_i18n()
    assert i18n.settings_label('route_tor', 'pt') == 'Roteamento Tor'
    assert i18n.option_label('theme', 2, 'Dark', 'pt') == 'Escuro'
    assert i18n.option_label('theme', 999, 'Fallback', 'pt') == 'Fallback'
