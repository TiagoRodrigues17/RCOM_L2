/**
 * ftp.c - Cliente FTP mínimo (RFC 959), modo passivo
 *
 * Usa duas ligações TCP:
 *   - controlo (porta 21): comandos e respostas em texto (USER, PASS, PASV, RETR, QUIT)
 *   - dados (porta indicada na resposta 227 ao PASV): conteúdo do ficheiro
 */
#include "ftp.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define SOCKET_TIMEOUT_S 30          /* evita bloquear para sempre num servidor mudo */
#define DATA_BUF_SIZE    (64 * 1024)

/* ------------------------------------------------------------------ */
/* DNS e TCP                                                          */
/* ------------------------------------------------------------------ */

int ftp_resolve(const char *host, char *ip, size_t ip_size) {
    struct hostent *h = gethostbyname(host);
    if (h == NULL) {
        herror("gethostbyname()");
        return -1;
    }
    const char *addr = inet_ntoa(*((struct in_addr *) h->h_addr_list[0]));
    snprintf(ip, ip_size, "%s", addr);
    printf("  Nome oficial : %s\n", h->h_name);
    printf("  Endereço IP  : %s\n", ip);
    return 0;
}

int ftp_tcp_connect(const char *ip, int port) {
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    if (inet_pton(AF_INET, ip, &server_addr.sin_addr) != 1) {
        fprintf(stderr, "Endereço IP inválido: %s\n", ip);
        return -1;
    }
    server_addr.sin_port = htons((uint16_t) port);

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket()");
        return -1;
    }

    struct timeval tv = {.tv_sec = SOCKET_TIMEOUT_S, .tv_usec = 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    if (connect(fd, (struct sockaddr *) &server_addr, sizeof(server_addr)) < 0) {
        perror("connect()");
        close(fd);
        return -1;
    }
    return fd;
}

/* ------------------------------------------------------------------ */
/* Ligação de controlo: leitura de linhas e de respostas               */
/* ------------------------------------------------------------------ */

/* Lê uma linha terminada em "\n" (remove "\r\n"). Devolve o tamanho ou -1. */
static int read_line(ftp_conn_t *c, char *line, size_t size) {
    size_t n = 0;
    for (;;) {
        if (c->pos >= c->len) {
            ssize_t r = read(c->fd, c->buf, sizeof(c->buf));
            if (r < 0) {
                if (errno == EINTR) continue;
                perror("read() [controlo]");
                return -1;
            }
            if (r == 0) {
                fprintf(stderr, "O servidor fechou a ligação de controlo\n");
                return -1;
            }
            c->len = (int) r;
            c->pos = 0;
        }
        char ch = c->buf[c->pos++];
        if (ch == '\n') break;
        if (n + 1 < size) line[n++] = ch;   /* linhas demasiado longas são truncadas */
    }
    if (n > 0 && line[n - 1] == '\r') n--;
    line[n] = '\0';
    return (int) n;
}

/* Verifica se a linha começa por 3 dígitos */
static int has_code(const char *line) {
    return isdigit((unsigned char) line[0]) && isdigit((unsigned char) line[1]) &&
           isdigit((unsigned char) line[2]);
}

int ftp_read_reply(ftp_conn_t *c, char *last_line, size_t size) {
    char line[FTP_LINE_MAX];

    if (read_line(c, line, sizeof(line)) < 0) return -1;
    printf("< %s\n", line);
    if (!has_code(line)) {
        fprintf(stderr, "Resposta FTP inválida: \"%s\"\n", line);
        return -1;
    }
    int code = (line[0] - '0') * 100 + (line[1] - '0') * 10 + (line[2] - '0');

    /* Resposta multi-linha (RFC 959, secção 4.2): "xyz-" ... até "xyz " */
    if (line[3] == '-') {
        for (;;) {
            if (read_line(c, line, sizeof(line)) < 0) return -1;
            printf("< %s\n", line);
            if (has_code(line) && line[3] == ' ' &&
                (line[0] - '0') * 100 + (line[1] - '0') * 10 + (line[2] - '0') == code)
                break;
        }
    }

    if (last_line != NULL) snprintf(last_line, size, "%s", line);
    return code;
}

