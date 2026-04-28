CC = gcc
CFLAGS = -O2 -Wall -Wextra -std=c11 -pthread -Iinclude

SRC = src/main.c src/config.c src/input.c src/timing.c src/independent.c src/concurrent.c src/affinity.c
OBJ = $(SRC:.c=.o)

partition_bench: $(OBJ)
	$(CC) $(CFLAGS) -o $@ $(OBJ)

clean:
	rm -f $(OBJ) partition_bench