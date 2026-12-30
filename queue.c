#include "gateway.h"
bool push(Queue *q, Sample s) {
    pthread_mutex_lock(&q->lock);
    bool ok = !q->closed && q->count < CAP;
    if (ok) {
        q->buf[(q->head + q->count) % CAP] = s;
        q->count++;
        pthread_cond_signal(&q->ready);
    }
    pthread_mutex_unlock(&q->lock);
    return ok;
}
bool pop(Queue *q, Sample *out) {
    pthread_mutex_lock(&q->lock);
    while (!q->count && !q->closed)
        pthread_cond_wait(&q->ready, &q->lock);
    bool ok = q->count != 0;
    if (ok) {
        *out = q->buf[q->head];
        q->head = (q->head + 1) % CAP;
        q->count--;
    }
    pthread_mutex_unlock(&q->lock);
    return ok;
}
void finish(Queue *q) {
    pthread_mutex_lock(&q->lock);
    q->closed = true;
    pthread_cond_signal(&q->ready);
    pthread_mutex_unlock(&q->lock);
}
