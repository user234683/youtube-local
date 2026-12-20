import json
import os
import sqlite3

import flask
from flask import request

import settings
from youtube import util, yt_app, local_playlist
from youtube.subscriptions import database_path


def _exportar():
    dados = {
        'formato': 'youtube-local-backup-v1',
        'settings': dict(settings.current_settings_dict),
        'playlists': {},
        'subscriptions': {},
    }

    # Playlists locais
    try:
        for nome in local_playlist.get_playlist_names():
            try:
                dados['playlists'][nome] = local_playlist.read_playlist(nome)
            except Exception:
                dados['playlists'][nome] = []
    except Exception:
        pass

    # Assinaturas
    if os.path.exists(database_path):
        conn = sqlite3.connect(database_path)
        conn.row_factory = sqlite3.Row
        try:
            cur = conn.cursor()
            dados['subscriptions']['subscribed_channels'] = [dict(r) for r in cur.execute('SELECT * FROM subscribed_channels').fetchall()]
            dados['subscriptions']['tag_associations'] = [dict(r) for r in cur.execute('SELECT * FROM tag_associations').fetchall()]
            # não exporta vídeos baixados para manter backup leve
        finally:
            conn.close()

    return dados


@yt_app.route('/backup', methods=['GET', 'POST'])
def pagina_backup():
    if request.method == 'GET':
        return flask.render_template('backup.html', title='Backup')

    acao = request.form.get('action')
    if acao == 'export':
        payload = json.dumps(_exportar(), ensure_ascii=False, indent=2)
        resp = flask.Response(payload, mimetype='application/json')
        resp.headers['Content-Disposition'] = 'attachment; filename="youtube-local-backup.json"'
        return resp

    if acao == 'import':
        arquivo = request.files.get('backup_file')
        if not arquivo:
            flask.abort(400)
        try:
            dados = json.loads(arquivo.read().decode('utf-8'))
        except Exception:
            flask.abort(400)
        if not isinstance(dados, dict) or dados.get('formato') != 'youtube-local-backup-v1':
            flask.abort(400)

        # settings (somente chaves conhecidas)
        novos = dados.get('settings', {})
        if isinstance(novos, dict):
            for k, v in novos.items():
                if k in settings.SETTINGS_INFO and not settings.SETTINGS_INFO[k].get('hidden', False):
                    try:
                        settings.current_settings_dict[k] = settings.SETTINGS_INFO[k]['type'](v)
                    except Exception:
                        pass
            for k, v in settings.current_settings_dict.items():
                setattr(settings, k, v)
            settings.save_settings(settings.current_settings_dict)

        # playlists
        playlists = dados.get('playlists', {})
        if isinstance(playlists, dict):
            os.makedirs(local_playlist.playlists_directory, exist_ok=True)
            for nome, itens in playlists.items():
                if not local_playlist._nome_playlist_valido(nome):
                    continue
                caminho = os.path.join(local_playlist.playlists_directory, nome.strip() + '.txt')
                linhas = []
                if isinstance(itens, list):
                    for item in itens:
                        if isinstance(item, dict):
                            linhas.append(json.dumps(item, ensure_ascii=False))
                        elif isinstance(item, str):
                            linhas.append(item)
                tmp = caminho + '.tmp'
                with open(tmp, 'w', encoding='utf-8') as f:
                    f.write('\n'.join(linhas) + ('\n' if linhas else ''))
                os.replace(tmp, caminho)

        # subscriptions (canais/tags)
        subs = dados.get('subscriptions', {})
        if isinstance(subs, dict) and os.path.exists(database_path):
            conn = sqlite3.connect(database_path)
            try:
                cur = conn.cursor()
                for ch in subs.get('subscribed_channels', []):
                    if not isinstance(ch, dict):
                        continue
                    yt = ch.get('yt_channel_id')
                    nome = ch.get('channel_name')
                    if yt and nome:
                        cur.execute('''INSERT OR IGNORE INTO subscribed_channels (yt_channel_id, channel_name, time_last_checked, next_check_time, muted)
                                       VALUES (?, ?, ?, ?, ?)''',
                                    (yt, nome, int(ch.get('time_last_checked') or 0), int(ch.get('next_check_time') or 0), int(ch.get('muted') or 0)))
                for tag in subs.get('tag_associations', []):
                    if not isinstance(tag, dict):
                        continue
                    t = tag.get('tag')
                    cid = tag.get('sql_channel_id')
                    # não temos mapeamento seguro de id antigo; pular
                conn.commit()
            finally:
                conn.close()

        return flask.redirect(util.URL_ORIGIN + '/backup', 303)

    flask.abort(400)
