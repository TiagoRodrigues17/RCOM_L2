/**
 * url.c - Parsing de URLs FTP segundo o RFC 1738
 *
 *     ftp://[<user>[:<password>]@]<host>[:<port>]/<url-path>
 *
 * Os campos <user>, <password> e <url-path> podem conter caracteres
 * codificados com '%XX' (RFC 1738, secção 2.2), que são descodificados.
 */
#include "url.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FTP_DEFAULT_PORT 21
#define FTP_PREFIX "ftp://"

/* Converte um dígito hexadecimal no seu valor (ou -1 se inválido). */
static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c = (char) tolower((unsigned char) c);
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

/**
 * Copia 'len' caracteres de 'src' para 'dst', descodificando sequências
 * '%XX'. Devolve 0 em caso de sucesso, -1 se a sequência for inválida
 * ou se o resultado não couber em 'dst'.
 */
static int copy_decoded(char *dst, size_t dst_size, const char *src, size_t len) {
    size_t j = 0;
    for (size_t i = 0; i < len; i++) {
        char c = src[i];
        if (c == '%') {
            if (i + 2 >= len) return -1;          /* '%' sem 2 dígitos */
            int hi = hex_value(src[i + 1]);
            int lo = hex_value(src[i + 2]);
            if (hi < 0 || lo < 0) return -1;
            c = (char) (hi * 16 + lo);
            i += 2;
        }
        if (j + 1 >= dst_size) return -1;
        dst[j++] = c;
    }
    dst[j] = '\0';
    return 0;
}

int url_parse(const char *str, url_t *url) {
    memset(url, 0, sizeof(*url));

    /* 1. Esquema "ftp://" (insensível a maiúsculas, RFC 1738 secção 2.1) */
    size_t prefix_len = strlen(FTP_PREFIX);
    if (strncasecmp(str, FTP_PREFIX, prefix_len) != 0) {
        fprintf(stderr, "URL inválido: tem de começar por \"ftp://\"\n");
        return -1;
    }
    const char *p = str + prefix_len;

    /* 2. Separar a parte "[user[:password]@]host[:port]" do caminho */
    const char *slash = strchr(p, '/');
    if (slash == NULL) {
        fprintf(stderr, "URL inválido: falta o caminho do ficheiro (<url-path>)\n");
        return -1;
    }
    const char *authority_end = slash;

    /* 3. Credenciais: o '@' que as termina é o último antes do caminho */
    const char *at = NULL;
    for (const char *q = p; q < authority_end; q++)
        if (*q == '@') at = q;

    const char *host_start = p;
    if (at != NULL) {
        const char *colon = memchr(p, ':', (size_t) (at - p));
        if (colon != NULL) {
            if (copy_decoded(url->user, sizeof(url->user), p, (size_t) (colon - p)) < 0 ||
                copy_decoded(url->password, sizeof(url->password), colon + 1,
                             (size_t) (at - colon - 1)) < 0) {
                fprintf(stderr, "URL inválido: credenciais mal formadas\n");
                return -1;
            }
        } else {
            if (copy_decoded(url->user, sizeof(url->user), p, (size_t) (at - p)) < 0) {
                fprintf(stderr, "URL inválido: utilizador mal formado\n");
                return -1;
            }
            url->password[0] = '\0';   /* user sem password: password vazia */
        }
        if (url->user[0] == '\0') {
            fprintf(stderr, "URL inválido: utilizador vazio\n");
            return -1;
        }
        host_start = at + 1;
    } else {
        strcpy(url->user, "anonymous");
        strcpy(url->password, "anonymous");
        url->anonymous = 1;
    }
    if (strcasecmp(url->user, "anonymous") == 0 || strcasecmp(url->user, "ftp") == 0)
        url->anonymous = 1;

    /* 4. Host e porta opcional */
    const char *port_colon = memchr(host_start, ':', (size_t) (authority_end - host_start));
    const char *host_end = port_colon ? port_colon : authority_end;
    size_t host_len = (size_t) (host_end - host_start);
    if (host_len == 0 || host_len >= sizeof(url->host)) {
        fprintf(stderr, "URL inválido: host em falta ou demasiado longo\n");
        return -1;
    }
    memcpy(url->host, host_start, host_len);
    url->host[host_len] = '\0';

    url->port = FTP_DEFAULT_PORT;
    if (port_colon != NULL) {
        char port_str[16] = {0};
        size_t port_len = (size_t) (authority_end - port_colon - 1);
        if (port_len == 0 || port_len >= sizeof(port_str)) {
            fprintf(stderr, "URL inválido: porta mal formada\n");
            return -1;
        }
        memcpy(port_str, port_colon + 1, port_len);
        char *end;
        long port = strtol(port_str, &end, 10);
        if (*end != '\0' || port <= 0 || port > 65535) {
            fprintf(stderr, "URL inválido: porta \"%s\" inválida\n", port_str);
            return -1;
        }
        url->port = (int) port;
    }

    /* 5. Caminho e nome do ficheiro.
     * O caminho é enviado ao servidor como absoluto ("/..."): assim
     * ftp://rcom:rcom@host/var/ftp/pipe.txt pede /var/ftp/pipe.txt
     * independentemente da diretoria inicial do utilizador. */
    const char *path = slash;
    if (copy_decoded(url->path, sizeof(url->path), path, strlen(path)) < 0) {
        fprintf(stderr, "URL inválido: caminho mal formado\n");
        return -1;
    }
    size_t path_len = strlen(url->path);
    if (path_len <= 1 || url->path[path_len - 1] == '/') {
        fprintf(stderr, "URL inválido: o caminho tem de indicar um ficheiro, não uma diretoria\n");
        return -1;
    }
    const char *last_slash = strrchr(url->path, '/');
    strcpy(url->filename, last_slash ? last_slash + 1 : url->path);
    if (strcmp(url->filename, ".") == 0 || strcmp(url->filename, "..") == 0) {
        fprintf(stderr, "URL inválido: nome de ficheiro inválido\n");
        return -1;
    }

    return 0;
}

void url_print(const url_t *url) {
    printf("  Utilizador : %s%s\n", url->user, url->anonymous ? " (modo anónimo)" : "");
    printf("  Password   : %s\n", url->password[0] ? "********" : "(vazia)");
    printf("  Host       : %s\n", url->host);
    printf("  Porta      : %d\n", url->port);
    printf("  Caminho    : %s\n", url->path);
    printf("  Ficheiro   : %s\n", url->filename);
}
