#include "gateway.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t stopped;
static atomic_bool failed;
static Queue queue = QUEUE_INIT;
static FILE *file;
static int server;
static void stop(int sig) {
    (void)sig;
    stopped = 1;
}
static void *writer(void *arg) {
    (void)arg;
    Sample s;
    while (pop(&queue, &s)) {
        if (publish(file, server, &s) < 0) {
            perror("CSV");
            atomic_store(&failed, true);
            break;
        }
    }
    disconnect_all();
    return NULL;
}
static int serial_open(const char *path) {
    int fd = open(path, O_RDONLY | O_NOCTTY | O_NONBLOCK);
    if (fd < 0)
        return -1;
    struct termios t;
    if (tcgetattr(fd, &t) < 0)
        goto fail;
    cfmakeraw(&t);
    t.c_cflag &= ~(CSTOPB | CRTSCTS);
    t.c_cflag |= CLOCAL | CREAD;
    t.c_iflag &= ~(IXOFF | IXANY);
    if (cfsetispeed(&t, B115200) || cfsetospeed(&t, B115200) ||
        tcsetattr(fd, TCSANOW, &t))
        goto fail;
    return fd;
fail:
    {
        int err = errno;
        close(fd);
        errno = err;
        return -1;
    }
}
static int capture(const char *path) {
    int fd = path ? -1 : STDIN_FILENO;
    Frame frame = {0};
    unsigned bad = 0, dropped = 0, ignored = 0, good = 0;
    int status = 0;
    while (!stopped && !atomic_load(&failed)) {
        if (fd < 0) {
            fd = serial_open(path);
            if (fd < 0) {
                perror("serial retry");
                poll(NULL, 0, 250);
                continue;
            }
            fprintf(stderr, "serial connected\n");
        }
        struct pollfd p = {fd, POLLIN, 0};
        int ready = poll(&p, 1, 200);
        if (!ready || (ready < 0 && errno == EINTR))
            continue;
        if (ready < 0) {
            perror("poll");
            status = 1;
            break;
        }
        unsigned char buf[1024];
        ssize_t n = read(fd, buf, sizeof buf);
        if (n < 0 && (errno == EINTR ||
                      (errno == EAGAIN && !(p.revents & (POLLERR | POLLHUP)))))
            continue;
        if (n <= 0) {
            if (!path) {
                if (n < 0) {
                    perror("stdin");
                    status = 1;
                }
                break;
            }
            close(fd);
            fd = -1;
            frame = (Frame){0};
            fprintf(stderr, "serial disconnected\n");
            poll(NULL, 0, 250);
            continue;
        }
        for (ssize_t i = 0; i < n; i++) {
            Sample s;
            switch (feed(&frame, buf[i], &s)) {
            case GOOD: {
                struct timespec now;
                clock_gettime(CLOCK_REALTIME, &now);
                s.host_ms = (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
                good++;
                if (!push(&queue, s))
                    dropped++;
                break;
            }
            case BAD:
                bad++;
                break;
            case SKIP:
                ignored++;
                break;
            case MORE:
                break;
            }
        }
    }
    if (path && fd >= 0)
        close(fd);
    fprintf(stderr, "valid=%u ignored=%u malformed=%u dropped=%u\n", good,
            ignored, bad, dropped);
    return status;
}
int main(int argc, char **argv) {
    char *end = NULL;
    long port = argc > 3 ? strtol(argv[3], &end, 10) : 9000;
    if (argc > 4 || port < 1 || port > 65535 || (end && *end)) {
        fprintf(stderr, "usage: gateway [DEVICE|- [CSV [PORT]]]\n");
        return 2;
    }
    struct sigaction sa = {.sa_handler = stop};
    sigemptyset(&sa.sa_mask);
    if (sigaction(SIGINT, &sa, NULL) || sigaction(SIGTERM, &sa, NULL)) {
        perror("signals");
        return 1;
    }
    server = listener(port);
    if (server < 0) {
        perror("listen");
        return 1;
    }
    file = fopen(argc > 2 ? argv[2] : "gateway.csv", "a+");
    if (!file) {
        perror("CSV");
        close(server);
        return 1;
    }
    const char header[] = "host_ms,temp,hum,pitch,roll,warn,tick,reason,dht11_"
                          "data_ok,mpu6050_data_ok\n";
    char first[128];
    int status = 1;
    rewind(file);
    if (fgets(first, sizeof first, file)) {
        if (strcmp(first, header)) {
            fprintf(stderr, "CSV schema mismatch\n");
            goto done;
        }
        if (fseek(file, -1, SEEK_END) || fgetc(file) != '\n' ||
            fseek(file, 0, SEEK_END)) {
            fprintf(stderr, "CSV incomplete\n");
            goto done;
        }
    } else if (ferror(file) || fputs(header, file) < 0 || fflush(file)) {
        perror("CSV header");
        goto done;
    }
    pthread_t thread;
    int err = pthread_create(&thread, NULL, writer, NULL);
    if (err) {
        fprintf(stderr, "pthread: %s\n", strerror(err));
        goto done;
    }
    fprintf(stderr, "listening 127.0.0.1:%ld\n", port);
    status = capture(argc > 1 && strcmp(argv[1], "-") ? argv[1] : NULL);
    finish(&queue);
    pthread_join(thread, NULL);
    pthread_cond_destroy(&queue.ready);
    pthread_mutex_destroy(&queue.lock);
done:
    if (fclose(file)) {
        perror("CSV close");
        status = 1;
    }
    close(server);
    return status || atomic_load(&failed);
}
