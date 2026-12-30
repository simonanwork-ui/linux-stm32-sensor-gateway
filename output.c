#include "gateway.h"
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

enum { MAX_CLIENTS = 16 };
static int clients[MAX_CLIENTS];
static int count;

int listener(int port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    int yes = 1;
    struct sockaddr_in a = {.sin_family = AF_INET,
                            .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
                            .sin_port = htons(port)};
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes) < 0 ||
        fcntl(fd, F_SETFL, O_NONBLOCK) < 0 ||
        bind(fd, (struct sockaddr *)&a, sizeof a) < 0 ||
        listen(fd, MAX_CLIENTS) < 0) {
        int err = errno;
        close(fd);
        errno = err;
        return -1;
    }
    return fd;
}
void disconnect_all(void) {
    while (count)
        close(clients[--count]);
}

static void broadcast(int fd, const char *line) {
    size_t len = strlen(line);
    // Bound accept work even under a continuous stream of connections.
    for (int i = 0; i < MAX_CLIENTS; i++) {
        int c = accept(fd, NULL, NULL);
        if (c < 0)
            break;
        if (count == MAX_CLIENTS)
            close(c);
        else
            clients[count++] = c;
    }
    for (int i = count - 1; i >= 0; i--) {
        if (send(clients[i], line, len, MSG_DONTWAIT | MSG_NOSIGNAL) !=
            (ssize_t)len) {
            close(clients[i]);
            clients[i] = clients[--count];
        }
    }
}
int publish(FILE *file, int fd, const Sample *s) {
    char v[4][40] = {{0}}, line[512];
    if (s->dht) {
        snprintf(v[0], 40, "%.17g", s->temp);
        snprintf(v[1], 40, "%.17g", s->hum);
    }
    if (s->mpu) {
        snprintf(v[2], 40, "%.17g", s->pitch);
        snprintf(v[3], 40, "%.17g", s->roll);
    }
    if (fprintf(file, "%" PRId64 ",%s,%s,%s,%s,%u,%u,%u,%u,%u\n", s->host_ms,
                v[0], v[1], v[2], v[3], s->warn, s->tick, s->reason, s->dht,
                s->mpu) < 0 ||
        fflush(file))
        return -1;
    for (int i = 0; i < 4; i++)
        if (!v[i][0])
            strcpy(v[i], "null");
    snprintf(
        line, sizeof line,
        "{\"host_ms\":%" PRId64
        ",\"temp\":%s,\"hum\":%s,\"pitch\":%s,\"roll\":%s,\"warn\":%u,\"tick\":"
        "%u,\"reason\":%u,\"dht11_data_ok\":%u,\"mpu6050_data_ok\":%u}\n",
        s->host_ms, v[0], v[1], v[2], v[3], s->warn, s->tick, s->reason, s->dht,
        s->mpu);
    broadcast(fd, line);
    return 0;
}
