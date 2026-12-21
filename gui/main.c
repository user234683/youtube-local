/*
 * GUI simples (WebKitGTK) para o youtube-local.
 * - Inicia o servidor youtube-local em segundo plano.
 * - Abre uma janela com navegador embutido.
 * - Entra em tela cheia ao iniciar (F11 alterna).
 *
 * Compilação: veja o Makefile (webkit2gtk-4.1).
 */

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <gtk/gtk.h>
#include <limits.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <webkit2/webkit2.h>

#define PORTA_PADRAO 8080
#define TAMANHO_URL 256
#define TAMANHO_CAMINHO 4096

static volatile sig_atomic_t pid_global_servidor = 0;

typedef struct {
    GtkWidget *janela;
    WebKitWebView *visualizador;
    GPid pid_servidor;
    bool servidor_iniciado_por_nos;
    bool tela_cheia;
    int porta;
    char diretorio_projeto[TAMANHO_CAMINHO];
} EstadoAplicacao;

static void definir_tela_cheia(EstadoAplicacao *estado, bool ativar) {
    if (ativar) {
        gtk_window_fullscreen(GTK_WINDOW(estado->janela));
    } else {
        gtk_window_unfullscreen(GTK_WINDOW(estado->janela));
    }
    estado->tela_cheia = ativar;
}

static gboolean ao_teclar(GtkWidget *widget, GdkEventKey *evento, gpointer dados) {
    (void)widget;
    EstadoAplicacao *estado = (EstadoAplicacao *)dados;

    if (evento->keyval == GDK_KEY_F11) {
        definir_tela_cheia(estado, !estado->tela_cheia);
        return TRUE;
    }
    return FALSE;
}

static bool porta_aberta(int porta) {
    int soquete = socket(AF_INET, SOCK_STREAM, 0);
    if (soquete < 0) {
        return false;
    }

    struct sockaddr_in endereco;
    memset(&endereco, 0, sizeof(endereco));
    endereco.sin_family = AF_INET;
    endereco.sin_port = htons((uint16_t)porta);
    endereco.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    int resultado = connect(soquete, (struct sockaddr *)&endereco, sizeof(endereco));
    close(soquete);
    return resultado == 0;
}

static int ler_porta_configuracao(const char *diretorio_projeto) {
    char caminho_config[TAMANHO_CAMINHO];
    int escrito = snprintf(caminho_config, sizeof(caminho_config), "%s/settings.txt", diretorio_projeto);
    if (escrito < 0 || (size_t)escrito >= sizeof(caminho_config)) {
        return PORTA_PADRAO;
    }

    FILE *arquivo = fopen(caminho_config, "r");
    if (arquivo == NULL) {
        return PORTA_PADRAO;
    }

    char linha[512];
    int porta = PORTA_PADRAO;
    while (fgets(linha, sizeof(linha), arquivo) != NULL) {
        int valor = 0;
        if (sscanf(linha, " port_number = %d", &valor) == 1 ||
            sscanf(linha, "port_number = %d", &valor) == 1) {
            if (valor > 0 && valor <= 65535) {
                porta = valor;
            }
        }
    }

    fclose(arquivo);
    return porta;
}

static bool arquivo_existe(const char *caminho) {
    return access(caminho, X_OK) == 0;
}

static void encerrar_servidor(EstadoAplicacao *estado);

static void obter_diretorio_projeto(char *saida, size_t tamanho_saida) {
    char caminho_executavel[TAMANHO_CAMINHO];
    ssize_t lido = readlink("/proc/self/exe", caminho_executavel, sizeof(caminho_executavel) - 1);
    if (lido < 0) {
        /* Fallback: diretório atual. */
        if (getcwd(saida, tamanho_saida) == NULL) {
            snprintf(saida, tamanho_saida, "%s", ".");
        }
        return;
    }
    caminho_executavel[lido] = '\0';

    /* O executável fica em <projeto>/gui/youtube-local-gui; sobe dois níveis. */
    char *ultima_barra = strrchr(caminho_executavel, '/');
    if (ultima_barra != NULL) {
        *ultima_barra = '\0';
    }
    char *segunda_barra = strrchr(caminho_executavel, '/');
    if (segunda_barra != NULL) {
        *segunda_barra = '\0';
    }

    snprintf(saida, tamanho_saida, "%s", caminho_executavel);
}

