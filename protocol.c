#include "gateway.h"
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

// A restricted JSON object: nine literal keys, numeric values only.
static bool digit(char c) { return c >= '0' && c <= '9'; }
static const char *space(const char *p) { return p + strspn(p, " \t\r"); }
static const char *number(const char *p, double *value, bool integer) {
    const char *start = p;
    if (!integer && *p == '-')
        p++;
    if (!digit(*p))
        return NULL;
    if (*p == '0')
        p++;
    else
        while (digit(*p))
            p++;
    if (!integer && *p == '.') {
        p++;
        if (!digit(*p))
            return NULL;
        while (digit(*p))
            p++;
    }
    if (!integer && (*p == 'E' || *p == 'e')) {
        p++;
        if (*p == '+' || *p == '-')
            p++;
        if (!digit(*p))
            return NULL;
        while (digit(*p))
            p++;
    }
    char *end;
    errno = 0;
    *value = strtod(start, &end);
    if (errno || end != p || !isfinite(*value) ||
        (integer && *value > UINT32_MAX))
        return NULL;
    return space(p);
}
static bool parse(const char *p, Sample *out) {
    static const char *keys[] = {
        "\"temp\"",   "\"hum\"",           "\"pitch\"",
        "\"roll\"",   "\"warn\"",          "\"tick\"",
        "\"reason\"", "\"dht11_data_ok\"", "\"mpu6050_data_ok\""};
    double v[9] = {0};
    unsigned seen = 0;
    p = space(p);
    for (int n = 0; n < 9; n++) {
        if (*p++ != (n ? ',' : '{'))
            return false;
        p = space(p);
        int i = 0;
        while (i < 9 && strncmp(p, keys[i], strlen(keys[i])))
            i++;
        if (i == 9 || (seen & (1u << i)))
            return false;
        seen |= 1u << i;
        p = space(p + strlen(keys[i]));
        if (*p++ != ':')
            return false;
        p = number(space(p), &v[i], i >= 4);
        if (!p)
            return false;
    }
    if (*p != '}' || *space(p + 1) || v[6] > 255 || v[7] > 1 || v[8] > 1)
        return false;
    *out = (Sample){0, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8]};
    return true;
}
enum Result feed(Frame *f, unsigned char c, Sample *out) {
    if (c != '\n') {
        if (!c || f->used == LIMIT)
            f->bad = true;
        else
            f->line[f->used++] = c;
        return MORE;
    }
    f->line[f->used] = 0;
    enum Result r = SKIP;
    if (f->bad)
        r = BAD;
    else if (!strncmp(f->line, "DATA:", 5))
        r = parse(f->line + 5, out) ? GOOD : BAD;
    f->used = 0;
    f->bad = false;
    return r;
}
