/**
 * ftp.h - Cliente FTP mínimo (RFC 959), modo passivo
 */
#ifndef FTP_H
#define FTP_H

#include <stddef.h>
#include <stdint.h>

#define FTP_LINE_MAX 1024

/* Códigos de resposta FTP usados (RFC 959, secção 4.2) */
#define FTP_DATA_ALREADY_OPEN 125
#define FTP_FILE_STATUS_OK    150
#define FTP_COMMAND_OK        200
#define FTP_FILE_STATUS       213
#define FTP_SERVICE_READY     220
#define FTP_GOODBYE           221
#define FTP_TRANSFER_COMPLETE 226
#define FTP_PASSIVE_MODE      227
#define FTP_LOGGED_IN         230
#define FTP_ACTION_OK         250
#define FTP_NEED_PASSWORD     331

/* Ligação de controlo, com buffer de leitura próprio */
typedef struct {
    int  fd;
    char buf[4096];
    int  len;        /* bytes válidos em buf */
    int  pos;        /* próximo byte a ler */
} ftp_conn_t;

/** Resolve 'host' por DNS (gethostbyname) e escreve o IP em 'ip' (forma a.b.c.d). */
int ftp_resolve(const char *host, char *ip, size_t ip_size);

/** Abre uma ligação TCP para ip:port. Devolve o descritor ou -1. */
int ftp_tcp_connect(const char *ip, int port);

/** Abre a ligação de controlo e lê a mensagem de boas-vindas (220). */
int ftp_open(ftp_conn_t *c, const char *ip, int port);

/**
 * Lê uma resposta completa do servidor (incluindo respostas multi-linha
 * "xyz-...\r\n ... xyz ...\r\n"). Devolve o código (100-599) ou -1.
 * A última linha da resposta fica em 'last_line' (se não for NULL).
 */
int ftp_read_reply(ftp_conn_t *c, char *last_line, size_t size);

/** Envia um comando ("CMD arg\r\n") e lê a resposta. Devolve o código ou -1. */
int ftp_command(ftp_conn_t *c, const char *cmd, const char *arg,
                char *reply, size_t size);

/** Autenticação: USER e, se pedido (331), PASS. Devolve 0 se 230. */
int ftp_login(ftp_conn_t *c, const char *user, const char *password);

/** Pede o tamanho do ficheiro (SIZE). Devolve o tamanho ou -1 se não suportado. */
int64_t ftp_size(ftp_conn_t *c, const char *path);

/** Entra em modo passivo (PASV) e devolve IP e porta da ligação de dados. */
int ftp_passive(ftp_conn_t *c, char *ip, size_t ip_size, int *port);

/**
 * Pede o ficheiro (RETR) e copia a ligação de dados 'data_fd' para 'out_path'.
 * 'expected' é o tamanho esperado (ou -1). Devolve o nº de bytes recebidos ou -1.
 */
int64_t ftp_retrieve(ftp_conn_t *c, int data_fd, const char *path,
                     const char *out_path, int64_t expected);

/** Envia QUIT e fecha a ligação de controlo. */
void ftp_close(ftp_conn_t *c);

#endif /* FTP_H */
