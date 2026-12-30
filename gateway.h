#pragma once
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
typedef struct {
    int64_t host_ms;
    double temp, hum, pitch, roll;
    uint32_t warn, tick, reason, dht, mpu;
} Sample;
enum { LIMIT = 512, CAP = 64 };
typedef struct {
    char line[LIMIT + 1];
    size_t used;
    bool bad;
} Frame;
enum Result { MORE, SKIP, BAD, GOOD };
enum Result feed(Frame *, unsigned char, Sample *);
typedef struct {
    Sample buf[CAP];
    unsigned head, count;
    bool closed;
    pthread_mutex_t lock;
    pthread_cond_t ready;
} Queue;
#define QUEUE_INIT                                                             \
    {.lock = PTHREAD_MUTEX_INITIALIZER, .ready = PTHREAD_COND_INITIALIZER}
bool push(Queue *, Sample);
bool pop(Queue *, Sample *);
void finish(Queue *);
int listener(int port);
int publish(FILE *, int, const Sample *);
void disconnect_all(void);
