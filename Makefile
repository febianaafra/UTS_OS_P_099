CC=gcc
CFLAGS=-Wall -Wextra -pthread -g

all: uts_solution

uts_solution: main.c
	$(CC) $(CFLAGS) -o uts_solution main.c

clean:
	rm -f uts_solution

.PHONY: all clean
