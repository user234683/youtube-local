// Salva/restaura preferências do player (localStorage), sem afetar o carregamento do vídeo.
(function () {
    var video = document.querySelector('video');
    if (!video) return;

    function ler(chave, padrao) {
        try {
            var v = localStorage.getItem(chave);
            return v === null ? padrao : JSON.parse(v);
        } catch (e) {
            return padrao;
        }
    }
    function salvar(chave, valor) {
        try { localStorage.setItem(chave, JSON.stringify(valor)); } catch (e) {}
    }

    var volumeSalvo = ler('yl_volume', null);
    var velocidadeSalva = ler('yl_speed', null);

    if (volumeSalvo !== null && !isNaN(Number(volumeSalvo))) {
        video.volume = Math.min(1, Math.max(0, Number(volumeSalvo)));
    }
    if (velocidadeSalva !== null && !isNaN(Number(velocidadeSalva))) {
        video.playbackRate = Number(velocidadeSalva);
    }

    video.addEventListener('volumechange', function () {
        if (!video.muted) salvar('yl_volume', video.volume);
    });
    video.addEventListener('ratechange', function () {
        salvar('yl_speed', video.playbackRate);
    });
})();

// Histórico local / continuar assistindo (localStorage)
(function () {
    var video = document.querySelector('video');
    if (!video) return;
    var params = new URLSearchParams(window.location.search);
    var id = params.get('v');
    if (!id) return;
    var titulo = (document.querySelector('.title') || {}).textContent || id;
    titulo = titulo.trim().slice(0, 120);
    var chave = 'yl_history';
    function ler() { try { return JSON.parse(localStorage.getItem(chave) || '[]'); } catch (e) { return []; } }
    function gravar(lista) { try { localStorage.setItem(chave, JSON.stringify(lista.slice(0, 30))); } catch (e) {} }
    function atualizar() {
        var lista = ler().filter(function (x) { return x && x.id !== id; });
        lista.unshift({ id: id, title: titulo, t: Math.floor(video.currentTime || 0), url: window.location.pathname + window.location.search, ts: Date.now() });
        gravar(lista);
    }
    video.addEventListener('timeupdate', function () {
        if (!video.currentTime) return;
        if (Math.floor(video.currentTime) % 10 === 0) atualizar();
    });
    video.addEventListener('pause', atualizar);
    window.addEventListener('beforeunload', atualizar);
})();
