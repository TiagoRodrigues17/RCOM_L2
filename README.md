# RCOM – Lab 2, Parte 1: aplicação de download FTP

Cliente FTP em C que descarrega um único ficheiro, segundo o RFC 959 (FTP)
e a sintaxe de URL do RFC 1738.

```
./download ftp://[<user>:<password>@]<host>/<url-path>
```

## Compilar

```
make            # gera o executável ./download
make clean
```

Requer apenas `gcc` e `make` (Linux / WSL).

## Exemplos

Servidores da página "FTP Servers for Demo" no Moodle:

```
# NetLab (só dentro da rede do laboratório, com a bancada configurada como na Exp. 6)
./download ftp://ftp.netlab.fe.up.pt/pipe.txt                       # modo anónimo
./download ftp://ftp.netlab.fe.up.pt/pub/teste.txt
./download ftp://rcom:rcom@ftp.netlab.fe.up.pt/var/ftp/pipe.txt      # modo autenticado
./download ftp://rcom:rcom@ftp.netlab.fe.up.pt/var/ftp/pub/teste.txt

# Servidores públicos
./download ftp://ftp.up.pt/pub/archlinux/archive/iso/arch-0.8-base-i686.iso
./download ftp://demo:password@test.rebex.net/readme.txt
./download ftp://anonymous:anonymous@ftp.bit.nl/speedtest/100mb.bin
```

O ficheiro é guardado na diretoria atual com o nome do último componente
do caminho. Em caso de erro, o programa termina com código 1. Se o servidor
recusar o pedido (ex.: 550), o programa não mexe em nenhum ficheiro local.
Se a transferência falhar a meio, apaga o ficheiro incompleto.

## Estrutura

| Ficheiro      | Conteúdo |
|---------------|----------|
| `src/main.c`  | Fluxo principal (os 8 passos abaixo) |
| `src/url.c/h` | Parsing do URL (RFC 1738), incluindo descodificação `%XX` |
| `src/ftp.c/h` | DNS, sockets TCP e comandos FTP |
| `Makefile`    | Compilação e dois alvos de teste (`make run-anon`, `make run-auth`) |

## Funcionamento

1. **Parsing do URL**: extrai utilizador, password, host, porta (21 por omissão)
   e caminho. Sem credenciais, usa `anonymous` / `anonymous`.
2. **DNS**: `gethostbyname()` obtém o endereço IP do host (como em `getip.c`).
3. **Ligação de controlo**: `socket()` + `connect()` à porta 21 (como em
   `clientTCP.c`) e leitura da mensagem `220`.
4. **Autenticação**: `USER` → `331` → `PASS` → `230`.
5. **Modo binário**: `TYPE I` → `200`. `SIZE` → `213` dá o tamanho (opcional,
   serve para mostrar o progresso e verificar o tamanho recebido).
6. **Modo passivo**: `PASV` → `227 Entering Passive Mode (h1,h2,h3,h4,p1,p2)`.
   O cliente abre a ligação de dados para `h1.h2.h3.h4`, porta `p1*256 + p2`.
7. **Transferência**: `RETR <caminho>` → `150`/`125`. O cliente lê a ligação de
   dados até o servidor a fechar (EOF), grava o ficheiro e espera pelo `226`.
8. **Fim**: `QUIT` → `221`.

O programa mostra todos os comandos enviados (`>`) e as respostas recebidas
(`<`), o que permite comparar diretamente com as capturas do Wireshark. A
password nunca é mostrada.

## Detalhes de implementação

- **Respostas multi-linha** (`220-...` até `220 ...`) são tratadas como diz o
  RFC 959, secção 4.2.
- **Caracteres especiais** no utilizador, na password e no caminho podem ser
  codificados com `%XX` (ex.: `@` → `%40`, `:` → `%3A`, `/` → `%2F`, espaço → `%20`).
- **Caminho absoluto**: o caminho do URL é enviado ao servidor com a `/`
  inicial (`RETR /var/ftp/pipe.txt`). Assim, funciona igual em modo anónimo e
  autenticado, seja qual for a diretoria inicial do utilizador no servidor.
- **Ficheiros grandes** (ex.: a ISO de 6.6 GB do NetLab): os tamanhos usam
  64 bits e o ficheiro é escrito em blocos de 64 KiB, sem o carregar para memória.
- **Timeouts** de 30 s nos sockets, para o programa não ficar bloqueado se o
  servidor deixar de responder.
- No fim mostra o débito médio (Mbit/s), útil para a Experiência 6.

## Problemas de DNS

Se a resolução de nomes falhar no laboratório, trocar o servidor DNS em
`/etc/resolv.conf` por um destes: `193.136.28.10`, `193.136.28.9` ou `8.8.8.8`.
