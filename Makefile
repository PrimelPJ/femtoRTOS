CC      = gcc
CFLAGS  = -Wall -Wextra -O2 -Iinclude -pthread
LDFLAGS = -pthread

KERNEL_SRCS = \
    kernel/scheduler.c \
    kernel/mempool.c   \
    kernel/mutex.c     \
    kernel/semaphore.c \
    kernel/queue.c     \
    kernel/timer.c

KERNEL_OBJS = $(KERNEL_SRCS:.c=.o)

DEMOS = \
    build/producer_consumer \
    build/dining_philosophers \
    build/priority_inversion

.PHONY: all clean demos

all: $(KERNEL_OBJS) demos

demos: $(DEMOS)

build:
	mkdir -p build

build/producer_consumer: $(KERNEL_OBJS) demos/producer_consumer.c | build
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

build/dining_philosophers: $(KERNEL_OBJS) demos/dining_philosophers.c | build
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

build/priority_inversion: $(KERNEL_OBJS) demos/priority_inversion.c | build
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -rf build $(KERNEL_OBJS)

run-producer: build/producer_consumer
	./build/producer_consumer

run-philosophers: build/dining_philosophers
	./build/dining_philosophers

run-priority: build/priority_inversion
	./build/priority_inversion
