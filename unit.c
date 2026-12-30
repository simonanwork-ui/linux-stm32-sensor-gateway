#include "gateway.h"
#include <assert.h>
#include <string.h>
static enum Result line(Frame *f, const char *p, Sample *s) {
    while (*p)
        assert(feed(f, *p++, s) == MORE);
    return feed(f, '\n', s);
}
#include <netinet/in.h>
#include <unistd.h>

// A peer that never reads must not stall the CSV writer.
static void slow_peer(void) {
    int fd = listener(0);
    struct sockaddr_in addr;
    socklen_t size = sizeof addr;
    assert(fd >= 0 && getsockname(fd, (struct sockaddr *)&addr, &size) == 0);
    int peer = socket(AF_INET, SOCK_STREAM, 0), small = 1024;
    assert(setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &small, sizeof small) == 0);
    assert(peer >= 0 &&
           setsockopt(peer, SOL_SOCKET, SO_RCVBUF, &small, sizeof small) == 0);
    assert(connect(peer, (struct sockaddr *)&addr, size) == 0);
    FILE *log = tmpfile();
    assert(log);
    alarm(15);
    for (int i = 0; i < 2000; i++)
        assert(publish(log, fd, &(Sample){.tick = i}) == 0);
    rewind(log);
    char row[128];
    int rows = 0;
    while (fgets(row, sizeof row, log))
        rows++;
    assert(rows == 2000);
    // The full socket has already been evicted, so buffered bytes end in EOF.
    ssize_t n;
    while ((n = read(peer, row, sizeof row)) > 0) {
    }
    assert(n == 0);
    alarm(0);
    fclose(log);
    close(peer);
    close(fd);
    disconnect_all();
}

int main(void) {
    Frame f = {0};
    Sample s;
    FILE *in = fopen("sample.v1", "r");
    char buf[512];
    assert(in && fgets(buf, sizeof buf, in));
    fclose(in);
    buf[strcspn(buf, "\n")] = '\r';
    assert(line(&f, buf, &s) == GOOD && s.tick == 1000 && s.roll == -2);
    assert(line(&f, "ERROR", &s) == SKIP);
    assert(line(&f, "DATA:{}", &s) == BAD);
    feed(&f, 0, &s);
    assert(line(&f, buf, &s) == BAD);
    for (int i = 0; i <= LIMIT; i++)
        feed(&f, 'x', &s);
    assert(line(&f, buf, &s) == BAD);
    assert(line(&f, buf, &s) == GOOD);
    Queue q = QUEUE_INIT;
    for (unsigned i = 0; i < CAP; i++) {
        s.tick = i;
        assert(push(&q, s));
    }
    assert(!push(&q, s));
    assert(pop(&q, &s) && s.tick == 0);
    s.tick = CAP;
    assert(push(&q, s));
    finish(&q);
    for (unsigned i = 1; i <= CAP; i++)
        assert(pop(&q, &s) && s.tick == i);
    assert(!pop(&q, &s) && !push(&q, s));
    pthread_cond_destroy(&q.ready);
    pthread_mutex_destroy(&q.lock);
    FILE *out = tmpfile();
    assert(out);
    s.dht = 0;
    assert(publish(out, -1, &s) == 0);
    rewind(out);
    assert(fgets(buf, sizeof buf, out) &&
           !strcmp(buf, "0,,,1.25,-2,0,64,0,0,1\n"));
    fclose(out);
    slow_peer();
    puts("unit OK");
}
