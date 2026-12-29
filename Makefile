CFLAGS ?= -O2
FLAGS = -std=c11 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -pthread
COMMON = protocol.c queue.c output.c

.PHONY: all clean
all: gateway logger

gateway: gateway.c $(COMMON) gateway.h
	$(CC) $(FLAGS) $(CFLAGS) gateway.c $(COMMON) -o $@

logger: main.c
	$(CC) $(FLAGS) $(CFLAGS) main.c -o $@

clean:
	rm -f gateway logger unit