int ftp_command(ftp_conn_t *c, const char *cmd, const char *arg,
                char *reply, size_t size) {
    char msg[FTP_LINE_MAX];
    int len = arg ? snprintf(msg, sizeof(msg), "%s %s\r\n", cmd, arg)
                  : snprintf(msg, sizeof(msg), "%s\r\n", cmd);
    if (len < 0 || (size_t) len >= sizeof(msg)) {
        fprintf(stderr, "Comando demasiado longo\n");
        return -1;
    }

    /* Não mostrar a password no terminal */
    if (strcmp(cmd, "PASS") == 0) printf("> PASS ********\n");
    else printf("> %.*s\n", len - 2, msg);

    int sent = 0;
    while (sent < len) {
        ssize_t w = write(c->fd, msg + sent, (size_t) (len - sent));
        if (w < 0) {
            if (errno == EINTR) continue;
            perror("write() [controlo]");
            return -1;
        }
        sent += (int) w;
    }
    return ftp_read_reply(c, reply, size);
}

/* ------------------------------------------------------------------ */
/* Operações FTP                                                       */
/* ------------------------------------------------------------------ */

int ftp_open(ftp_conn_t *c, const char *ip, int port) {
    memset(c, 0, sizeof(*c));
    c->fd = ftp_tcp_connect(ip, port);
    if (c->fd < 0) return -1;

    int code = ftp_read_reply(c, NULL, 0);
    if (code != FTP_SERVICE_READY) {
        fprintf(stderr, "Servidor não está pronto (esperado 220, recebido %d)\n", code);
        close(c->fd);
        c->fd = -1;
        return -1;
    }
    return 0;
}

int ftp_login(ftp_conn_t *c, const char *user, const char *password) {
    int code = ftp_command(c, "USER", user, NULL, 0);
    if (code == FTP_LOGGED_IN) return 0;              /* servidor não pede password */
    if (code != FTP_NEED_PASSWORD) {
        fprintf(stderr, "Utilizador rejeitado (código %d)\n", code);
        return -1;
    }
    code = ftp_command(c, "PASS", password, NULL, 0);
    if (code != FTP_LOGGED_IN) {
        fprintf(stderr, "Autenticação falhou (código %d)\n", code);
        return -1;
    }
    return 0;
}

int64_t ftp_size(ftp_conn_t *c, const char *path) {
    char reply[FTP_LINE_MAX];
    int code = ftp_command(c, "SIZE", path, reply, sizeof(reply));
    if (code != FTP_FILE_STATUS) return -1;           /* SIZE é opcional (RFC 3659) */
    long long size;
    if (sscanf(reply + 4, "%lld", &size) != 1) return -1;
    return (int64_t) size;
}

int ftp_passive(ftp_conn_t *c, char *ip, size_t ip_size, int *port) {
    char reply[FTP_LINE_MAX];
    int code = ftp_command(c, "PASV", NULL, reply, sizeof(reply));
    if (code != FTP_PASSIVE_MODE) {
        fprintf(stderr, "Modo passivo recusado (código %d)\n", code);
        return -1;
    }

    /* "227 Entering Passive Mode (h1,h2,h3,h4,p1,p2)" — os parênteses são opcionais */
    const char *p = strchr(reply, '(');
    if (p != NULL) p++;
    else {
        p = reply + 4;
        while (*p && !isdigit((unsigned char) *p)) p++;
    }
    int h1, h2, h3, h4, p1, p2;
    if (sscanf(p, "%d,%d,%d,%d,%d,%d", &h1, &h2, &h3, &h4, &p1, &p2) != 6 ||
        h1 < 0 || h1 > 255 || h2 < 0 || h2 > 255 || h3 < 0 || h3 > 255 ||
        h4 < 0 || h4 > 255 || p1 < 0 || p1 > 255 || p2 < 0 || p2 > 255) {
        fprintf(stderr, "Resposta 227 mal formada: \"%s\"\n", reply);
        return -1;
    }
    snprintf(ip, ip_size, "%d.%d.%d.%d", h1, h2, h3, h4);
    *port = p1 * 256 + p2;
    printf("  Ligação de dados: %s:%d  (porta = %d*256 + %d)\n", ip, *port, p1, p2);
    return 0;
}

