// SPDX-License-Identifier: AGPL-3.0-or-later
/* Host driver verifying loopback TCP stream listen/token auth for TG_FLAT (N3, Issue #336). */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "tg_stream.h"

typedef struct {
    unsigned port;
    char tok[TG_STREAM_TOKEN_HEX + 1];
    int send_bad;
} client_arg;

static void *client_thread(void *arg) {
    client_arg *ca = (client_arg *)arg;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return (void *)(intptr_t)1;
    struct sockaddr_in sa = { 0 };
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sa.sin_port = htons((uint16_t)ca->port);
    if (connect(fd, (struct sockaddr *)&sa, sizeof sa) < 0) { close(fd); return (void *)(intptr_t)2; }
    char t[TG_STREAM_TOKEN_HEX];
    memcpy(t, ca->tok, TG_STREAM_TOKEN_HEX);
    if (ca->send_bad) t[0] = (t[0] == 'a') ? 'b' : 'a';
    if (send(fd, t, TG_STREAM_TOKEN_HEX, MSG_NOSIGNAL) != TG_STREAM_TOKEN_HEX) { close(fd); return (void *)(intptr_t)3; }
    if (!ca->send_bad) {
        if (send(fd, "PING", 4, MSG_NOSIGNAL) != 4) { close(fd); return (void *)(intptr_t)4; }
    }
    char reply[8] = { 0 };
    ssize_t n = recv(fd, reply, sizeof reply, 0);
    close(fd);
    if (ca->send_bad) return (void *)(intptr_t)(n <= 0 ? 0 : 5);
    return (void *)(intptr_t)(n == 4 && memcmp(reply, "PONG", 4) == 0 ? 0 : 6);
}

int main(void) {
    char tok[TG_STREAM_TOKEN_HEX + 1];
    int lfd = tg_stream_listen_tcp("demo", tok);
    if (lfd < 0) { perror("tg_stream_listen_tcp"); return 1; }

    char path[256];
    if (tg_stream_path("demo", path, sizeof path) < 0) return 2;
    FILE *f = fopen(path, "r");
    if (!f) { perror("fopen descriptor"); return 3; }
    unsigned port = 0;
    int pid = 0;
    char ftok[40] = { 0 };
    int got = fscanf(f, "tcp %u %d %32s", &port, &pid, ftok);
    fclose(f);
    if (got != 3 || port == 0 || pid != (int)getpid() || strcmp(ftok, tok) != 0) return 4;

    /* 1. Wrong token is rejected silently, valid client then succeeds */
    client_arg bad = { .port = port, .send_bad = 1 };
    memcpy(bad.tok, tok, sizeof tok);
    client_arg ok = { .port = port, .send_bad = 0 };
    memcpy(ok.tok, tok, sizeof tok);

    pthread_t tb, to;
    pthread_create(&tb, NULL, client_thread, &bad);
    usleep(30000);
    pthread_create(&to, NULL, client_thread, &ok);

    int c = tg_stream_accept_auth(lfd, 2000, tok);
    if (c < 0) { perror("tg_stream_accept_auth"); return 5; }
    char msg[8] = { 0 };
    if (recv(c, msg, 4, 0) != 4 || memcmp(msg, "PING", 4) != 0) return 6;
    if (send(c, "PONG", 4, MSG_NOSIGNAL) != 4) return 7;
    close(c);
    close(lfd);

    void *rb = NULL, *ro = NULL;
    pthread_join(tb, &rb);
    pthread_join(to, &ro);
    if ((intptr_t)rb != 0 || (intptr_t)ro != 0) {
        fprintf(stderr, "client results: bad=%ld ok=%ld\n", (long)(intptr_t)rb, (long)(intptr_t)ro);
        return 8;
    }
    puts("stream_tcp: ok");
    return 0;
}
