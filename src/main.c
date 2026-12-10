/**
 * main.c - Aplicação de download FTP (RCOM, Lab 2, Parte 1)
 *
 * Uso:  download ftp://[<user>:<password>@]<host>/<url-path>
 *
 * Passos:
 *   1. parsing do URL (RFC 1738)
 *   2. resolução do nome do host (DNS, gethostbyname)
 *   3. ligação de controlo TCP à porta 21 e leitura da mensagem 220
 *   4. autenticação (USER / PASS)
 *   5. modo binário (TYPE I) e tamanho do ficheiro (SIZE, opcional)
 *   6. modo passivo (PASV) e abertura da ligação de dados
 *   7. pedido do ficheiro (RETR), receção e gravação na diretoria atual
 *   8. fim da sessão (QUIT)
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "ftp.h"
#include "url.h"

static void usage(const char *prog) {
    fprintf(stderr, "Uso: %s ftp://[<user>:<password>@]<host>/<url-path>\n", prog);
    fprintf(stderr, "Ex.: %s ftp://ftp.up.pt/pub/archlinux/archive/iso/arch-0.8-base-i686.iso\n", prog);
    fprintf(stderr, "     %s ftp://rcom:rcom@ftp.netlab.fe.up.pt/pipe.txt\n", prog);
}

int main(int argc, char *argv[]) {
    setvbuf(stdout, NULL, _IOLBF, 0);   /* mantém a ordem stdout/stderr nos logs */

    if (argc != 2) {
        usage(argv[0]);
        return EXIT_FAILURE;
    }

    /* 1. URL */
    url_t url;
    printf("[1] Parsing do URL\n");
    if (url_parse(argv[1], &url) < 0) {
        usage(argv[0]);
        return EXIT_FAILURE;
    }
    url_print(&url);

    /* 2. DNS */
    char server_ip[64];
    printf("[2] Resolução do nome \"%s\"\n", url.host);
    if (ftp_resolve(url.host, server_ip, sizeof(server_ip)) < 0) return EXIT_FAILURE;

    /* 3. Ligação de controlo */
    ftp_conn_t conn;
    printf("[3] Ligação de controlo a %s:%d\n", server_ip, url.port);
    if (ftp_open(&conn, server_ip, url.port) < 0) return EXIT_FAILURE;

    int status = EXIT_FAILURE;

    /* 4. Autenticação */
    printf("[4] Autenticação\n");
    if (ftp_login(&conn, url.user, url.password) < 0) goto end;

    /* 5. Modo binário e tamanho */
    printf("[5] Modo binário e tamanho do ficheiro\n");
    if (ftp_command(&conn, "TYPE", "I", NULL, 0) != FTP_COMMAND_OK) {
        fprintf(stderr, "Não foi possível mudar para modo binário\n");
        goto end;
    }
    int64_t size = ftp_size(&conn, url.path);
    if (size >= 0) printf("  Tamanho: %lld bytes\n", (long long) size);
    else printf("  Tamanho desconhecido (SIZE não suportado ou ficheiro inexistente)\n");

    /* 6. Modo passivo e ligação de dados */
    char data_ip[64];
    int data_port;
    printf("[6] Modo passivo\n");
    if (ftp_passive(&conn, data_ip, sizeof(data_ip), &data_port) < 0) goto end;
    int data_fd = ftp_tcp_connect(data_ip, data_port);
    if (data_fd < 0) goto end;

    /* 7. Transferência */
    printf("[7] Transferência de \"%s\" para \"%s\"\n", url.path, url.filename);
    if (ftp_retrieve(&conn, data_fd, url.path, url.filename, size) < 0) {
        unlink(url.filename);              /* não deixar ficheiros parciais */
        goto end;
    }
    printf("  Ficheiro guardado em ./%s\n", url.filename);
    status = EXIT_SUCCESS;

end:
    /* 8. Fim da sessão */
    printf("[8] Fim da sessão\n");
    ftp_close(&conn);
    printf(status == EXIT_SUCCESS ? "Download concluído com sucesso.\n"
                                  : "O download falhou.\n");
    return status;
}