static bool iniciar_servidor(EstadoAplicacao *estado) {
    if (porta_aberta(estado->porta)) {
        estado->servidor_iniciado_por_nos = false;
        estado->pid_servidor = 0;
        return true;
    }

    char caminho_python_venv[TAMANHO_CAMINHO];
    char caminho_servidor[TAMANHO_CAMINHO];
    int escrito_python = snprintf(caminho_python_venv, sizeof(caminho_python_venv),
                                  "%s/venv/bin/python", estado->diretorio_projeto);
    int escrito_servidor = snprintf(caminho_servidor, sizeof(caminho_servidor),
                                    "%s/server.py", estado->diretorio_projeto);

    if (escrito_python < 0 || (size_t)escrito_python >= sizeof(caminho_python_venv) ||
        escrito_servidor < 0 || (size_t)escrito_servidor >= sizeof(caminho_servidor)) {
        return false;
    }

    const char *programa_python = arquivo_existe(caminho_python_venv) ? caminho_python_venv : "python3";
    char *argumentos[] = {(char *)programa_python, caminho_servidor, NULL};

    GError *erro = NULL;
    gboolean ok = g_spawn_async(
        estado->diretorio_projeto, /* diretório de trabalho */
        argumentos,
        NULL,                      /* ambiente herdado */
        G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
        NULL,
        NULL,
        &estado->pid_servidor,
        &erro);

    if (!ok) {
        if (erro != NULL) {
            g_error_free(erro);
        }
        estado->pid_servidor = 0;
        estado->servidor_iniciado_por_nos = false;
        return false;
    }

    estado->servidor_iniciado_por_nos = true;
    pid_global_servidor = (sig_atomic_t)estado->pid_servidor;

    /* Aguarda o servidor ficar pronto (até ~15 segundos). */
    for (int tentativa = 0; tentativa < 30; tentativa++) {
        if (porta_aberta(estado->porta)) {
            return true;
        }
        g_usleep(500000); /* 500 ms */
    }

    /* Se não respondeu, encerra o processo filho para evitar vazamento. */
    if (!porta_aberta(estado->porta)) {
        encerrar_servidor(estado);
        estado->servidor_iniciado_por_nos = false;
        return false;
    }

    return true;
}

static void encerrar_servidor(EstadoAplicacao *estado) {
    if (!estado->servidor_iniciado_por_nos || estado->pid_servidor <= 0) {
        return;
    }

    /* Encerra com gentileza; se necessário, força. */
    kill(estado->pid_servidor, SIGTERM);
    for (int tentativa = 0; tentativa < 10; tentativa++) {
        int status = 0;
        pid_t resultado = waitpid(estado->pid_servidor, &status, WNOHANG);
        if (resultado == estado->pid_servidor) {
            g_spawn_close_pid(estado->pid_servidor);
            estado->pid_servidor = 0;
            pid_global_servidor = 0;
            return;
        }
        g_usleep(100000); /* 100 ms */
    }

    kill(estado->pid_servidor, SIGKILL);
    waitpid(estado->pid_servidor, NULL, 0);
    g_spawn_close_pid(estado->pid_servidor);
    estado->pid_servidor = 0;
    pid_global_servidor = 0;
}

static void ao_sinal_saida(int sinal) {
    (void)sinal;
    if (pid_global_servidor > 0) {
        kill((pid_t)pid_global_servidor, SIGTERM);
    }
    _exit(0);
}

static void ao_destruir_janela(GtkWidget *widget, gpointer dados) {
    (void)widget;
    EstadoAplicacao *estado = (EstadoAplicacao *)dados;
    encerrar_servidor(estado);
    gtk_main_quit();
}

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);

    signal(SIGINT, ao_sinal_saida);
    signal(SIGTERM, ao_sinal_saida);

    EstadoAplicacao estado;
    memset(&estado, 0, sizeof(estado));
    estado.pid_servidor = 0;
    estado.servidor_iniciado_por_nos = false;
    estado.tela_cheia = false;

    obter_diretorio_projeto(estado.diretorio_projeto, sizeof(estado.diretorio_projeto));
    estado.porta = ler_porta_configuracao(estado.diretorio_projeto);

    if (!iniciar_servidor(&estado)) {
        /* Se não conseguiu iniciar, ainda abre a GUI (mostrará erro de conexão). */
        estado.servidor_iniciado_por_nos = false;
    }

    estado.janela = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(estado.janela), "YouTube Local");
    gtk_window_set_default_size(GTK_WINDOW(estado.janela), 1280, 800);

    estado.visualizador = WEBKIT_WEB_VIEW(webkit_web_view_new());
    gtk_container_add(GTK_CONTAINER(estado.janela), GTK_WIDGET(estado.visualizador));

    g_signal_connect(estado.janela, "destroy", G_CALLBACK(ao_destruir_janela), &estado);
    g_signal_connect(estado.janela, "key-press-event", G_CALLBACK(ao_teclar), &estado);

    char url[TAMANHO_URL];
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/", estado.porta);
    webkit_web_view_load_uri(estado.visualizador, url);

    gtk_widget_show_all(estado.janela);
    definir_tela_cheia(&estado, true); /* Inicia em tela cheia (F11 alterna). */

    gtk_main();

    /* Garantia extra de limpeza. */
    encerrar_servidor(&estado);
    return 0;
}