static double now_s(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double) ts.tv_sec + (double) ts.tv_nsec / 1e9;
}

static void print_progress(int64_t done, int64_t expected, double elapsed) {
    double mb = (double) done / (1024.0 * 1024.0);
    double speed = elapsed > 0 ? mb / elapsed : 0;
    if (expected > 0)
        fprintf(stderr, "\r  %6.2f%%  %10.2f MiB  %8.2f MiB/s",
                100.0 * (double) done / (double) expected, mb, speed);
    else
        fprintf(stderr, "\r  %10.2f MiB  %8.2f MiB/s", mb, speed);
}

int64_t ftp_retrieve(ftp_conn_t *c, int data_fd, const char *path,
                     const char *out_path, int64_t expected) {
    int code = ftp_command(c, "RETR", path, NULL, 0);
    if (code != FTP_FILE_STATUS_OK && code != FTP_DATA_ALREADY_OPEN) {
        fprintf(stderr, "Não foi possível obter \"%s\" (código %d)\n", path, code);
        close(data_fd);
        return -1;
    }

    int out = open(out_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out < 0) {
        perror("open() [ficheiro de saída]");
        close(data_fd);
        return -1;
    }

    char *buf = malloc(DATA_BUF_SIZE);
    if (buf == NULL) {
        perror("malloc()");
        close(out);
        close(data_fd);
        return -1;
    }

    int64_t total = 0;
    double start = now_s(), last_print = 0;
    int show_progress = isatty(STDERR_FILENO);
    int failed = 0;

    for (;;) {
        ssize_t r = read(data_fd, buf, DATA_BUF_SIZE);
        if (r < 0) {
            if (errno == EINTR) continue;
            perror("read() [dados]");
            failed = 1;
            break;
        }
        if (r == 0) break;                            /* fim do ficheiro: servidor fecha */

        ssize_t written = 0;
        while (written < r) {
            ssize_t w = write(out, buf + written, (size_t) (r - written));
            if (w < 0) {
                if (errno == EINTR) continue;
                perror("write() [ficheiro de saída]");
                failed = 1;
                break;
            }
            written += w;
        }
        if (failed) break;
        total += r;

        double t = now_s();
        if (show_progress && t - last_print > 0.2) {
            print_progress(total, expected, t - start);
            last_print = t;
        }
    }
    double elapsed = now_s() - start;
    if (show_progress) {
        print_progress(total, expected, elapsed);
        fprintf(stderr, "\n");
    }

    free(buf);
    close(out);
    close(data_fd);                                   /* fecha a ligação de dados */
    if (failed) return -1;

    /* Depois de fechada a ligação de dados, o servidor confirma com 226 (ou 250) */
    code = ftp_read_reply(c, NULL, 0);
    if (code != FTP_TRANSFER_COMPLETE && code != FTP_ACTION_OK) {
        fprintf(stderr, "Transferência não confirmada pelo servidor (código %d)\n", code);
        return -1;
    }
    if (expected >= 0 && total != expected) {
        fprintf(stderr, "Tamanho recebido (%lld) diferente do esperado (%lld)\n",
                (long long) total, (long long) expected);
        return -1;
    }

    printf("  Recebidos %lld bytes em %.3f s (%.2f Mbit/s)\n", (long long) total, elapsed,
           elapsed > 0 ? (double) total * 8.0 / elapsed / 1e6 : 0.0);
    return total;
}

void ftp_close(ftp_conn_t *c) {
    if (c->fd < 0) return;
    ftp_command(c, "QUIT", NULL, NULL, 0);
    close(c->fd);
    c->fd = -1;
}
