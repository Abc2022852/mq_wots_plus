CC ?= gcc
CFLAGS ?= -O3 -Wall -Wextra -Wno-stringop-overflow -std=gnu11 -mavx2
LDFLAGS ?=

SRC = src/benchmark.c \
      src/mq_wots.c \
      src/mq_wots_params.c \
      src/mq.c \
      src/prng.c \
      src/aes128_4r_ffs.c \
      src/randombytes.c

BIN = mq_wots_plus_bench

all: $(BIN)

$(BIN): $(SRC)
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LDFLAGS)

run: $(BIN)
	./$(BIN)

clean:
	rm -f $(BIN)

.PHONY: all run clean
