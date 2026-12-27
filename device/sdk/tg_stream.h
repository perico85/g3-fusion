/*
 * tg_stream.h — a mod's side of a link stream (docs/architecture.md, "Streams"). A host client
 * opens a stream to the mod on its connection to the goggles (StreamOpen with the mod's id: over a
 * link interface of the USB mode or ADB); core.link connects to the mod's socket in its run dir
 * (TG_FILE_STREAM_SOCKET) and relays the bytes as they come, both ways, without a header of its
 * own. The mod sees a connected socket. It ends when either side closes it or the client's
 * connection ends: the other side sees EOF at once. One client or several is the mod's choice:
 * accept again for the next.
 *
 * Read what arrives without delay: core.link never waits for a mod, it holds what the socket
 * buffer takes (limits.link_stream_buffer) and drops the stream when that is full. Write with
 * MSG_NOSIGNAL (or ignore SIGPIPE): a stream that ended is EPIPE, not a signal.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef TG_STREAM_H
#define TG_STREAM_H

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include "tg_contract.h"

#define TG_STREAM_TOKEN_HEX 32
#define TG_STREAM_AUTH_MS   500

/* run/<mod>/stream.sock: under $TG_RUN_ROOT (core.menu sets it for apps) or the contract's run dir */
static inline int tg_stream_path(const char *mod, char *out, size_t n) {
    const char *root = getenv("TG_RUN_ROOT");
    int r = snprintf(out, n, "%s/%s/%s", root && *root ? root : TG_PATH_RUN, mod, TG_FILE_STREAM_SOCKET);
    return r > 0 && (size_t)r < n ? 0 : -1;
}

/* Loopback TCP listener for SELinux-enforcing platforms (Goggles N3 / TG_FLAT, Issue #336)
 * where su cannot connect to a dji_services Unix socket. Writes "tcp <port> <pid> <token>\n"
 * with mode 0600 to run/<mod>/stream.sock and validates the token in tg_stream_accept(). */
static inline int tg_stream_listen_tcp(const char *mod, char token_out[TG_STREAM_TOKEN_HEX + 1]) {
    char path[256], tmp[272];
    if (tg_stream_path(mod, path, sizeof path) < 0) { errno = ENAMETOOLONG; return -1; }
    if (snprintf(tmp, sizeof tmp, "%s.tmp.%d", path, (int)getpid()) >= (int)sizeof tmp) {
        errno = ENAMETOOLONG;
        return -1;
    }
    unsigned char raw[16];
    int ufd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (ufd < 0) return -1;
    ssize_t got = read(ufd, raw, sizeof raw);
    close(ufd);
    if (got != (ssize_t)sizeof raw) { errno = EIO; return -1; }
    static const char hex[] = "0123456789abcdef";
    char tok[TG_STREAM_TOKEN_HEX + 1];
    for (int i = 0; i < 16; i++) {
        tok[2 * i] = hex[raw[i] >> 4];
        tok[2 * i + 1] = hex[raw[i] & 0xf];
    }
    tok[TG_STREAM_TOKEN_HEX] = 0;

    int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sa.sin_port = 0;
    socklen_t sl = sizeof sa;
    if (bind(fd, (struct sockaddr *)&sa, sizeof sa) < 0 ||
        getsockname(fd, (struct sockaddr *)&sa, &sl) < 0 ||
        listen(fd, 4) < 0) {
        int e = errno;
        close(fd);
        errno = e;
        return -1;
    }
    int f = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (f < 0) { int e = errno; close(fd); errno = e; return -1; }
    char line[96];
    int len = snprintf(line, sizeof line, "tcp %u %d %s\n", (unsigned)ntohs(sa.sin_port), (int)getpid(), tok);
    ssize_t w = len > 0 ? write(f, line, (size_t)len) : -1;
    close(f);
    if (w != len || rename(tmp, path) < 0) {
        int e = errno;
        unlink(tmp);
        close(fd);
        errno = e;
        return -1;
    }
    if (token_out) memcpy(token_out, tok, sizeof tok);
    return fd;
}

/* Constant-time token check for loopback TCP streams (run/<mod>/stream.sock holds the token). */
static inline int tg_stream_verify_tcp_token(int c, const char *want_tok) {
    char got[TG_STREAM_TOKEN_HEX];
    size_t off = 0;
    while (off < sizeof got) {
        struct pollfd p = { c, POLLIN, 0 };
        int r = poll(&p, 1, TG_STREAM_AUTH_MS);
        if (r <= 0) return -1;
        ssize_t n = recv(c, got + off, sizeof got - off, 0);
        if (n <= 0) return -1;
        off += (size_t)n;
    }
    unsigned char diff = 0;
    for (size_t i = 0; i < sizeof got; i++) diff |= (unsigned char)(got[i] ^ want_tok[i]);
    return diff == 0 ? 0 : -1;
}

/* Offer streams for `mod` (a socket an earlier run left is replaced). The listening socket
 * (close-on-exec), or -1 with errno. On TG_FLAT (Goggles N3), uses authenticated loopback TCP. */
static inline int tg_stream_listen(const char *mod) {
#ifdef TG_FLAT
    return tg_stream_listen_tcp(mod, NULL);
#else
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    if (tg_stream_path(mod, a.sun_path, sizeof a.sun_path) < 0) { errno = ENAMETOOLONG; return -1; }
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    unlink(a.sun_path);
    if (bind(fd, (struct sockaddr *)&a, sizeof a) < 0 || listen(fd, 4) < 0) {
        int e = errno;
        close(fd);
        errno = e;
        return -1;
    }
    return fd;
#endif
}

/* Accept on a loopback TCP listener created by tg_stream_listen_tcp (or tg_stream_listen on TG_FLAT),
 * rejecting clients that do not send the expected token within TG_STREAM_AUTH_MS. */
static inline int tg_stream_accept_auth(int fd, int timeout_ms, const char *token) {
    for (;;) {
        struct pollfd p = { fd, POLLIN, 0 };
        int r = poll(&p, 1, timeout_ms);
        if (r == 0) errno = ETIMEDOUT;
        if (r <= 0) return -1;
        int c;
        do c = accept(fd, NULL, NULL); while (c < 0 && errno == EINTR);
        if (c < 0) return -1;
        fcntl(c, F_SETFD, FD_CLOEXEC);
        if (!token) return c;
        if (tg_stream_verify_tcp_token(c, token) == 0) return c;
        close(c);
        if (timeout_ms == 0) { errno = EACCES; return -1; }
    }
}

/* The next stream on `fd` (tg_stream_listen's): its socket (blocking, close-on-exec), or -1 with
 * errno, ETIMEDOUT after timeout_ms (< 0: wait for ever), EINTR when a signal came first (a mod's
 * SIGTERM handler then gets to stop it). */
static inline int tg_stream_accept(int fd, int timeout_ms) {
    return tg_stream_accept_auth(fd, timeout_ms, NULL);
}

#endif
