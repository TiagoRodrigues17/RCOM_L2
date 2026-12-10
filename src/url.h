/**
 * url.h - Parsing de URLs FTP segundo o RFC 1738
 *
 * Formato aceite:
 *     ftp://[<user>[:<password>]@]<host>[:<port>]/<url-path>
 */
#ifndef URL_H
#define URL_H

#define URL_FIELD_MAX 512

typedef struct {
    char user[URL_FIELD_MAX];      /* "anonymous" se omitido */
    char password[URL_FIELD_MAX];  /* "anonymous" se omitido */
    char host[URL_FIELD_MAX];
    int  port;                     /* 21 por omissão */
    char path[URL_FIELD_MAX];      /* caminho absoluto ("/pub/ficheiro") */
    char filename[URL_FIELD_MAX];  /* último componente do caminho */
    int  anonymous;                /* 1 se não foram dadas credenciais */
} url_t;

/**
 * Faz o parsing de 'str' para 'url'.
 * Devolve 0 em caso de sucesso, -1 se o URL for inválido
 * (e escreve a razão em stderr).
 */
int url_parse(const char *str, url_t *url);

/** Imprime os campos do URL (password escondida). */
void url_print(const url_t *url);

#endif /* URL_H */
